// Core hooks installed on the shared-memory-provided RVAs, plus logging, delayed tasks,
// window subclassing and the XInput hot-switch helper thread.
// Original functions:
//   0x180012420 SetFov detour          0x1800124E0 GameUpdate detour
//   0x1800126E0 SetUid detour          0x180012700 SetWaterMaskUID detour
//   0x180013580 Window subclass proc   0x1800138A0 EnumWindows callback
//   0x1800137E0 SwitchInputDeviceToJoypad  0x180013840 SwitchInputDeviceToKeyboardMouse
//   0x1800157A0 ProcessDelayedTasks
//   0x180005AD0 GetInputSwitchState    0x180005B90 StartXInputHotSwitch
//   0x180005DB0 XInput thread proc     0x180005DD3 (thread body)
//   0x180003D80 LogLine                0x180013C70 LogFormat
#include "Common.h"
#include <mutex>
#include <cstdarg>

IslandEnvironment* g_env = nullptr;
bool g_resistState = false;
bool g_fovFirstCall = false;
bool g_combineHotkeyPressed = false;
bool g_redirectInProgress = false;
uint32_t g_redirectCounter = 0;
GameFunctions g_game;
std::vector<IFunction*> g_functions;

static void* g_origSetFov = nullptr;
static void* g_origSetUid = nullptr;
static void* g_origGameUpdate = nullptr;
static void* g_origSetWaterMaskUID = nullptr;

// UID whitelist built by the static initializer 0x1800010F0 (std::list<std::wstring> @ 0x18004B158).
static const wchar_t* const kUidWhitelist[] = {
    L"45694132064",
    L"24339714898",
    L"41376171429",
    L"15605228819",
    L"7448990007",
};

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------
void LogLine(std::string_view text)
{
    if (!IsDebugMode())
        return;
    std::cout << text << std::endl;
}

void LogFormat(const char* fmt, ...)
{
    if (!IsDebugMode())
        return;
    char buffer[1024] = {};
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    std::cout << buffer << std::endl;
}

void LogWideName(const wchar_t* text)
{
    if (!IsDebugMode() || text == nullptr)
        return;
    int len = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1)
        return;
    std::string utf8(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8.data(), len, nullptr, nullptr);
    utf8.resize(static_cast<size_t>(len - 1));
    std::cout << utf8 << std::endl;
}

// ---------------------------------------------------------------------------
// Delayed task queue (0x1800157A0), used by InLevelClockPageSpeedUp
// ---------------------------------------------------------------------------
namespace
{
struct DelayedTask
{
    uint64_t dueTick;
    std::function<void()> fn;
};

struct DelayedQueue
{
    std::mutex mutex;
    std::list<DelayedTask> tasks;
};

DelayedQueue& GetDelayedQueue()
{
    static DelayedQueue queue;
    return queue;
}
} // namespace

void EnqueueDelayedTask(uint64_t dueTick, std::function<void()> fn)
{
    DelayedQueue& queue = GetDelayedQueue();
    std::lock_guard<std::mutex> lock(queue.mutex);
    queue.tasks.push_back(DelayedTask{ dueTick, std::move(fn) });
}

void ProcessDelayedTasks()
{
    DelayedQueue& queue = GetDelayedQueue();
    uint64_t now = GetTickCount64();
    std::vector<std::function<void()>> due;
    {
        std::lock_guard<std::mutex> lock(queue.mutex);
        for (auto it = queue.tasks.begin(); it != queue.tasks.end();)
        {
            if (it->dueTick <= now)
            {
                due.push_back(std::move(it->fn));
                it = queue.tasks.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }
    for (auto& fn : due)
    {
        if (fn)
            fn();
    }
}

// ---------------------------------------------------------------------------
// Window discovery / subclassing (0x1800124E0, 0x180013580, 0x1800138A0)
// ---------------------------------------------------------------------------
static HWND g_hookedWindow = nullptr;
static bool g_subclassInstalled = false;
static const UINT_PTR kSubclassId = 1;

// InputSwitchState shared with the XInput thread (original global returned by 0x180005AD0).
struct InputSwitchState
{
    bool stop = false;                 // +0x00
    bool enabled = false;              // +0x01
    HANDLE thread = nullptr;           // +0x08
    HMODULE xinputLib = nullptr;       // +0x10
    void* getKeystroke = nullptr;      // +0x18
    bool deviceIsGamepad = false;      // +0x20
    bool activationPending = false;    // +0x21
    uint64_t deadline = 0;             // +0x28
    uint64_t lastMousePos = 0;         // +0x30
    uint64_t lastGamepadEvent = 0;     // +0x38
    uint64_t lastKeyboardEvent = 0;    // +0x40
};
static InputSwitchState g_inputState;

static InputSwitchState* GetInputSwitchState()
{
    return &g_inputState;
}

static LRESULT CALLBACK SubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                     UINT_PTR id, DWORD_PTR refData)
{
    (void)id;
    (void)refData;
    InputSwitchState* state = GetInputSwitchState();

    switch (msg)
    {
    case WM_DESTROY:
        StopXInputHotSwitch();
        break;
    case WM_KEYDOWN:
        if (g_env != nullptr && static_cast<int>(wParam) == g_env->CombineHotkey)
            g_combineHotkeyPressed = true;
        if (state->enabled)
        {
            state->activationPending = true;
            state->deadline = GetTickCount64() + 500;
        }
        break;
    case WM_MOUSEMOVE:
        if (state->enabled)
        {
            if (state->lastMousePos != static_cast<uint64_t>(lParam))
                state->lastMousePos = static_cast<uint64_t>(lParam);
            state->activationPending = true;
        }
        break;
    case 0x8064: // posted by the XInput thread when a gamepad is used
        SwitchInputDeviceToJoypad();
        return 0;
    case 0x8065: // posted by the XInput thread when keyboard/mouse is used
        SwitchInputDeviceToKeyboardMouse();
        return 0;
    default:
        if (msg >= 0x201 && msg <= 0x20E && state->enabled)
            state->activationPending = true;
        break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

static BOOL CALLBACK EnumUnityWindowProc(HWND hwnd, LPARAM lParam)
{
    if (!IsWindowVisible(hwnd))
        return TRUE;
    wchar_t className[256] = {};
    GetClassNameW(hwnd, className, 256);
    if (wcsstr(className, L"Unity") == nullptr)
        return TRUE;
    wchar_t title[256] = {};
    GetWindowTextW(hwnd, title, 256);
    if (wcslen(title) == 0)
        return TRUE;
    *reinterpret_cast<HWND*>(lParam) = hwnd;
    return FALSE;
}

bool EnumUnityWindow(HWND* out)
{
    HWND found = nullptr;
    EnumWindows(EnumUnityWindowProc, reinterpret_cast<LPARAM>(&found));
    if (out != nullptr)
        *out = found;
    return found != nullptr;
}

static void UpdateWindowSubclass()
{
    if (g_hookedWindow == nullptr)
    {
        HWND hwnd = nullptr;
        EnumWindows(EnumUnityWindowProc, reinterpret_cast<LPARAM>(&hwnd));
        if (hwnd == nullptr)
        {
            if (IsDebugMode())
                LogLine("[HookWndProc] Unity main window not found during initialization");
        }
        else
        {
            if (g_subclassInstalled && g_hookedWindow != nullptr && g_hookedWindow != hwnd)
            {
                if (RemoveWindowSubclass(g_hookedWindow, SubclassProc, kSubclassId))
                {
                    g_subclassInstalled = false;
                    if (IsDebugMode())
                        LogLine("[HookWndProc] Window subclass removed successfully");
                }
                else if (IsDebugMode())
                {
                    LogFormat("[HookWndProc] Failed to remove window subclass: %lu", GetLastError());
                }
            }
            if (!g_subclassInstalled)
            {
                if (SetWindowSubclass(hwnd, SubclassProc, kSubclassId, 0))
                {
                    g_subclassInstalled = true;
                    g_hookedWindow = hwnd;
                    if (IsDebugMode())
                        LogLine("[HookWndProc] Window subclass installed successfully");
                }
                else if (IsDebugMode())
                {
                    LogFormat("[HookWndProc] Failed to install window subclass: %lu", GetLastError());
                }
            }
            else
            {
                g_hookedWindow = hwnd;
            }
        }
    }
    ProcessDelayedTasks();
}

static void __fastcall GameUpdateDetour(void* self)
{
    UpdateWindowSubclass();
    if (g_origGameUpdate != nullptr)
        reinterpret_cast<void(__fastcall*)(void*)>(g_origGameUpdate)(self);
}

// ---------------------------------------------------------------------------
// Input device switch helpers (0x1800137E0 / 0x180013840)
// ---------------------------------------------------------------------------
void SwitchInputDeviceToJoypad()
{
    if (g_game.JoypadInput != nullptr)
    {
        reinterpret_cast<void(__fastcall*)(int)>(g_game.JoypadInput)(0);
    }
    else if (IsDebugMode())
    {
        LogLine("[HookWndProc] switchInputDeviceToJoypad function not available");
    }
}

void SwitchInputDeviceToKeyboardMouse()
{
    if (g_game.KeyboardMouseInput != nullptr)
    {
        reinterpret_cast<void(__fastcall*)(int)>(g_game.KeyboardMouseInput)(0);
    }
    else if (IsDebugMode())
    {
        LogLine("[HookWndProc] switchInputDeviceToKeyboardMouse function not available");
    }
}

// ---------------------------------------------------------------------------
// XInput hot-switch thread (0x180005B90 / 0x180005DB0)
// ---------------------------------------------------------------------------
typedef DWORD(WINAPI* XInputGetKeystrokeFn)(DWORD userIndex, DWORD reserved, void* keystroke);

struct XInputKeystroke
{
    WORD virtualKey;
    WCHAR unicode;
    DWORD flags;
    BYTE userIndex;
    BYTE hidCode;
    BYTE padding[2];
};

static DWORD WINAPI XInputThreadProc(LPVOID parameter)
{
    InputSwitchState* state = static_cast<InputSwitchState*>(parameter);
    for (;;)
    {
        Sleep(50);
        uint64_t now = GetTickCount64();
        if (state->enabled && now > state->deadline)
        {
            if (state->getKeystroke != nullptr)
            {
                XInputKeystroke stroke = {};
                DWORD result = reinterpret_cast<XInputGetKeystrokeFn>(state->getKeystroke)(0xFF, 0, &stroke);
                if (result == 0 && stroke.virtualKey != 0)
                    state->lastGamepadEvent = now;
            }
            if (state->activationPending)
            {
                state->activationPending = false;
                state->lastKeyboardEvent = now;
            }
            uint64_t kb = state->lastKeyboardEvent;
            uint64_t gp = state->lastGamepadEvent;
            if (gp > kb + 500)
            {
                if (!state->deviceIsGamepad)
                {
                    state->deviceIsGamepad = true;
                    if (g_hookedWindow != nullptr)
                        PostMessageW(g_hookedWindow, 0x8064, 0, 0);
                }
            }
            else if (kb > gp + 500)
            {
                if (state->deviceIsGamepad)
                {
                    state->deviceIsGamepad = false;
                    if (g_hookedWindow != nullptr)
                        PostMessageW(g_hookedWindow, 0x8065, 0, 0);
                }
            }
        }
        if (state->stop)
            break;
    }
    return 0;
}

void StartXInputHotSwitch()
{
    InputSwitchState* state = GetInputSwitchState();
    if (state->thread != nullptr)
    {
        if (IsDebugMode())
            LogLine("[GamepadHotSwitch] Already initialized");
        return;
    }
    static const char* const kLibraries[] = { "XInputUap.dll", "XInput1_4.dll", "XInput1_3.dll" };
    for (const char* library : kLibraries)
    {
        HMODULE module = LoadLibraryA(library);
        if (module == nullptr)
            continue;
        FARPROC proc = GetProcAddress(module, "XInputGetKeystroke");
        if (proc == nullptr)
        {
            FreeLibrary(module);
            continue;
        }
        state->xinputLib = module;
        state->getKeystroke = reinterpret_cast<void*>(proc);
        if (IsDebugMode())
            LogFormat("[GamepadHotSwitch] XInput library %s loaded", library);
        state->stop = false;
        state->thread = CreateThread(nullptr, 0, XInputThreadProc, state, 0, nullptr);
        if (state->thread != nullptr)
        {
            if (IsDebugMode())
                LogLine("[GamepadHotSwitch] Initialized successfully");
            return;
        }
        if (IsDebugMode())
            LogFormat("[GamepadHotSwitch] Failed to create thread %x", GetLastError());
        FreeLibrary(module);
        state->xinputLib = nullptr;
        state->getKeystroke = nullptr;
        return;
    }
    if (IsDebugMode())
        LogLine("[GamepadHotSwitch] Failed to load XInput library");
}

void StopXInputHotSwitch()
{
    InputSwitchState* state = GetInputSwitchState();
    if (state->thread != nullptr)
    {
        state->stop = true;
        state->enabled = false;
        WaitForSingleObject(state->thread, 100);
        CloseHandle(state->thread);
        state->thread = nullptr;
    }
}

void SetInputStateEnabled(bool enabled)
{
    GetInputSwitchState()->enabled = enabled;
}

// ---------------------------------------------------------------------------
// Core hook detours
// ---------------------------------------------------------------------------
static void __fastcall SetFovDetour(void* self, float fov)
{
    if (!g_fovFirstCall)
        g_fovFirstCall = true;

    for (IFunction* function : g_functions)
    {
        if (function->IsEnabled())
            function->Apply();
    }

    if (fov > 30.0f && g_env->EnableSetFieldOfView != 0 && !g_resistState)
        fov = g_env->FieldOfView;

    if (g_origSetFov != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, float)>(g_origSetFov)(self, fov);
}

static void __fastcall SetUidDetour(void* self, uint32_t uid)
{
    if (g_env != nullptr)
        g_env->View.Uid = uid;
    if (g_origSetUid != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, uint32_t)>(g_origSetUid)(self, uid);
}

static void ReplaceAllOccurrences(wchar_t* text, const wchar_t* from, const wchar_t* to)
{
    const size_t fromLen = wcslen(from);
    const size_t toLen = wcslen(to);
    wchar_t* hit = wcsstr(text, from);
    while (hit != nullptr)
    {
        memcpy(hit, to, (toLen + 1) * sizeof(wchar_t));
        hit = wcsstr(hit + toLen, from);
    }
    (void)fromLen;
}

// SetWaterMaskUID detour (0x180012700 -> body 0x18001270F):
//   - detects the beta/watermark text ("GUID") and sets the global "resist" state unless
//     the text contains one of the hard-coded whitelisted UIDs;
//   - for whitelisted UIDs it rewrites the watermark colour L"#FFFFFF99" -> L"#00FF00FF";
//   - forwards to the original game function;
//   - optionally hides the UID watermark widget when HidePlayerInfo is enabled.
static void __fastcall SetWaterMaskUIDDetour(void* a1, void* textObject, uint8_t directly)
{
    bool oldResist = g_resistState;
    bool resistHandled = false;

    if (textObject != nullptr)
    {
        wchar_t* text = reinterpret_cast<wchar_t*>(static_cast<char*>(textObject) + 0x14);
        if (wcsstr(text, L"GUID") != nullptr)
        {
            bool whitelisted = false;
            for (const wchar_t* uid : kUidWhitelist)
            {
                if (wcsstr(text, uid) != nullptr)
                {
                    whitelisted = true;
                    break;
                }
            }
            if (whitelisted)
            {
                if (IsDebugMode())
                    LogLine("GUID whitelist match found");
                ReplaceAllOccurrences(text, L"#FFFFFF99", L"#00FF00FF");
            }
            else
            {
                g_resistState = true;
                resistHandled = true;
                if (IsDebugMode())
                    LogLine("Resist state detected");
            }
        }
    }

    if (!resistHandled)
    {
        g_resistState = false;
        if (oldResist && IsDebugMode())
            LogLine("Resist lifted");
    }

    if (g_origSetWaterMaskUID != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, void*, uint8_t)>(g_origSetWaterMaskUID)(a1, textObject, directly);

    if (g_env != nullptr && g_env->HidePlayerInfo != 0
        && g_game.FindString != nullptr && g_game.FindObject != nullptr && g_game.ObjectActive != nullptr)
    {
        void* found = g_game.FindString("/BetaWatermarkCanvas(Clone)/Panel/TxtUID");
        if (found != nullptr)
        {
            void* component = reinterpret_cast<void*(*)(void*)>(g_game.FindObject)(found);
            if (component != nullptr)
                reinterpret_cast<void(*)(void*, int)>(g_game.ObjectActive)(component, 0);
        }
    }
}

void InstallCoreHooks()
{
    if (g_env == nullptr)
        return;

    if (g_env->Offsets.SetFov != 0)
        g_origSetFov = CreateHook(reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.SetFov)), reinterpret_cast<void*>(&SetFovDetour));
    if (g_env->Offsets.SetUid != 0)
        g_origSetUid = CreateHook(reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.SetUid)), reinterpret_cast<void*>(&SetUidDetour));
    if (g_env->Offsets.GameUpdate != 0)
        g_origGameUpdate = CreateHook(reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.GameUpdate)), reinterpret_cast<void*>(&GameUpdateDetour));
    if (g_env->Offsets.SetWaterMaskUID != 0)
        g_origSetWaterMaskUID = CreateHook(reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.SetWaterMaskUID)), reinterpret_cast<void*>(&SetWaterMaskUIDDetour));
}
