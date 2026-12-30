// Standalone injector for UnlockerIsland.dll.
// Responsibilities:
//   1. Require administrator privileges (UAC manifest + runtime check).
//   2. Ask for the game executable path on first run and remember it.
//   3. Create/open the shared memory section expected by the DLL
//      ("4F3E8543-40F7-4808-82DC-21E48A6037A7", IslandEnvironment layout)
//      and write all feature options into it.
//   4. Launch YuanShen.exe / GenshinImpact.exe when not running, then inject
//      UnlockerIsland.dll (LoadLibraryW via CreateRemoteThread) and keep the
//      shared memory alive while the UI is open. UnlockerIsland.dll is embedded
//      into this exe as an RCDATA resource (IDR_UNLOCKER_DLL); if no external
//      UnlockerIsland.dll is found beside the exe, the embedded copy is
//      extracted to %TEMP%\UnlockerIslandInjector\ for injection.
//   5. Allow live option changes and clean unloading (FreeLibrary remotely).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <TlHelp32.h>
#include <Psapi.h>
#include <CommCtrl.h>
#include <CommDlg.h>
#include <string>
#include <vector>
#include <cwchar>
#include <cwctype>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <algorithm>
#include "IslandEnvironment.h"
#include "WinUI/SettingsWindow.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace
{
constexpr DWORD kMappingSize = 1024; // host creates 1024 bytes
constexpr int IDR_UNLOCKER_DLL = 100;          // must match src/Injector.rc
constexpr int IDR_BOOTSTRAP_DLL = 101;         // Microsoft.WindowsAppRuntime.Bootstrap.dll
constexpr int IDR_VC_REDIST = 102;             // full build only (src/InjectorFull.rc)
constexpr int IDR_APPRUNTIME_INSTALLER = 103;  // full build only (src/InjectorFull.rc)

struct UiState
{
    ui::SettingsView* view = nullptr;
    HANDLE mapping = nullptr;
    IslandEnvironment* env = nullptr;
    bool mappingExisted = false;

    HANDLE process = nullptr;
    DWORD pid = 0;
    std::wstring processName;
    bool oversea = false;
    bool injected = false;

    std::wstring gamePath;
};

UiState g_ui;

std::wstring Trim(const std::wstring& input)
{
    size_t begin = 0;
    size_t end = input.size();
    while (begin < end && (input[begin] == L' ' || input[begin] == L'\t' || input[begin] == L'\r' || input[begin] == L'\n'))
        ++begin;
    while (end > begin && (input[end - 1] == L' ' || input[end - 1] == L'\t' || input[end - 1] == L'\r' || input[end - 1] == L'\n'))
        --end;
    return input.substr(begin, end - begin);
}

std::wstring Win32ErrorText(DWORD error)
{
    wchar_t* buffer = nullptr;
    DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    std::wstring text;
    if (length != 0 && buffer != nullptr)
        text.assign(buffer, length);
    if (buffer != nullptr)
        LocalFree(buffer);
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' || text.back() == L' ' || text.back() == L'\t'))
        text.pop_back();
    if (text.empty())
    {
        wchar_t fallback[64] = {};
        swprintf_s(fallback, L"错误码 %lu", error);
        text = fallback;
    }
    return text;
}

void ShowError(HWND owner, const std::wstring& text)
{
    MessageBoxW(owner, text.c_str(), L"UnlockerIsland 注入器", MB_OK | MB_ICONERROR);
}

void ShowInfo(HWND owner, const std::wstring& text)
{
    MessageBoxW(owner, text.c_str(), L"UnlockerIsland 注入器", MB_OK | MB_ICONINFORMATION);
}

std::wstring GetModuleDirectory()
{
    wchar_t path[MAX_PATH] = {};
    DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return L"";
    std::wstring full(path, length);
    size_t slash = full.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return L"";
    return full.substr(0, slash + 1);
}

std::wstring DirectoryPart(const std::wstring& path); // defined below

// ---------------------------------------------------------------------------
// Embedded resources (RCDATA) and single-file runtime helpers
//   ID 100: UnlockerIsland.dll                     (both builds, src/Injector.rc)
//   ID 101: Microsoft.WindowsAppRuntime.Bootstrap.dll (both builds)
//   ID 102: vc_redist.x64.exe                      (full build only)
//   ID 103: WindowsAppRuntimeInstall-x64.exe       (full build only)
// Everything embedded is extracted to %TEMP%\UnlockerIslandInjector\ on demand.
// ---------------------------------------------------------------------------
const void* LoadEmbeddedResource(int resourceId, DWORD& sizeOut)
{
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (resource == nullptr)
        return nullptr;
    DWORD size = SizeofResource(nullptr, resource);
    HGLOBAL loaded = LoadResource(nullptr, resource);
    const void* data = loaded != nullptr ? LockResource(loaded) : nullptr;
    if (data == nullptr || size == 0)
        return nullptr;
    sizeOut = size;
    return data;
}

std::wstring GetTempWorkDirectory()
{
    wchar_t tempPath[MAX_PATH] = {};
    DWORD tempLength = GetTempPathW(MAX_PATH, tempPath);
    std::wstring dir = (tempLength > 0 && tempLength < MAX_PATH)
        ? std::wstring(tempPath) + L"UnlockerIslandInjector"
        : GetModuleDirectory();
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/')
        dir += L'\\';
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

bool WriteResourceToFile(int resourceId, const std::wstring& path)
{
    DWORD size = 0;
    const void* data = LoadEmbeddedResource(resourceId, size);
    if (data == nullptr)
        return false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    BOOL ok = WriteFile(file, data, size, &written, nullptr);
    FlushFileBuffers(file);
    CloseHandle(file);
    return ok && written == size;
}

// Extracts an embedded RCDATA resource to %TEMP%\UnlockerIslandInjector\<fileName>
// (stable name first; unique name if the stable file is still locked by a
// running process, e.g. a loaded DLL or a previous app instance).
std::wstring ExtractEmbeddedResource(int resourceId, const wchar_t* fileName, std::wstring& error)
{
    DWORD size = 0;
    if (LoadEmbeddedResource(resourceId, size) == nullptr)
    {
        error = std::wstring(L"可执行文件中缺少内嵌资源：") + fileName;
        return L"";
    }

    std::wstring dir = GetTempWorkDirectory();
    std::wstring stable = dir + fileName;
    if (WriteResourceToFile(resourceId, stable))
        return stable;

    wchar_t uniqueName[160] = {};
    swprintf_s(uniqueName, L"%lu_%llu_%s",
               GetCurrentProcessId(), static_cast<unsigned long long>(GetTickCount64()), fileName);
    std::wstring unique = dir + uniqueName;
    if (WriteResourceToFile(resourceId, unique))
        return unique;

    error = std::wstring(L"无法将内嵌的 ") + fileName + L" 写入临时目录：\n" + dir + L"\n" + Win32ErrorText(GetLastError());
    return L"";
}

bool ExtractEmbeddedDll(std::wstring& outPath, std::wstring& error)
{
    outPath = ExtractEmbeddedResource(IDR_UNLOCKER_DLL, L"UnlockerIsland.dll", error);
    return !outPath.empty();
}

// Loads Microsoft.WindowsAppRuntime.Bootstrap.dll into this process: an
// external copy beside the exe takes priority, otherwise the embedded copy is
// extracted to %TEMP%. The executable imports MddBootstrapInitialize via
// delay-load (/DELAYLOAD), so the already-loaded module is reused when it is
// first called. Returns the module handle (or nullptr on failure).
HMODULE g_bootstrapModule = nullptr;

bool LoadBootstrapModule(std::wstring& error)
{
    if (g_bootstrapModule != nullptr)
        return true;

    std::wstring besideExe = GetModuleDirectory() + L"Microsoft.WindowsAppRuntime.Bootstrap.dll";
    if (GetFileAttributesW(besideExe.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        HMODULE module = LoadLibraryW(besideExe.c_str());
        if (module != nullptr)
        {
            g_bootstrapModule = module;
            return true;
        }
    }

    std::wstring extracted = ExtractEmbeddedResource(IDR_BOOTSTRAP_DLL, L"Microsoft.WindowsAppRuntime.Bootstrap.dll", error);
    if (extracted.empty())
        return false;
    HMODULE module = LoadLibraryW(extracted.c_str());
    if (module == nullptr)
    {
        error = L"加载内嵌的 Microsoft.WindowsAppRuntime.Bootstrap.dll 失败：" + Win32ErrorText(GetLastError());
        return false;
    }
    g_bootstrapModule = module;
    return true;
}

#ifdef INJECTOR_WITH_RUNTIME
// Full build: the two Microsoft-signed runtime installers are embedded as
// resources and run silently when the runtime is missing.
struct BootstrapPackageVersion
{
    USHORT Major;
    USHORT Minor;
    USHORT Build;
    USHORT Revision;
};
using MddBootstrapInitializeFn = HRESULT(__stdcall*)(UINT32 majorMinorVersion, PCWSTR versionTag, BootstrapPackageVersion minVersion);
using MddBootstrapShutdownFn = void(__stdcall*)();

bool IsVCRuntimeInstalled()
{
    wchar_t systemDir[MAX_PATH] = {};
    UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return false;
    static const wchar_t* const kDlls[] = { L"vcruntime140.dll", L"vcruntime140_1.dll", L"msvcp140.dll" };
    for (const wchar_t* name : kDlls)
    {
        std::wstring path = std::wstring(systemDir) + L"\\" + name;
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
            return false;
    }
    return true;
}

bool RunEmbeddedInstaller(int resourceId, const wchar_t* fileName, const wchar_t* arguments, std::wstring& error)
{
    std::wstring extractError;
    std::wstring path = ExtractEmbeddedResource(resourceId, fileName, extractError);
    if (path.empty())
    {
        error = extractError;
        return false;
    }
    std::wstring workDir = DirectoryPart(path);
    std::wstring commandLine = L"\"" + path + L"\" " + arguments;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(path.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, workDir.c_str(), &si, &pi))
    {
        error = std::wstring(L"启动安装程序失败：") + fileName + L" — " + Win32ErrorText(GetLastError());
        DeleteFileW(path.c_str());
        return false;
    }
    WaitForSingleObject(pi.hProcess, 15 * 60 * 1000);
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    DeleteFileW(path.c_str());
    // 0 = success; 3010/1641 = success, reboot required; 1638 = newer version already installed.
    if (exitCode == 0 || exitCode == 3010 || exitCode == 1641 || exitCode == 1638)
        return true;
    wchar_t code[64] = {};
    swprintf_s(code, L"退出码 0x%X", exitCode);
    error = std::wstring(fileName) + L" 安装失败（" + code + L"）。";
    return false;
}

bool EnsureWindowsAppRuntime(std::wstring& error)
{
    auto initialize = reinterpret_cast<MddBootstrapInitializeFn>(GetProcAddress(g_bootstrapModule, "MddBootstrapInitialize"));
    auto shutdown = reinterpret_cast<MddBootstrapShutdownFn>(GetProcAddress(g_bootstrapModule, "MddBootstrapShutdown"));
    if (initialize == nullptr || shutdown == nullptr)
    {
        error = L"Microsoft.WindowsAppRuntime.Bootstrap.dll 缺少 MddBootstrap 导出函数。";
        return false;
    }

    HRESULT result = initialize(0x00010008, nullptr, BootstrapPackageVersion{});
    if (SUCCEEDED(result))
    {
        shutdown();
        return true;
    }

    MessageBoxW(nullptr,
        L"首次运行需要安装缺少的运行库：\n"
        L"  - Microsoft Visual C++ 2015–2022 x64 运行库\n"
        L"  - Windows App Runtime 1.8 x64\n\n"
        L"将自动静默安装，可能需要 1–3 分钟，请稍候。",
        L"UnlockerIsland 注入器 — 安装运行库", MB_OK | MB_ICONINFORMATION);

    if (!IsVCRuntimeInstalled())
    {
        std::wstring vcError;
        RunEmbeddedInstaller(IDR_VC_REDIST, L"vc_redist.x64.exe", L"/install /quiet /norestart", vcError);
    }

    std::wstring installError;
    if (!RunEmbeddedInstaller(IDR_APPRUNTIME_INSTALLER, L"WindowsAppRuntimeInstall-x64.exe", L"--quiet", installError))
    {
        error = installError;
        return false;
    }

    for (int attempt = 0; attempt < 5; ++attempt)
    {
        result = initialize(0x00010008, nullptr, BootstrapPackageVersion{});
        if (SUCCEEDED(result))
        {
            shutdown();
            return true;
        }
        Sleep(1500);
    }
    wchar_t code[32] = {};
    swprintf_s(code, L"0x%08X", static_cast<unsigned>(result));
    error = std::wstring(L"自动安装运行库后，Windows App Runtime 1.8 (x64) 初始化仍然失败（") + code +
            L"）。\n请重启电脑后重新运行本程序。";
    return false;
}
#endif // INJECTOR_WITH_RUNTIME

// Resolves the DLL to inject: external UnlockerIsland.dll (beside exe / cwd /
// parent directory) takes priority; otherwise the copy embedded in this exe is
// extracted to disk. Returns an empty string and sets error on failure.
std::wstring ResolveDllForInjection(std::wstring& error)
{
    std::wstring dir = GetModuleDirectory();
    std::wstring besideExe = dir + L"UnlockerIsland.dll";
    if (GetFileAttributesW(besideExe.c_str()) != INVALID_FILE_ATTRIBUTES)
        return besideExe;

    wchar_t current[MAX_PATH] = {};
    DWORD length = GetCurrentDirectoryW(MAX_PATH, current);
    if (length != 0 && length < MAX_PATH)
    {
        std::wstring inCwd = std::wstring(current) + L"\\UnlockerIsland.dll";
        if (GetFileAttributesW(inCwd.c_str()) != INVALID_FILE_ATTRIBUTES)
            return inCwd;
    }
    if (!dir.empty())
    {
        std::wstring parent = dir;
        if (parent.size() > 1 && (parent.back() == L'\\' || parent.back() == L'/'))
            parent.pop_back();
        size_t slash = parent.find_last_of(L"\\/");
        if (slash != std::wstring::npos)
        {
            std::wstring candidate = parent.substr(0, slash + 1) + L"UnlockerIsland.dll";
            if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES)
                return candidate;
        }
    }

    std::wstring extracted;
    if (ExtractEmbeddedDll(extracted, error))
        return extracted;
    error += L"\n\n也可以把 UnlockerIsland.dll 放到本程序同一目录后再注入。";
    return L"";
}

// ---------------------------------------------------------------------------
// Elevation / game path configuration
// ---------------------------------------------------------------------------
bool IsProcessElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    TOKEN_ELEVATION elevation = {};
    DWORD returned = 0;
    bool elevated = false;
    if (GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &returned))
        elevated = elevation.TokenIsElevated != 0;
    CloseHandle(token);
    return elevated;
}

std::wstring FileNamePart(const std::wstring& path)
{
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

std::wstring DirectoryPart(const std::wstring& path)
{
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

std::wstring GetConfigFilePath()
{
    wchar_t appdata[MAX_PATH] = {};
    DWORD length = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (length > 0 && length < MAX_PATH)
    {
        std::wstring dir = std::wstring(appdata) + L"\\UnlockerIslandInjector";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\config.ini";
    }
    return GetModuleDirectory() + L"config.ini";
}

std::wstring LoadConfiguredGamePath()
{
    if (GetFileAttributesW(GetConfigFilePath().c_str()) == INVALID_FILE_ATTRIBUTES)
        return L"";
    wchar_t buffer[1024] = {};
    GetPrivateProfileStringW(L"Settings", L"GamePath", L"", buffer, 1024, GetConfigFilePath().c_str());
    return Trim(buffer);
}

void SaveConfiguredGamePath(const std::wstring& path)
{
    WritePrivateProfileStringW(L"Settings", L"GamePath", path.c_str(), GetConfigFilePath().c_str());
}

void UpdateGamePathDisplay()
{
    g_ui.view->SetPath(g_ui.gamePath);
}

bool SelectGamePath(HWND owner)
{
    wchar_t file[MAX_PATH] = {};
    if (!g_ui.gamePath.empty() && g_ui.gamePath.size() < MAX_PATH)
        wcscpy_s(file, g_ui.gamePath.c_str());

    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter =
        L"原神可执行文件 (YuanShen.exe; GenshinImpact.exe)\0YuanShen.exe;GenshinImpact.exe\0"
        L"所有程序 (*.exe)\0*.exe\0"
        L"所有文件 (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"选择原神游戏程序（国服 YuanShen.exe / 国际服 GenshinImpact.exe）";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn))
        return false;

    std::wstring chosen(file);
    std::wstring name = FileNamePart(chosen);
    if (_wcsicmp(name.c_str(), L"YuanShen.exe") != 0 && _wcsicmp(name.c_str(), L"GenshinImpact.exe") != 0)
    {
        std::wstring message = L"所选文件不是 YuanShen.exe 或 GenshinImpact.exe：\n" + chosen +
                               L"\n\n仍要将它作为原神游戏程序使用吗？";
        if (MessageBoxW(owner, message.c_str(), L"确认游戏路径", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return false;
    }

    g_ui.gamePath = chosen;
    SaveConfiguredGamePath(chosen);
    UpdateGamePathDisplay();
    return true;
}

bool LaunchGameProcess(const std::wstring& exePath, HANDLE& processOut, DWORD& pidOut, std::wstring& error)
{
    if (GetFileAttributesW(exePath.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        error = L"找不到游戏程序：\n" + exePath;
        return false;
    }
    std::wstring workDir = DirectoryPart(exePath);
    std::wstring commandLine = L"\"" + exePath + L"\"";
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(exePath.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        workDir.c_str(), &si, &pi))
    {
        error = L"启动游戏失败：" + Win32ErrorText(GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);
    processOut = pi.hProcess;
    pidOut = pi.dwProcessId;
    return true;
}

// ---------------------------------------------------------------------------
// Shared memory
// ---------------------------------------------------------------------------
bool OpenOrCreateEnvironment()
{
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, kMappingSize, kIslandEnvironmentName);
    if (mapping == nullptr)
        return false;
    DWORD error = GetLastError();
    g_ui.mappingExisted = (error == ERROR_ALREADY_EXISTS);

    void* view = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    if (view == nullptr)
    {
        CloseHandle(mapping);
        return false;
    }
    if (!g_ui.mappingExisted)
        ZeroMemory(view, kMappingSize);

    g_ui.mapping = mapping;
    g_ui.env = static_cast<IslandEnvironment*>(view);
    return true;
}

void WriteOptions(const Options& options, bool oversea)
{
    if (g_ui.env == nullptr)
        return;
    IslandEnvironment* env = g_ui.env;
    env->ProvideOffsets = 0; // always let the DLL resolve offsets by signature scan
    env->IsOversea = oversea ? 1 : 0;
    env->EnableSetTargetFrameRate = options.fpsEnabled ? 1 : 0;
    env->TargetFrameRate = options.fps;
    env->EnableSetFieldOfView = options.fovEnabled ? 1 : 0;
    env->FieldOfView = options.fov;
    env->DebugMode = options.debug ? 1 : 0;
    // Additional feature switches (all read live by the DLL on every hook call).
    env->RemoveOpenTeamProgress = options.removeTeamProgress ? 1 : 0;   // +0x30
    env->DisableEventCameraMove = options.disableEventCameraMove ? 1 : 0; // +0x38
    // +0x20: the field was named FixLowFovScene in older hosts and is
    // DisablePlayerPerspective in the 7.3.0 host / DLL ("特殊界面修正" / 反角色虚化).
    env->DisablePlayerPerspective = options.fixLowFovScene ? 1 : 0;
    env->RedirectCombineEntry = options.redirectCombine ? 1 : 0;      // +0x44
    // +0x80: bypass the game's dialogue cooldown check (FastSkipTalk / 快速跳过对话).
    env->FastSkipTalk = options.fastSkipTalk ? 1 : 0;
    // Remaining features from the original feature list.
    env->DisableFog = options.disableFog ? 1 : 0;                         // +0x24 去除雾效
    env->DisableShowDamageText = options.disableDamageText ? 1 : 0;       // +0x3C 隐藏伤害数字
    env->DisplayPaimon = options.displayPaimon ? 1 : 0;                   // +0x5C 显示派蒙
    env->HidePlayerInfo = options.hidePlayerInfo ? 1 : 0;                 // +0x64 隐藏玩家信息
    env->HideGrass = options.hideGrass ? 1 : 0;                           // +0x68 隐藏草地
    env->GamepadHotSwitchEnabled = options.gamepadHotSwitch ? 1 : 0;      // +0x6C 手柄热切换
    env->EnableInLevelClockPageSpeedUp = options.inLevelClockPageSpeedUp ? 1 : 0; // +0x70 加速时间调整
    env->CombineHotkey = options.combineHotkey;                           // +0x74 合成台快捷键 (VK)
    env->LegacyPaimonMenu = options.legacyPaimonMenu ? 1 : 0;             // +0x88 旧版派蒙菜单
    env->HideQuestBanner = options.hideQuestBanner ? 1 : 0;               // +0x34 关闭地图横幅
    env->UsingTouchScreen = options.usingTouchScreen ? 1 : 0;             // +0x40 使用触摸输入
    env->ResinListItemId000106Allowed = options.resinOriginalAllowed ? 1 : 0;  // +0x48 原粹树脂
    env->ResinListItemId000201Allowed = options.resinPrimogemAllowed ? 1 : 0;  // +0x4C 原石
    env->ResinListItemId107009Allowed = options.resinFragileAllowed ? 1 : 0;   // +0x50 脆弱树脂
    env->ResinListItemId107012Allowed = options.resinTransientAllowed ? 1 : 0; // +0x54 须臾树脂
    env->ResinListItemId220007Allowed = options.resinCondensedAllowed ? 1 : 0; // +0x58 浓缩树脂
    env->WeakMapCheck = options.weakMapCheck ? 1 : 0;                     // +0x78 允许在秘境中打开地图
    env->DisablePlayerDiveMosaic = options.disablePlayerDiveMosaic ? 1 : 0; // +0x7C 移除水下马赛克
    env->RedirectCatherine = options.redirectCatherine ? 1 : 0;           // +0x84 凯瑟琳重定向
}

// ---------------------------------------------------------------------------
// Process / module helpers
// ---------------------------------------------------------------------------
struct GameProcessInfo
{
    DWORD pid = 0;
    std::wstring name;
    bool oversea = false;
};

bool FindGameProcess(GameProcessInfo& out)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;

    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry))
    {
        do
        {
            if (_wcsicmp(entry.szExeFile, L"GenshinImpact.exe") == 0)
            {
                out = { entry.th32ProcessID, entry.szExeFile, true };
                found = true;
                break;
            }
            if (_wcsicmp(entry.szExeFile, L"YuanShen.exe") == 0 && !found)
            {
                out = { entry.th32ProcessID, entry.szExeFile, false };
                found = true;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

bool FindOtherHostProcess(std::wstring& nameOut, DWORD& pidOut)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry))
    {
        do
        {
            std::wstring exe = entry.szExeFile;
            for (wchar_t& ch : exe)
                ch = static_cast<wchar_t>(towlower(ch));
            if (exe.find(L"hutao") != std::wstring::npos && entry.th32ProcessID != GetCurrentProcessId())
            {
                nameOut = entry.szExeFile;
                pidOut = entry.th32ProcessID;
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

bool ProcessExited()
{
    if (g_ui.process == nullptr)
        return true;
    DWORD code = 0;
    if (!GetExitCodeProcess(g_ui.process, &code))
        return true;
    return code != STILL_ACTIVE;
}

bool IsUnlockerModuleName(const wchar_t* name)
{
    if (name == nullptr)
        return false;
    std::wstring lower(name);
    for (wchar_t& ch : lower)
        ch = static_cast<wchar_t>(towlower(ch));
    return lower.find(L"unlockerisland") != std::wstring::npos;
}

// Finds any already-loaded UnlockerIsland module (our UnlockerIsland.dll or the
// host's versioned Snap.Hutao.Remastered.UnlockerIsland_*.dll).
uintptr_t FindRemoteUnlockerModule(HANDLE process)
{
    DWORD needed = 0;
    if (!EnumProcessModulesEx(process, nullptr, 0, &needed, LIST_MODULES_ALL) || needed == 0)
        return 0;
    std::vector<HMODULE> modules(needed / sizeof(HMODULE) + 8, nullptr);
    if (!EnumProcessModulesEx(process, modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &needed, LIST_MODULES_ALL))
        return 0;
    const size_t count = std::min(modules.size(), static_cast<size_t>(needed / sizeof(HMODULE)));
    for (size_t i = 0; i < count; ++i)
    {
        wchar_t name[MAX_PATH] = {};
        if (GetModuleBaseNameW(process, modules[i], name, MAX_PATH) != 0 && IsUnlockerModuleName(name))
            return reinterpret_cast<uintptr_t>(modules[i]);
    }
    return 0;
}

uintptr_t FindRemoteModuleBase(HANDLE process, const wchar_t* moduleName)
{
    DWORD needed = 0;
    if (!EnumProcessModulesEx(process, nullptr, 0, &needed, LIST_MODULES_ALL) || needed == 0)
        return 0;
    std::vector<HMODULE> modules(needed / sizeof(HMODULE) + 8, nullptr);
    if (!EnumProcessModulesEx(process, modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &needed, LIST_MODULES_ALL))
        return 0;
    const size_t count = std::min(modules.size(), static_cast<size_t>(needed / sizeof(HMODULE)));
    for (size_t i = 0; i < count; ++i)
    {
        wchar_t name[MAX_PATH] = {};
        if (GetModuleBaseNameW(process, modules[i], name, MAX_PATH) != 0 && _wcsicmp(name, moduleName) == 0)
            return reinterpret_cast<uintptr_t>(modules[i]);
    }
    return 0;
}

uintptr_t GetRemoteProcAddress(HANDLE process, const wchar_t* moduleName, const char* procName)
{
    HMODULE localModule = GetModuleHandleW(moduleName);
    if (localModule == nullptr)
        return 0;
    FARPROC localProc = GetProcAddress(localModule, procName);
    if (localProc == nullptr)
        return 0;

    uintptr_t remoteBase = FindRemoteModuleBase(process, moduleName);
    if (remoteBase != 0)
    {
        uintptr_t localBase = reinterpret_cast<uintptr_t>(localModule);
        return remoteBase + (reinterpret_cast<uintptr_t>(localProc) - localBase);
    }
    // Fallback: system DLLs (kernel32) are normally mapped at the same base in
    // all same-bitness processes in a session.
    return reinterpret_cast<uintptr_t>(localProc);
}

bool InjectDll(HANDLE process, const std::wstring& dllPath, std::wstring& error)
{
    if (GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        error = L"找不到 DLL 文件：\n" + dllPath + L"\n请确认 UnlockerIsland.dll 与注入器 exe 位于同一目录（或位于 build 目录）。";
        return false;
    }

    const SIZE_T byteCount = (dllPath.size() + 1) * sizeof(wchar_t);
    void* remoteBuffer = VirtualAllocEx(process, nullptr, byteCount, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (remoteBuffer == nullptr)
    {
        error = L"VirtualAllocEx 失败：" + Win32ErrorText(GetLastError());
        return false;
    }

    bool success = false;
    SIZE_T written = 0;
    if (!WriteProcessMemory(process, remoteBuffer, dllPath.c_str(), byteCount, &written) || written != byteCount)
    {
        error = L"WriteProcessMemory 失败：" + Win32ErrorText(GetLastError());
    }
    else
    {
        uintptr_t remoteLoadLibrary = GetRemoteProcAddress(process, L"kernel32.dll", "LoadLibraryW");
        if (remoteLoadLibrary == 0)
        {
            error = L"无法定位目标进程中的 LoadLibraryW。";
        }
        else
        {
            HANDLE thread = CreateRemoteThread(
                process, nullptr, 0,
                reinterpret_cast<LPTHREAD_START_ROUTINE>(remoteLoadLibrary),
                remoteBuffer, 0, nullptr);
            if (thread == nullptr)
            {
                error = L"CreateRemoteThread 失败：" + Win32ErrorText(GetLastError()) +
                        L"\n如果错误是“拒绝访问”，请尝试以管理员身份运行本注入器。";
            }
            else
            {
                DWORD wait = WaitForSingleObject(thread, 20000);
                if (wait == WAIT_OBJECT_0)
                {
                    DWORD exitCode = 0;
                    GetExitCodeThread(thread, &exitCode);
                    if (exitCode != 0)
                    {
                        success = true;
                    }
                    else
                    {
                        error = L"远程 LoadLibraryW 返回 0，DLL 加载失败。\n"
                                L"常见原因：目标游戏不是 64 位进程、缺少 VC 运行库，或 DLL 路径不可访问。";
                    }
                }
                else if (wait == WAIT_TIMEOUT)
                {
                    error = L"等待远程 LoadLibraryW 线程超时。";
                }
                else
                {
                    error = L"等待远程线程失败：" + Win32ErrorText(GetLastError());
                }
                CloseHandle(thread);
            }
        }
    }

    VirtualFreeEx(process, remoteBuffer, 0, MEM_RELEASE);
    return success;
}

bool EjectDll(HANDLE process, uintptr_t moduleBase, std::wstring& error)
{
    uintptr_t remoteFreeLibrary = GetRemoteProcAddress(process, L"kernel32.dll", "FreeLibrary");
    if (remoteFreeLibrary == 0)
    {
        error = L"无法定位目标进程中的 FreeLibrary。";
        return false;
    }
    HANDLE thread = CreateRemoteThread(
        process, nullptr, 0,
        reinterpret_cast<LPTHREAD_START_ROUTINE>(remoteFreeLibrary),
        reinterpret_cast<LPVOID>(moduleBase), 0, nullptr);
    if (thread == nullptr)
    {
        error = L"CreateRemoteThread(FreeLibrary) 失败：" + Win32ErrorText(GetLastError());
        return false;
    }
    DWORD wait = WaitForSingleObject(thread, 10000);
    DWORD exitCode = 0;
    if (wait == WAIT_OBJECT_0)
        GetExitCodeThread(thread, &exitCode);
    CloseHandle(thread);
    if (wait != WAIT_OBJECT_0)
    {
        error = L"等待远程 FreeLibrary 线程超时。";
        return false;
    }
    if (exitCode == 0)
    {
        error = L"远程 FreeLibrary 返回 0（卸载失败）。";
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Persistent inject options (config.ini [Options])
// ---------------------------------------------------------------------------
std::wstring ReadConfigValue(const wchar_t* section, const wchar_t* key, const wchar_t* defaultValue)
{
    wchar_t buffer[1024] = {};
    GetPrivateProfileStringW(section, key, defaultValue, buffer, 1024, GetConfigFilePath().c_str());
    return Trim(buffer);
}

bool ReadConfigBool(const wchar_t* key, bool defaultValue)
{
    std::wstring value = ReadConfigValue(L"Options", key, defaultValue ? L"1" : L"0");
    return value == L"1" || _wcsicmp(value.c_str(), L"true") == 0;
}

bool ParseIntStrict(const std::wstring& text, long& value)
{
    wchar_t* end = nullptr;
    value = wcstol(text.c_str(), &end, 10);
    return !text.empty() && end != nullptr && *end == L'\0';
}

bool ParseDoubleStrict(const std::wstring& text, double& value)
{
    wchar_t* end = nullptr;
    value = wcstod(text.c_str(), &end);
    return !text.empty() && end != nullptr && *end == L'\0';
}

void LoadSavedOptions(Options& options)
{
    options.fpsEnabled = ReadConfigBool(L"EnableFps", options.fpsEnabled);
    options.fovEnabled = ReadConfigBool(L"EnableFov", options.fovEnabled);
    options.debug = ReadConfigBool(L"DebugMode", options.debug);
    options.removeTeamProgress = ReadConfigBool(L"RemoveTeamProgress", options.removeTeamProgress);
    options.disableEventCameraMove = ReadConfigBool(L"DisableEventCameraMove", options.disableEventCameraMove);
    options.fixLowFovScene = ReadConfigBool(L"FixLowFovScene", options.fixLowFovScene);
    options.redirectCombine = ReadConfigBool(L"RedirectCombine", options.redirectCombine);
    options.fastSkipTalk = ReadConfigBool(L"FastSkipTalk", options.fastSkipTalk);
    options.disableFog = ReadConfigBool(L"DisableFog", options.disableFog);
    options.hideGrass = ReadConfigBool(L"HideGrass", options.hideGrass);
    options.hidePlayerInfo = ReadConfigBool(L"HidePlayerInfo", options.hidePlayerInfo);
    options.disableDamageText = ReadConfigBool(L"DisableDamageText", options.disableDamageText);
    options.displayPaimon = ReadConfigBool(L"DisplayPaimon", options.displayPaimon);
    options.gamepadHotSwitch = ReadConfigBool(L"GamepadHotSwitch", options.gamepadHotSwitch);
    options.inLevelClockPageSpeedUp = ReadConfigBool(L"InLevelClockPageSpeedUp", options.inLevelClockPageSpeedUp);
    options.legacyPaimonMenu = ReadConfigBool(L"LegacyPaimonMenu", options.legacyPaimonMenu);
    options.hideQuestBanner = ReadConfigBool(L"HideQuestBanner", options.hideQuestBanner);
    options.disablePlayerDiveMosaic = ReadConfigBool(L"DisablePlayerDiveMosaic", options.disablePlayerDiveMosaic);
    options.redirectCatherine = ReadConfigBool(L"RedirectCatherine", options.redirectCatherine);
    options.weakMapCheck = ReadConfigBool(L"WeakMapCheck", options.weakMapCheck);
    options.usingTouchScreen = ReadConfigBool(L"UsingTouchScreen", options.usingTouchScreen);
    options.resinOriginalAllowed = ReadConfigBool(L"ResinOriginalAllowed", options.resinOriginalAllowed);
    options.resinPrimogemAllowed = ReadConfigBool(L"ResinPrimogemAllowed", options.resinPrimogemAllowed);
    options.resinFragileAllowed = ReadConfigBool(L"ResinFragileAllowed", options.resinFragileAllowed);
    options.resinTransientAllowed = ReadConfigBool(L"ResinTransientAllowed", options.resinTransientAllowed);
    options.resinCondensedAllowed = ReadConfigBool(L"ResinCondensedAllowed", options.resinCondensedAllowed);

    long vk = 0;
    if (ParseIntStrict(ReadConfigValue(L"Options", L"CombineHotkeyVK", L"0"), vk)
        && (vk == 0 || (vk >= VK_F1 && vk <= VK_F12)))
        options.combineHotkey = static_cast<int>(vk);

    long fps = options.fps;
    if (ParseIntStrict(ReadConfigValue(L"Options", L"TargetFps", L""), fps) && fps >= 30 && fps <= 1000)
        options.fps = static_cast<int>(fps);

    double fov = options.fov;
    if (ParseDoubleStrict(ReadConfigValue(L"Options", L"TargetFov", L""), fov) && fov > 30.0 && fov <= 178.0)
        options.fov = static_cast<float>(fov);
}

void SaveOptions(const Options& options)
{
    const std::wstring file = GetConfigFilePath();
    wchar_t number[64] = {};

    WritePrivateProfileStringW(L"Options", L"EnableFps", options.fpsEnabled ? L"1" : L"0", file.c_str());
    swprintf_s(number, L"%d", options.fps);
    WritePrivateProfileStringW(L"Options", L"TargetFps", number, file.c_str());
    WritePrivateProfileStringW(L"Options", L"EnableFov", options.fovEnabled ? L"1" : L"0", file.c_str());
    swprintf_s(number, L"%.3f", static_cast<double>(options.fov));
    WritePrivateProfileStringW(L"Options", L"TargetFov", number, file.c_str());
    WritePrivateProfileStringW(L"Options", L"RemoveTeamProgress", options.removeTeamProgress ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"DisableEventCameraMove", options.disableEventCameraMove ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"FixLowFovScene", options.fixLowFovScene ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"RedirectCombine", options.redirectCombine ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"FastSkipTalk", options.fastSkipTalk ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"DisableFog", options.disableFog ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"HideGrass", options.hideGrass ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"HidePlayerInfo", options.hidePlayerInfo ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"DisableDamageText", options.disableDamageText ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"DisplayPaimon", options.displayPaimon ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"GamepadHotSwitch", options.gamepadHotSwitch ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"InLevelClockPageSpeedUp", options.inLevelClockPageSpeedUp ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"LegacyPaimonMenu", options.legacyPaimonMenu ? L"1" : L"0", file.c_str());
    swprintf_s(number, L"%d", options.combineHotkey);
    WritePrivateProfileStringW(L"Options", L"CombineHotkeyVK", number, file.c_str());
    WritePrivateProfileStringW(L"Options", L"HideQuestBanner", options.hideQuestBanner ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"DisablePlayerDiveMosaic", options.disablePlayerDiveMosaic ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"RedirectCatherine", options.redirectCatherine ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"WeakMapCheck", options.weakMapCheck ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"UsingTouchScreen", options.usingTouchScreen ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"ResinOriginalAllowed", options.resinOriginalAllowed ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"ResinPrimogemAllowed", options.resinPrimogemAllowed ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"ResinFragileAllowed", options.resinFragileAllowed ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"ResinTransientAllowed", options.resinTransientAllowed ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"ResinCondensedAllowed", options.resinCondensedAllowed ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Options", L"DebugMode", options.debug ? L"1" : L"0", file.c_str());
}

bool ReadUiOptions(HWND, Options& options)
{
    return g_ui.view->ReadOptions(options, true);
}

void UpdateControlStates()
{
    bool alive = g_ui.injected && g_ui.process != nullptr && !ProcessExited();
    g_ui.view->SetButtons(!g_ui.injected, g_ui.mapping != nullptr, alive);
}

const wchar_t* StateName(uint32_t state)
{
    switch (state)
    {
    case static_cast<uint32_t>(IslandState::None): return L"未初始化 (None)";
    case static_cast<uint32_t>(IslandState::Error): return L"错误 (Error)";
    case static_cast<uint32_t>(IslandState::Started): return L"已启动 (Started)";
    case static_cast<uint32_t>(IslandState::Stopped): return L"已停止 (Stopped)";
    default: return L"未知";
    }
}

void UpdateStatus()
{
    if (g_ui.view == nullptr || g_ui.env == nullptr)
        return;

    if (g_ui.injected && g_ui.process != nullptr && ProcessExited())
    {
        CloseHandle(g_ui.process);
        g_ui.process = nullptr;
        g_ui.injected = false;
        g_ui.pid = 0;
        g_ui.processName.clear();
        UpdateControlStates();
    }

    std::wstring text;

    // Process line
    if (g_ui.injected && g_ui.process != nullptr)
    {
        wchar_t line[256] = {};
        swprintf_s(line, L"游戏进程：%s（PID %lu，%s）——已注入\n",
            g_ui.processName.c_str(), g_ui.pid, g_ui.oversea ? L"国际服" : L"国服");
        text += line;
    }
    else
    {
        GameProcessInfo info;
        if (FindGameProcess(info))
        {
            wchar_t line[256] = {};
            swprintf_s(line, L"游戏进程：检测到 %s（PID %lu，%s）——尚未注入\n",
                info.name.c_str(), info.pid, info.oversea ? L"国际服" : L"国服");
            text += line;
        }
        else
        {
            text += L"游戏进程：未检测到（点击“启动原神并注入”会先启动游戏再注入）\n";
        }
    }

    // State line
    uint32_t state = static_cast<uint32_t>(g_ui.env->View.State);
    if (g_ui.injected)
    {
        wchar_t line[256] = {};
        uint32_t size = g_ui.env->View.Size;
        swprintf_s(line, L"DLL 状态：%s，结构大小 0x%X，UID %u\n", StateName(state), size, g_ui.env->View.Uid);
        text += line;
    }
    else
    {
        text += L"DLL 状态：未注入\n";
    }

    // Shared memory line
    text += L"共享内存：";
    if (g_ui.mapping == nullptr)
        text += L"不可用";
    else if (g_ui.mappingExisted)
        text += L"复用已有映射（可能来自 Snap Hutao 或上次会话）";
    else
        text += L"已创建";
    text += L"\n";

    // Options line
    wchar_t options[384] = {};
    bool fpsOn = g_ui.env->EnableSetTargetFrameRate != 0;
    bool fovOn = g_ui.env->EnableSetFieldOfView != 0;
    swprintf_s(options, L"当前选项：帧率解除 %s（%d FPS） | 视野解除 %s（FOV %g）\n",
        fpsOn ? L"开" : L"关", g_ui.env->TargetFrameRate,
        fovOn ? L"开" : L"关", static_cast<double>(g_ui.env->FieldOfView));
    text += options;
    wchar_t hotkeyName[16] = L"None";
    if (g_ui.env->CombineHotkey >= VK_F1 && g_ui.env->CombineHotkey <= VK_F12)
        swprintf_s(hotkeyName, L"F%d", g_ui.env->CombineHotkey - VK_F1 + 1);
    wchar_t featureOptions[1536] = {};
    swprintf_s(featureOptions,
        L"附加1：队伍进度条 %s | 元素爆发特写 %s | 反角色虚化 %s | 重定向合成 %s | 快速跳过对话 %s\n"
        L"附加2：移除迷雾 %s | 隐藏草地 %s | 隐藏玩家信息 %s | 伤害跳字 %s | 显示派蒙 %s\n"
        L"附加3：手柄热切换 %s | 时间动画移除 %s | 旧版派蒙菜单 %s | 合成台快捷键 %s\n"
        L"附加4：地图横幅移除 %s | 水下马赛克移除 %s | 凯瑟琳重定向 %s | 秘境开地图 %s | 触摸输入 %s\n"
        L"树脂项：原粹 %s | 原石 %s | 脆弱 %s | 须臾 %s | 浓缩 %s",
        g_ui.env->RemoveOpenTeamProgress != 0 ? L"开" : L"关",
        g_ui.env->DisableEventCameraMove != 0 ? L"开" : L"关",
        g_ui.env->DisablePlayerPerspective != 0 ? L"开" : L"关",
        g_ui.env->RedirectCombineEntry != 0 ? L"开" : L"关",
        g_ui.env->FastSkipTalk != 0 ? L"开" : L"关",
        g_ui.env->DisableFog != 0 ? L"开" : L"关",
        g_ui.env->HideGrass != 0 ? L"开" : L"关",
        g_ui.env->HidePlayerInfo != 0 ? L"开" : L"关",
        g_ui.env->DisableShowDamageText != 0 ? L"开" : L"关",
        g_ui.env->DisplayPaimon != 0 ? L"开" : L"关",
        g_ui.env->GamepadHotSwitchEnabled != 0 ? L"开" : L"关",
        g_ui.env->EnableInLevelClockPageSpeedUp != 0 ? L"开" : L"关",
        g_ui.env->LegacyPaimonMenu != 0 ? L"开" : L"关",
        hotkeyName,
        g_ui.env->HideQuestBanner != 0 ? L"开" : L"关",
        g_ui.env->DisablePlayerDiveMosaic != 0 ? L"开" : L"关",
        g_ui.env->RedirectCatherine != 0 ? L"开" : L"关",
        g_ui.env->WeakMapCheck != 0 ? L"开" : L"关",
        g_ui.env->UsingTouchScreen != 0 ? L"开" : L"关",
        g_ui.env->ResinListItemId000106Allowed != 0 ? L"开" : L"关",
        g_ui.env->ResinListItemId000201Allowed != 0 ? L"开" : L"关",
        g_ui.env->ResinListItemId107009Allowed != 0 ? L"开" : L"关",
        g_ui.env->ResinListItemId107012Allowed != 0 ? L"开" : L"关",
        g_ui.env->ResinListItemId220007Allowed != 0 ? L"开" : L"关");
    text += featureOptions;

    if (g_ui.injected && state == static_cast<uint32_t>(IslandState::Error))
        text += L"\n提示：DLL 初始化失败，可能是游戏版本不匹配或签名扫描失败。";
    else if (g_ui.injected)
        text += L"\n提示：可随时修改选项后点击“应用选项”实时生效；关闭本窗口不会卸载模块。";

    if (g_ui.mappingExisted)
    {
        std::wstring hostName;
        DWORD hostPid = 0;
        if (FindOtherHostProcess(hostName, hostPid))
        {
            wchar_t line[320] = {};
            swprintf_s(line,
                L"\n警告：检测到 %s（PID %lu）正在运行，共享内存可能由其托管并每 500ms 覆盖选项。",
                hostName.c_str(), hostPid);
            text += line;
        }
    }

    bool error = g_ui.injected && state == static_cast<uint32_t>(IslandState::Error);
    g_ui.view->SetStatus(text, g_ui.injected ? StateName(state) : L"未注入", error);
}

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------
enum class WaitResult
{
    Ready,
    ErrorState,
    Timeout,
    ProcessExited,
};

WaitResult WaitForDllReady(DWORD timeoutMs)
{
    ULONGLONG start = GetTickCount64();
    bool sawStarted = false;
    ULONGLONG startedAt = 0;
    while (GetTickCount64() - start < timeoutMs)
    {
        if (g_ui.process != nullptr && ProcessExited())
            return WaitResult::ProcessExited;
        uint32_t state = static_cast<uint32_t>(g_ui.env->View.State);
        if (state == static_cast<uint32_t>(IslandState::Error))
            return WaitResult::ErrorState;
        if (state == static_cast<uint32_t>(IslandState::Started))
        {
            if (!sawStarted)
            {
                sawStarted = true;
                startedAt = GetTickCount64();
            }
            else if (GetTickCount64() - startedAt >= 600)
            {
                return WaitResult::Ready;
            }
        }
        else
        {
            sawStarted = false;
        }
        Sleep(40);
    }
    return sawStarted ? WaitResult::Ready : WaitResult::Timeout;
}

void CloseProcessHandle()
{
    if (g_ui.process != nullptr)
    {
        CloseHandle(g_ui.process);
        g_ui.process = nullptr;
    }
    g_ui.pid = 0;
    g_ui.processName.clear();
    g_ui.injected = false;
}

void OnLaunchAndInject(HWND hwnd)
{
    Options options;
    if (!ReadUiOptions(hwnd, options))
        return;
    SaveOptions(options);

    if (g_ui.mapping == nullptr || g_ui.env == nullptr)
    {
        ShowError(hwnd, L"共享内存不可用，无法注入。");
        return;
    }

    if (g_ui.mappingExisted)
    {
        std::wstring hostName;
        DWORD hostPid = 0;
        if (FindOtherHostProcess(hostName, hostPid))
        {
            std::wstring message =
                L"检测到 " + hostName + L"（PID " + std::to_wstring(hostPid) + L"）正在运行。\n\n"
                L"它可能正在管理同一个共享内存，并每 500ms 覆盖帧率/视野选项，导致与本程序互相覆盖。\n"
                L"建议先关闭该程序再使用本注入器，或直接使用该程序自带的解锁设置。\n\n"
                L"是否仍要继续？";
            if (MessageBoxW(hwnd, message.c_str(), L"检测到其它宿主", MB_YESNO | MB_ICONWARNING) != IDYES)
                return;
        }
    }

    // First use (or path no longer valid): ask the user to pick the game executable.
    if (g_ui.gamePath.empty() || GetFileAttributesW(g_ui.gamePath.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        if (!SelectGamePath(hwnd))
        {
            if (g_ui.gamePath.empty())
            {
                ShowError(hwnd,
                    L"尚未选择原神游戏路径。\n\n"
                    L"请点击“选择游戏路径...”选择 YuanShen.exe（国服）或 GenshinImpact.exe（国际服）。");
            }
            return;
        }
    }

    GameProcessInfo info;
    bool launchedByUs = false;
    HANDLE launchedHandle = nullptr;
    if (!FindGameProcess(info))
    {
        std::wstring error;
        if (!LaunchGameProcess(g_ui.gamePath, launchedHandle, info.pid, error))
        {
            ShowError(hwnd, error);
            return;
        }
        info.name = FileNamePart(g_ui.gamePath);
        info.oversea = _wcsicmp(info.name.c_str(), L"GenshinImpact.exe") == 0;
        launchedByUs = true;
    }

    const DWORD access = PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE |
                         PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | SYNCHRONIZE;
    HANDLE process = nullptr;
    if (launchedByUs)
    {
        process = launchedHandle; // handle returned by CreateProcessW has full access
    }
    else
    {
        process = OpenProcess(access, FALSE, info.pid);
        if (process == nullptr)
        {
            DWORD error = GetLastError();
            ShowError(hwnd,
                L"无法打开游戏进程（PID " + std::to_wstring(info.pid) + L"）：" + Win32ErrorText(error) +
                L"\n\n如果提示“拒绝访问”，请以管理员身份运行本注入器。");
            return;
        }
    }

    CloseProcessHandle();
    g_ui.process = process;
    g_ui.pid = info.pid;
    g_ui.processName = info.name;
    g_ui.oversea = info.oversea;

    // Always write options & IsOversea before touching the DLL (and before a freshly launched game loads the DLL).
    WriteOptions(options, g_ui.oversea);
    UpdateControlStates();
    UpdateStatus();

    if (launchedByUs)
    {
        // Let the newly created game process finish its initial loading.
        WaitForInputIdle(process, 3000);
        if (ProcessExited())
        {
            ShowError(hwnd,
                L"游戏进程启动后立即退出。\n\n"
                L"请确认所选路径是正确的原神游戏程序（YuanShen.exe / GenshinImpact.exe），而非启动器。");
            CloseProcessHandle();
            UpdateControlStates();
            UpdateStatus();
            return;
        }
    }

    // If the DLL is already loaded (e.g. injector restarted or Snap Hutao launched the game), just reuse it.
    uintptr_t moduleBase = FindRemoteUnlockerModule(process);
    if (moduleBase != 0)
    {
        g_ui.injected = true;
        UpdateControlStates();
        UpdateStatus();
        ShowInfo(hwnd, L"目标进程中已经加载了 UnlockerIsland.dll，已直接应用当前选项。");
        return;
    }

    // Fresh injection: reset the view state so we can observe the DLL startup.
    g_ui.env->View.Size = 0;
    g_ui.env->View.State = IslandState::None;
    g_ui.env->View.LastError = 0;
    g_ui.env->View.Uid = 0;

    std::wstring dllError;
    std::wstring dllPath = ResolveDllForInjection(dllError);
    if (dllPath.empty())
    {
        ShowError(hwnd, L"找不到可注入的 UnlockerIsland.dll：\n" + dllError);
        CloseProcessHandle();
        UpdateControlStates();
        UpdateStatus();
        return;
    }
    std::wstring error;
    if (!InjectDll(process, dllPath, error))
    {
        ShowError(hwnd, L"注入失败：\n" + error);
        CloseProcessHandle();
        UpdateControlStates();
        UpdateStatus();
        return;
    }

    g_ui.injected = true;
    WaitResult result = WaitForDllReady(6000);
    UpdateControlStates();
    UpdateStatus();

    if (result == WaitResult::ProcessExited)
    {
        ShowError(hwnd, L"注入后游戏进程已退出。");
        CloseProcessHandle();
        UpdateControlStates();
        UpdateStatus();
        return;
    }
    if (result == WaitResult::ErrorState)
    {
        ShowError(hwnd,
            L"UnlockerIsland.dll 已加载，但初始化失败（State = Error）。\n\n"
            L"可能原因：游戏版本不匹配导致签名扫描失败，或游戏尚未完全加载。\n"
            L"可尝试等待游戏进入主界面后点击“卸载模块”再重新注入；也可以重启游戏后重试。");
        return;
    }
    if (result == WaitResult::Timeout)
    {
        ShowInfo(hwnd,
            L"UnlockerIsland.dll 已加载，但等待初始化状态超时。\n"
            L"请查看窗口中的状态信息；若状态为“已启动”，设置通常已经生效。");
        return;
    }

    ShowInfo(hwnd, launchedByUs
        ? L"已启动原神并注入成功，帧率/视野及所选功能已应用。\n\n提示：修改选项后点击“应用选项”可实时生效；关闭本窗口不会卸载模块，需要恢复默认请先点击“卸载模块”。"
        : L"注入成功，帧率/视野及所选功能已应用。\n\n提示：修改选项后点击“应用选项”可实时生效；关闭本窗口不会卸载模块，需要恢复默认请先点击“卸载模块”。");
}

void OnApply(HWND hwnd)
{
    if (g_ui.env == nullptr)
        return;
    Options options;
    if (!ReadUiOptions(hwnd, options))
        return;
    SaveOptions(options);

    bool oversea = g_ui.oversea;
    if (g_ui.process == nullptr || ProcessExited())
    {
        GameProcessInfo info;
        if (FindGameProcess(info))
            oversea = info.oversea;
    }
    WriteOptions(options, oversea);
    UpdateStatus();
}

void OnUnload(HWND hwnd)
{
    if (!g_ui.injected || g_ui.process == nullptr)
        return;

    int answer = MessageBoxW(hwnd,
        L"确定从游戏进程卸载 UnlockerIsland.dll 吗？\n卸载后帧率解除、视野解除及附加功能会立即失效。",
        L"卸载模块", MB_YESNO | MB_ICONQUESTION);
    if (answer != IDYES)
        return;

    uintptr_t moduleBase = FindRemoteUnlockerModule(g_ui.process);
    if (moduleBase == 0)
    {
        ShowError(hwnd, L"未能在目标进程中找到 UnlockerIsland 模块。");
        return;
    }

    std::wstring error;
    if (!EjectDll(g_ui.process, moduleBase, error))
    {
        ShowError(hwnd, L"卸载失败：\n" + error);
        return;
    }

    // Give DllMain(DLL_PROCESS_DETACH) a moment, then verify.
    Sleep(150);
    uintptr_t stillThere = FindRemoteUnlockerModule(g_ui.process);
    CloseProcessHandle();
    UpdateControlStates();
    UpdateStatus();
    if (stillThere != 0)
    {
        ShowError(hwnd, L"已调用远程 FreeLibrary，但模块仍存在于目标进程中（可能仍被引用）。");
        return;
    }
    ShowInfo(hwnd, L"UnlockerIsland.dll 已从游戏进程卸载。");
}

// Apply an existing session's values before creating the WinUI controls.
void InitializeOptionsFromExistingMapping(Options& options)
{
    if (!g_ui.mappingExisted || g_ui.env == nullptr)
        return;
    const IslandEnvironment* env = g_ui.env;
    if (env->View.Size != sizeof(IslandEnvironment))
        return;

    options.fpsEnabled = env->EnableSetTargetFrameRate != 0;
    if (env->TargetFrameRate >= 30 && env->TargetFrameRate <= 1000)
        options.fps = env->TargetFrameRate;
    options.fovEnabled = env->EnableSetFieldOfView != 0;
    if (env->FieldOfView > 30.0f && env->FieldOfView <= 178.0f)
        options.fov = env->FieldOfView;
    options.debug = env->DebugMode != 0;
    options.removeTeamProgress = env->RemoveOpenTeamProgress != 0;
    options.disableEventCameraMove = env->DisableEventCameraMove != 0;
    options.fixLowFovScene = env->DisablePlayerPerspective != 0;
    options.redirectCombine = env->RedirectCombineEntry != 0;
    options.fastSkipTalk = env->FastSkipTalk != 0;
    options.disableFog = env->DisableFog != 0;
    options.hideGrass = env->HideGrass != 0;
    options.hidePlayerInfo = env->HidePlayerInfo != 0;
    options.disableDamageText = env->DisableShowDamageText != 0;
    options.displayPaimon = env->DisplayPaimon != 0;
    options.gamepadHotSwitch = env->GamepadHotSwitchEnabled != 0;
    options.inLevelClockPageSpeedUp = env->EnableInLevelClockPageSpeedUp != 0;
    options.legacyPaimonMenu = env->LegacyPaimonMenu != 0;
    options.hideQuestBanner = env->HideQuestBanner != 0;
    options.disablePlayerDiveMosaic = env->DisablePlayerDiveMosaic != 0;
    options.redirectCatherine = env->RedirectCatherine != 0;
    options.weakMapCheck = env->WeakMapCheck != 0;
    options.usingTouchScreen = env->UsingTouchScreen != 0;
    options.resinOriginalAllowed = env->ResinListItemId000106Allowed != 0;
    options.resinPrimogemAllowed = env->ResinListItemId000201Allowed != 0;
    options.resinFragileAllowed = env->ResinListItemId107009Allowed != 0;
    options.resinTransientAllowed = env->ResinListItemId107012Allowed != 0;
    options.resinCondensedAllowed = env->ResinListItemId220007Allowed != 0;
    bool hotkeyValid = env->CombineHotkey >= VK_F1 && env->CombineHotkey <= VK_F12;
    options.combineHotkey = hotkeyValid ? env->CombineHotkey : 0;
}

void SaveWindowState(const Options* options, ui::Theme theme)
{
    if (options)
        SaveOptions(*options);
    const wchar_t* value = theme == ui::Theme::Dark ? L"Dark" :
        theme == ui::Theme::Light ? L"Light" : L"System";
    WritePrivateProfileStringW(L"Settings", L"Theme", value, GetConfigFilePath().c_str());
}

int ShowSettingsWindow()
{
    ui::WindowSettings settings{};
    g_ui.gamePath = LoadConfiguredGamePath();
    settings.path = g_ui.gamePath;
    settings.promptForPath = settings.path.empty() ||
        GetFileAttributesW(settings.path.c_str()) == INVALID_FILE_ATTRIBUTES;
    auto theme = ReadConfigValue(L"Settings", L"Theme", L"System");
    if (theme == L"Dark") settings.theme = ui::Theme::Dark;
    if (theme == L"Light") settings.theme = ui::Theme::Light;
    LoadSavedOptions(settings.initial);
    InitializeOptionsFromExistingMapping(settings.initial);

    settings.ready = [](ui::SettingsView& view, const Options& initial) {
        g_ui.view = &view;
        // NumberBox.Text isn't populated until the first layout pass.
        if (!g_ui.mappingExisted)
            WriteOptions(initial, false);
        UpdateControlStates();
        UpdateStatus();
    };
    settings.browse = [](HWND hwnd) {
        SelectGamePath(hwnd);
        UpdateStatus();
    };
    settings.start = OnLaunchAndInject;
    settings.apply = OnApply;
    settings.unload = OnUnload;
    settings.refresh = UpdateStatus;
    settings.closing = SaveWindowState;

    std::wstring error;
    int result = ui::Run(settings, error);
    g_ui.view = nullptr;
    if (result != 0)
        ShowError(nullptr, L"WinUI 3 窗口启动失败。\n" + error);
    return result;
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    if (!IsProcessElevated())
    {
        ShowError(nullptr,
            L"本程序需要管理员权限才能运行。\n\n"
            L"请右键点击 UnlockerIslandInjector.exe，选择“以管理员身份运行”。");
        return 1;
    }

    // Bootstrap DLL is embedded in the exe (ID 101) and loaded dynamically;
    // MddBootstrapInitialize is reached through the delay-load import so the
    // already-loaded module is reused. Full builds additionally install the
    // embedded runtime prerequisites silently on first run if they are missing.
    std::wstring bootstrapError;
    if (!LoadBootstrapModule(bootstrapError))
    {
        ShowError(nullptr, L"无法加载 Microsoft.WindowsAppRuntime.Bootstrap.dll。\n" + bootstrapError);
        return 1;
    }
#ifdef INJECTOR_WITH_RUNTIME
    std::wstring runtimeError;
    if (!EnsureWindowsAppRuntime(runtimeError))
    {
        ShowError(nullptr, L"Windows App Runtime 运行库准备失败。\n" + runtimeError);
        return 1;
    }
#endif

    if (!OpenOrCreateEnvironment())
    {
        std::wstring error = L"无法创建/打开共享内存 '" + std::wstring(kIslandEnvironmentName) + L"'：\n" + Win32ErrorText(GetLastError());
        ShowError(nullptr, error);
        return 1;
    }

    int result = ShowSettingsWindow();
    CloseProcessHandle();
    if (g_ui.env != nullptr)
        UnmapViewOfFile(g_ui.env);
    if (g_ui.mapping != nullptr)
        CloseHandle(g_ui.mapping);
    return result;
}
