// Reconstructed feature classes (21 IFunction implementations).
// Original vtable slots: [0] dtor, [1] Init, [2] Apply, [3] GetDetour, [4] IsEnabled,
// [5] unused no-op, [6] GetId.
#include "Common.h"
#include "Patterns.inc"
#include <cwchar>

// Trampolines / captured game addresses shared between the feature classes and their detours.
static void* g_origPlayerPerspective = nullptr;
static void* g_origPlayerDiveMosaic = nullptr;
static void* g_origOpenTeam = nullptr;
static void* g_origQuestBanner = nullptr;
static void* g_origCameraMove = nullptr;
static void* g_origDamageText = nullptr;
static void* g_origSetupResinList = nullptr;
static void* g_origObjectActive = nullptr;
static void* g_origSetupPlayerProfilePage = nullptr;
static void* g_origCombineEntry = nullptr;
static void* g_origCheckCanOpenMap = nullptr;
static void* g_origSetupPaimonConfig = nullptr;
static void* g_origAvatarPaimonDisappear = nullptr;
static void* g_origInLevelClockOkButton = nullptr;
static void* g_inLevelClockClosePage = nullptr;
static void* g_origCatherineEntry = nullptr;
static void* g_origCatherineOpenDialog = nullptr;
static void* g_resolvedCatherineOpenDialog = nullptr;   // original global 0x18004AEA0
static void* g_resolvedExplorationEntry = nullptr;      // original global 0x18004AE70
static void* g_dialogSystem = nullptr;                  // original global 0x18004AEF0

// ===========================================================================
// 0. FovOverride
// ===========================================================================
void FovOverride::Init()
{
    // Nothing to install: the actual override lives in the SetFov core hook (SetFovDetour).
}

bool FovOverride::IsEnabled()
{
    return g_env->EnableSetFieldOfView != 0;
}

// ===========================================================================
// 1. DisablePlayerPerspective
// ===========================================================================
void DisablePlayerPerspective::Init()
{
    if (g_env->Offsets.PlayerPerspective == 0)
        return;
    void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.PlayerPerspective));
    if (target == nullptr)
        return;
    g_origPlayerPerspective = CreateHook(target, reinterpret_cast<void*>(&DisablePlayerPerspective::Detour));
}

void DisablePlayerPerspective::Detour(void* self, void* arg)
{
    if (g_env->DisablePlayerPerspective == 0 || g_resistState)
    {
        if (g_origPlayerPerspective != nullptr)
            reinterpret_cast<void(__fastcall*)(void*, void*)>(g_origPlayerPerspective)(self, arg);
    }
}

void* DisablePlayerPerspective::GetDetour()
{
    return reinterpret_cast<void*>(&DisablePlayerPerspective::Detour);
}

bool DisablePlayerPerspective::IsEnabled()
{
    return g_env->DisablePlayerPerspective != 0;
}

// ===========================================================================
// 2. DisablePlayerDiveMosaic
// ===========================================================================
void DisablePlayerDiveMosaic::Init()
{
    if (g_env->Offsets.PlayerDiveMosaic == 0)
        return;
    uintptr_t targetAddress = GetAddressFromRva(g_env->Offsets.PlayerDiveMosaic);
    if (targetAddress == 0)
        return;
    uint8_t* target = reinterpret_cast<uint8_t*>(targetAddress);
    if (target[0] == 0xE8)
    {
        // Replace the call with `mov eax, 0`.
        static const uint8_t kPatch[5] = { 0xB8, 0x00, 0x00, 0x00, 0x00 };
        m_patch = CreateInlinePatch(target, 5, kPatch);
        if (m_patch != nullptr && IsDebugMode())
            LogLine("DisablePlayerDiveMosaic: Patched PlayerDiveMosaic call.");
    }
    else
    {
        g_origPlayerDiveMosaic = CreateHook(target, reinterpret_cast<void*>(&DisablePlayerDiveMosaic::Detour));
    }
}

void DisablePlayerDiveMosaic::Apply()
{
    if (m_patch != nullptr)
        SetPatchApplied(m_patch, g_env->DisablePlayerDiveMosaic != 0);
}

void DisablePlayerDiveMosaic::Detour(void* self, void* arg)
{
    if (g_env->DisablePlayerDiveMosaic != 0)
        return; // skip original while enabled
    if (g_origPlayerDiveMosaic != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, void*)>(g_origPlayerDiveMosaic)(self, arg);
}

void* DisablePlayerDiveMosaic::GetDetour()
{
    return reinterpret_cast<void*>(&DisablePlayerDiveMosaic::Detour);
}

// ===========================================================================
// 3. DisableFog
// ===========================================================================
void DisableFog::Init()
{
    if (g_env->Offsets.SetFog == 0)
        return;
    g_game.SetFog = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.SetFog));
}

void DisableFog::Apply()
{
    if (g_game.SetFog != nullptr)
        reinterpret_cast<void(__fastcall*)(bool)>(g_game.SetFog)(g_env->DisableFog == 0);
}

bool DisableFog::IsEnabled()
{
    return g_env->DisableFog != 0;
}

// ===========================================================================
// 4. EnableSetFps
// ===========================================================================
static bool g_fpsResistLogged = false;

void EnableSetFps::Init()
{
    // Hook GetFps so that the game's FPS setting is clamped to 60/45/30 buckets when queried.
    if (g_env->Offsets.GetFps != 0)
    {
        void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.GetFps));
        if (target != nullptr)
            g_game.GetFps = CreateHook(target, reinterpret_cast<void*>(&EnableSetFps::GetFpsDetour));
    }
    if (g_env->Offsets.SetFps != 0)
        g_game.SetFps = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.SetFps));
}

int EnableSetFps::GetFpsDetour()
{
    if (g_game.GetFps == nullptr)
        return 60;
    int fps = reinterpret_cast<int(__fastcall*)()>(g_game.GetFps)();
    if (fps >= 60)
        return 60;
    if (fps >= 45)
        return 45;
    if (fps >= 30)
        return 30;
    return fps;
}

void EnableSetFps::Apply()
{
    if (g_game.SetFps == nullptr)
        return;
    bool resist = g_resistState;
    if (resist)
    {
        if (!g_fpsResistLogged)
        {
            if (IsDebugMode())
                LogLine("[EnableSetFps] fps was resisted");
            g_fpsResistLogged = true;
        }
        reinterpret_cast<void(__fastcall*)(uint32_t)>(g_game.SetFps)(60);
        return;
    }
    g_fpsResistLogged = false;
    if (g_env->EnableSetTargetFrameRate != 0)
        reinterpret_cast<void(__fastcall*)(uint32_t)>(g_game.SetFps)(static_cast<uint32_t>(g_env->TargetFrameRate));
}

void* EnableSetFps::GetDetour()
{
    return reinterpret_cast<void*>(&EnableSetFps::GetFpsDetour);
}

bool EnableSetFps::IsEnabled()
{
    return g_env->EnableSetTargetFrameRate != 0;
}

// ===========================================================================
// 5. RemoveTeamProgress
// ===========================================================================
void RemoveTeamProgress::Init()
{
    if (g_env->Offsets.CheckEnter != 0)
        g_game.CheckEnter = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.CheckEnter));
    if (g_env->Offsets.OpenTeamAdvanced != 0)
        g_game.OpenTeamAdvanced = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.OpenTeamAdvanced));
    if (g_env->Offsets.OpenTeam != 0)
    {
        void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.OpenTeam));
        if (target != nullptr)
            g_origOpenTeam = CreateHook(target, reinterpret_cast<void*>(&RemoveTeamProgress::Detour));
    }
}

void RemoveTeamProgress::Detour(void* self)
{
    if (g_env->RemoveOpenTeamProgress != 0 && g_game.CheckEnter != nullptr
        && g_game.OpenTeamAdvanced != nullptr && !g_resistState)
    {
        if (reinterpret_cast<bool(__fastcall*)(void*)>(g_game.CheckEnter)(self))
        {
            reinterpret_cast<void(__fastcall*)(void*)>(g_game.OpenTeamAdvanced)(nullptr);
            return;
        }
    }
    if (g_origOpenTeam != nullptr)
        reinterpret_cast<void(__fastcall*)(void*)>(g_origOpenTeam)(self);
}

void* RemoveTeamProgress::GetDetour()
{
    return reinterpret_cast<void*>(&RemoveTeamProgress::Detour);
}

bool RemoveTeamProgress::IsEnabled()
{
    return g_env->RemoveOpenTeamProgress != 0;
}

// ===========================================================================
// 6. HideQuestBanner
// ===========================================================================
void HideQuestBanner::Init()
{
    if (g_env->Offsets.ObjectActive != 0)
        g_game.ObjectActive = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.ObjectActive));
    if (g_env->Offsets.FindString != 0)
        g_game.FindString = reinterpret_cast<FindStringFn_t>(GetAddressFromRva(g_env->Offsets.FindString));
    if (g_env->Offsets.FindObject != 0)
        g_game.FindObject = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.FindObject));
    if (g_env->Offsets.QuestBanner != 0)
    {
        void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.QuestBanner));
        if (target != nullptr)
            g_origQuestBanner = CreateHook(target, reinterpret_cast<void*>(&HideQuestBanner::Detour));
    }
}

void HideQuestBanner::Detour(void* self)
{
    if (g_origQuestBanner != nullptr)
        reinterpret_cast<void(__fastcall*)(void*)>(g_origQuestBanner)(self);

    if (g_env->HideQuestBanner == 0 || g_game.ObjectActive == nullptr)
        return;

    if (g_env->IsOversea == 0)
    {
        void* field = *reinterpret_cast<void**>(static_cast<char*>(self) + 0x378);
        if (field != nullptr)
        {
            void* component = *reinterpret_cast<void**>(static_cast<char*>(field) + 0xC8);
            if (component != nullptr)
            {
                reinterpret_cast<void(__fastcall*)(void*, int)>(g_game.ObjectActive)(component, 0);
                return;
            }
        }
    }

    if (g_game.FindString != nullptr && g_game.FindObject != nullptr)
    {
        void* found = g_game.FindString("/Canvas/Pages/InLevelMapPage/GrpMap/GrpPointTips/Layout/QuestBanner");
        if (found != nullptr)
        {
            void* component = reinterpret_cast<void*(__fastcall*)(void*)>(g_game.FindObject)(found);
            if (component != nullptr)
                reinterpret_cast<void(__fastcall*)(void*, int)>(g_game.ObjectActive)(component, 0);
        }
    }
}

void* HideQuestBanner::GetDetour()
{
    return reinterpret_cast<void*>(&HideQuestBanner::Detour);
}

bool HideQuestBanner::IsEnabled()
{
    return g_env->HideQuestBanner != 0;
}

// ===========================================================================
// 7. DisableCameraMove
// ===========================================================================
void DisableCameraMove::Init()
{
    if (g_env->Offsets.CameraMove == 0)
        return;
    void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.CameraMove));
    if (target != nullptr)
        g_origCameraMove = CreateHook(target, reinterpret_cast<void*>(&DisableCameraMove::Detour));
}

int DisableCameraMove::Detour(void* self, void* arg)
{
    if (g_env->DisableEventCameraMove != 0 && !g_resistState)
        return 1;
    if (g_origCameraMove != nullptr)
        return reinterpret_cast<int(__fastcall*)(void*, void*)>(g_origCameraMove)(self, arg);
    return 1;
}

void* DisableCameraMove::GetDetour()
{
    return reinterpret_cast<void*>(&DisableCameraMove::Detour);
}

bool DisableCameraMove::IsEnabled()
{
    return g_env->DisableEventCameraMove != 0;
}

// ===========================================================================
// 8. DisableDamageText
// ===========================================================================
void DisableDamageText::Init()
{
    if (g_env->Offsets.DamageText == 0)
        return;
    void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.DamageText));
    if (target != nullptr)
        g_origDamageText = CreateHook(target, reinterpret_cast<void*>(&DisableDamageText::Detour));
}

void DisableDamageText::Detour(void* a1, void* a2, void* a3, void* a4)
{
    if (g_env->DisableShowDamageText != 0 && !g_resistState)
        return; // skip original
    if (g_origDamageText != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, void*, void*, void*)>(g_origDamageText)(a1, a2, a3, a4);
}

void* DisableDamageText::GetDetour()
{
    return reinterpret_cast<void*>(&DisableDamageText::Detour);
}

bool DisableDamageText::IsEnabled()
{
    return g_env->DisableShowDamageText != 0;
}

// ===========================================================================
// 9. TouchMode
// ===========================================================================
// Original 0x180016650: patch the `call` at matchedFunction+5 to jump through a near
// trampoline that sets edx=1, r8d=0 before calling the original call target.
static PatchRecord* PatchTouchInputSwitchDeviceCall(uintptr_t function, uint8_t* patchBytesOut)
{
    uintptr_t callSite = function + 5;
    uint8_t* p = reinterpret_cast<uint8_t*>(callSite);
    if (p[0] != 0xE8)
    {
        if (IsDebugMode())
            LogLine("[TouchMode] SwitchDevice call opcode not found");
        return nullptr;
    }
    uintptr_t originalTarget = ResolveRel32Target(callSite, 1, 5);
    if (originalTarget == 0)
    {
        if (IsDebugMode())
            LogLine("[TouchMode] SwitchDevice target not resolved");
        return nullptr;
    }
    uint8_t* trampoline = static_cast<uint8_t*>(AllocateNearMemory(reinterpret_cast<void*>(callSite), 0x20));
    if (trampoline == nullptr)
    {
        if (IsDebugMode())
            LogLine("[TouchMode] Failed to allocate near trampoline");
        return nullptr;
    }
    // mov edx, 1 ; xor r8d, r8d ; jmp originalTarget
    trampoline[0] = 0xBA;
    trampoline[1] = 0x01; trampoline[2] = 0x00; trampoline[3] = 0x00; trampoline[4] = 0x00;
    trampoline[5] = 0x45; trampoline[6] = 0x31; trampoline[7] = 0xC0;
    trampoline[8] = 0xE9;
    int32_t rel = static_cast<int32_t>(originalTarget - (reinterpret_cast<uintptr_t>(trampoline) + 0xD));
    memcpy(trampoline + 9, &rel, 4);
    FlushInstructionCache(GetCurrentProcess(), trampoline, 0xD);

    patchBytesOut[0] = 0xE8;
    int32_t callRel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(trampoline) - (callSite + 5));
    memcpy(patchBytesOut + 1, &callRel, 4);
    return CreateInlinePatch(reinterpret_cast<void*>(callSite), 5, patchBytesOut);
}

void TouchMode::Init()
{
    if (g_env->Offsets.TouchInput != 0)
        g_game.TouchInput = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.TouchInput));
    if (g_env->Offsets.KeyboardMouseInput != 0)
        g_game.KeyboardMouseInput = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.KeyboardMouseInput));

    if (g_game.TouchInput != nullptr)
    {
        uintptr_t function = ScanPattern(kPat_TouchModeExtra);
        if (function != 0)
        {
            m_patch = PatchTouchInputSwitchDeviceCall(function, m_patchBytes);
            if (m_patch != nullptr)
                SetPatchApplied(m_patch, g_env->UsingTouchScreen != 0);
        }
    }
}

void TouchMode::Apply()
{
    m_lastEnabled = g_env->UsingTouchScreen;
    if (m_patch != nullptr)
        SetPatchApplied(m_patch, m_lastEnabled != 0);

    void* function = (m_lastEnabled != 0) ? g_game.TouchInput : g_game.KeyboardMouseInput;
    if (function != nullptr)
        reinterpret_cast<void(__fastcall*)(int)>(function)(0);
}

bool TouchMode::IsEnabled()
{
    return g_env->UsingTouchScreen != m_lastEnabled;
}

// ===========================================================================
// 10. ResinItem
// ===========================================================================
void ResinItem::Init()
{
    if (g_env->Offsets.SetupResinList == 0 || g_env->Offsets.ResinList == 0)
        return;
    void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.SetupResinList));
    if (target != nullptr)
        g_origSetupResinList = CreateHook(target, reinterpret_cast<void*>(&ResinItem::Detour));
}

void ResinItem::Detour(void* self)
{
    if (g_origSetupResinList != nullptr)
        reinterpret_cast<void(__fastcall*)(void*)>(g_origSetupResinList)(self);

    char* holder = *reinterpret_cast<char**>(static_cast<char*>(self) + g_env->Offsets.ResinList);
    if (holder == nullptr)
        return;
    void* data = *reinterpret_cast<void**>(holder + 0x10);
    if (data == nullptr)
        return;
    int count = *reinterpret_cast<int*>(holder + 0x18);
    if (count <= 0)
        return;
    if (static_cast<uint64_t>(count) > *reinterpret_cast<uint64_t*>(static_cast<char*>(data) + 0x18))
        return;

    int write = 0;
    for (int i = 0; i < count; ++i)
    {
        char* array = *reinterpret_cast<char**>(holder + 0x10);
        uint64_t value = *reinterpret_cast<uint64_t*>(array + 0x20 + static_cast<size_t>(i) * 8);
        uint32_t lo = static_cast<uint32_t>(value);
        uint32_t hi = static_cast<uint32_t>(value >> 32);
        bool keep = true;
        if ((lo == 0x6A || hi == 0x6A) && g_env->ResinListItemId000106Allowed == 0)
            keep = false;
        else if ((lo == 0xC9 || hi == 0xC9) && g_env->ResinListItemId000201Allowed == 0)
            keep = false;
        else if ((lo == 0x1A201 || hi == 0x1A201) && g_env->ResinListItemId107009Allowed == 0)
            keep = false;
        else if ((lo == 0x1A204 || hi == 0x1A204) && g_env->ResinListItemId107012Allowed == 0)
            keep = false;
        else if ((lo == 0x35B67 || hi == 0x35B67) && g_env->ResinListItemId220007Allowed == 0)
            keep = false;

        if (keep)
        {
            if (write != i)
                *reinterpret_cast<uint64_t*>(array + 0x20 + static_cast<size_t>(write) * 8) = value;
            ++write;
        }
    }

    if (write != count)
    {
        char* array = *reinterpret_cast<char**>(holder + 0x10);
        for (int k = write; k < count; ++k)
            *reinterpret_cast<uint64_t*>(array + 0x20 + static_cast<size_t>(k) * 8) = 0;
        (*reinterpret_cast<int*>(holder + 0x1C))++;
        *reinterpret_cast<int*>(holder + 0x18) = write;
    }
}

void* ResinItem::GetDetour()
{
    return reinterpret_cast<void*>(&ResinItem::Detour);
}

bool ResinItem::IsEnabled()
{
    return g_env->ResinListItemId000106Allowed == 0 || g_env->ResinListItemId000201Allowed == 0
        || g_env->ResinListItemId107009Allowed == 0 || g_env->ResinListItemId107012Allowed == 0
        || g_env->ResinListItemId220007Allowed == 0;
}

// ===========================================================================
// 11. DisplayPaimon
// ===========================================================================
void DisplayPaimon::Init()
{
    g_game.DisplayPaimonInstance = this; // original global 0x18004AEE8
    if (g_env->Offsets.IsObjectActive != 0)
        g_game.IsObjectActive = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.IsObjectActive));
    if (g_env->Offsets.AvatarPaimonAppear != 0)
        g_game.AvatarPaimonAppear = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.AvatarPaimonAppear));
    if (g_env->Offsets.AvatarPaimonDisappear != 0)
    {
        void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.AvatarPaimonDisappear));
        if (target != nullptr)
            g_origAvatarPaimonDisappear = CreateHook(target, reinterpret_cast<void*>(&DisplayPaimon::DisappearDetour));
    }
}

void DisplayPaimon::DisappearDetour(void* self, void* callback, uint8_t directly)
{
    if (g_origAvatarPaimonDisappear != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, void*, uint8_t)>(g_origAvatarPaimonDisappear)(self, callback, directly);

    if (g_env->DisplayPaimon != 0 && g_game.DisplayPaimonInstance != nullptr)
    {
        LogFormat("DisplayPaimon: AvatarPaimonDisappear called (callback=%p, directly=%d)", callback, static_cast<int>(directly));
        DisplayPaimon* instance = static_cast<DisplayPaimon*>(g_game.DisplayPaimonInstance);
        instance->m_visibleLogged = false;
        instance->m_nextTriggerTick = GetTickCount64() + 2500;
    }
}

bool DisplayPaimon::HasActivePaimon()
{
    if (g_game.IsObjectActive == nullptr)
        return false;
    void* objects[3] = { m_paimon, m_dive, m_beyd };
    for (void* object : objects)
    {
        if (object != nullptr && reinterpret_cast<bool(__fastcall*)(void*)>(g_game.IsObjectActive)(object))
            return true;
    }
    return false;
}

void DisplayPaimon::ResolveCache(uint64_t now)
{
    void* paimon = nullptr;
    void* dive = nullptr;
    void* beyd = nullptr;
    if (g_game.FindString != nullptr && g_game.FindObject != nullptr)
    {
        auto find = [](const char* path) -> void*
        {
            void* found = g_game.FindString(path);
            if (found != nullptr)
                return reinterpret_cast<void*(__fastcall*)(void*)>(g_game.FindObject)(found);
            return nullptr;
        };
        paimon = find("/EntityRoot/OtherGadgetRoot/NPC_Guide_Paimon(Clone)");
        dive = find("/EntityRoot/OtherGadgetRoot/NPC_Guide_Paimon_Dive(Clone)");
        beyd = find("/EntityRoot/OtherGadgetRoot/Beyd_NPC_Kanban_Paimon(Clone)");
    }

    bool oldHasCache = m_hasCache;
    bool changed = (paimon != m_paimon || dive != m_dive || beyd != m_beyd);
    m_paimon = paimon;
    m_dive = dive;
    m_beyd = beyd;
    m_lastResolveTick = now;
    m_hasCache = (paimon != nullptr || dive != nullptr || beyd != nullptr);

    if (!oldHasCache)
    {
        if (!m_hasCache)
        {
            if (!m_cacheMissLogged)
            {
                m_cacheMissLogged = true;
                if (IsDebugMode())
                    LogLine("DisplayPaimon: cache miss - ");
            }
        }
        else
        {
            m_cacheMissLogged = false;
            LogFormat("DisplayPaimon: cache resolved (paimon=%p dive=%p beyd=%p)", paimon, dive, beyd);
        }
    }
    else if (changed)
    {
        LogFormat("DisplayPaimon: cache changed (paimon=%p dive=%p beyd=%p)", paimon, dive, beyd);
    }
}

void DisplayPaimon::Tick(uint64_t now)
{
    if (!(!m_showPending && m_hasCache && (now - m_lastResolveTick) < 30000))
    {
        ResolveCache(now);
        m_showPending = false;
    }

    if (!m_hasCache)
    {
        m_lastTriggerTick = now;
        if (IsDebugMode())
            LogLine("DisplayPaimon: triggering AvatarPaimonAppear");
        reinterpret_cast<void(__fastcall*)(void*, void*, uint8_t)>(g_game.AvatarPaimonAppear)(nullptr, nullptr, 1);
        m_nextTriggerTick = now + 10000;
        return;
    }

    if (HasActivePaimon())
    {
        if (!m_visibleLogged)
        {
            m_visibleLogged = true;
            if (IsDebugMode())
                LogLine("DisplayPaimon: Paimon is visible");
        }
    }
    else
    {
        if (m_visibleLogged)
        {
            m_visibleLogged = false;
            if (IsDebugMode())
                LogLine("DisplayPaimon: Paimon is hidden");
        }
        if (m_lastTriggerTick == 0 || (now - m_lastTriggerTick) >= 5000)
        {
            m_lastTriggerTick = now;
            if (IsDebugMode())
                LogLine("DisplayPaimon: triggering AvatarPaimonAppear");
            reinterpret_cast<void(__fastcall*)(void*, void*, uint8_t)>(g_game.AvatarPaimonAppear)(nullptr, nullptr, 1);
            m_showPending = true;
        }
    }
    m_nextTriggerTick = now + 5000;
}

void DisplayPaimon::Apply()
{
    if (g_env->DisplayPaimon == 0)
    {
        m_nextTriggerTick = 0;
        return;
    }
    if (g_game.DisplayPaimonInstance == nullptr || g_game.AvatarPaimonAppear == nullptr)
        return;
    uint64_t now = GetTickCount64();
    if (now - m_lastCheckTick < 250)
        return;
    m_lastCheckTick = now;
    if (m_nextTriggerTick != 0 && now < m_nextTriggerTick)
        return;
    Tick(now);
}

bool DisplayPaimon::IsEnabled()
{
    return g_env->DisplayPaimon != 0;
}

// ===========================================================================
// 12. HidePlayerInfo
// ===========================================================================
void HidePlayerInfo::Init()
{
    if (g_env->Offsets.FindString != 0)
        g_game.FindString = reinterpret_cast<FindStringFn_t>(GetAddressFromRva(g_env->Offsets.FindString));
    if (g_env->Offsets.FindObject != 0)
        g_game.FindObject = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.FindObject));
    if (g_env->Offsets.ObjectActive != 0)
        g_game.ObjectActive = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.ObjectActive));
    if (g_env->Offsets.SetupPlayerProfilePage != 0)
    {
        void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.SetupPlayerProfilePage));
        if (target != nullptr)
            g_origSetupPlayerProfilePage = CreateHook(target, reinterpret_cast<void*>(&HidePlayerInfo::Detour));
    }
}

void HidePlayerInfo::Detour(void* self)
{
    if (g_origSetupPlayerProfilePage != nullptr)
        reinterpret_cast<void(__fastcall*)(void*)>(g_origSetupPlayerProfilePage)(self);

    if (g_env->HidePlayerInfo == 0 || g_game.FindString == nullptr || g_game.FindObject == nullptr || g_game.ObjectActive == nullptr)
        return;

    static const char* const kPaths[] = {
        "/Canvas/Pages/PlayerProfilePage/GrpProfile/Right/GrpPlayerCard/UID/Layout/PlayerID",
        "/Canvas/Pages/PlayerProfilePage/GrpProfile/Right/GrpPlayerCard/Layout/PlayerName/TxtName",
        "/Canvas/Pages/PlayerProfilePage/GrpProfile/Right/GrpPlayerCard/Layout/Birthday/TxtDate",
    };
    for (const char* path : kPaths)
    {
        void* found = g_game.FindString(path);
        if (found == nullptr)
            continue;
        void* component = reinterpret_cast<void*(__fastcall*)(void*)>(g_game.FindObject)(found);
        if (component != nullptr)
            reinterpret_cast<void(__fastcall*)(void*, int)>(g_game.ObjectActive)(component, 0);
    }
}

void* HidePlayerInfo::GetDetour()
{
    return reinterpret_cast<void*>(&HidePlayerInfo::Detour);
}

bool HidePlayerInfo::IsEnabled()
{
    return g_env->HidePlayerInfo != 0;
}

// ===========================================================================
// 13. HideGrass
// ===========================================================================
void HideGrass::Init()
{
    if (g_env->Offsets.ObjectActive != 0)
    {
        g_game.ObjectActive = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.ObjectActive));
        if (g_game.ObjectActive != nullptr)
            g_origObjectActive = CreateHook(g_game.ObjectActive, reinterpret_cast<void*>(&HideGrass::Detour));
    }
    if (g_env->Offsets.GetName != 0)
        g_game.GetName = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.GetName));
}

void HideGrass::Detour(void* object, int active)
{
    if (g_env->HideGrass != 0 && !g_resistState && active != 0 && g_game.GetName != nullptr)
    {
        void* nameInfo = reinterpret_cast<void*(__fastcall*)(void*)>(g_game.GetName)(object);
        if (nameInfo != nullptr)
        {
            const wchar_t* name = reinterpret_cast<const wchar_t*>(static_cast<char*>(nameInfo) + 0x14);
            if (wcsstr(name, L"_Grass_") != nullptr)
            {
                static const wchar_t* const kAreas[] = {
                    L"Area_Ndkl_", L"Area_Nt_", L"Area_Fd_", L"Area_Xm_",
                    L"Area_Ly_", L"Stages_M", L"BigWorld_",
                };
                for (const wchar_t* area : kAreas)
                {
                    if (wcsstr(name, area) != nullptr)
                    {
                        LogWideName(name);
                        return; // suppress original ObjectActive
                    }
                }
            }
        }
    }
    if (g_origObjectActive != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, int)>(g_origObjectActive)(object, active);
}

void* HideGrass::GetDetour()
{
    return reinterpret_cast<void*>(&HideGrass::Detour);
}

bool HideGrass::IsEnabled()
{
    return g_env->HideGrass != 0;
}

// ===========================================================================
// 14. GamepadHotSwitchFunc
// ===========================================================================
void GamepadHotSwitchFunc::Init()
{
    if (g_env->Offsets.TouchInput != 0)
        g_game.TouchInput = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.TouchInput));
    if (g_env->Offsets.KeyboardMouseInput != 0)
        g_game.KeyboardMouseInput = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.KeyboardMouseInput));
    if (g_env->Offsets.JoypadInput != 0)
        g_game.JoypadInput = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.JoypadInput));

    uintptr_t target = ResolveClientPattern(kPat_GamepadHotSwitch_CN, kPat_GamepadHotSwitch_OS);
    if (target != 0)
    {
        m_patchBytes[0] = 0xB0;
        m_patchBytes[1] = 0x01; // mov al, 1
        m_patch = CreateInlinePatch(reinterpret_cast<void*>(target), 2, m_patchBytes);
        if (m_patch != nullptr && IsDebugMode())
            LogFormat("[GamepadHotSwitch] Patch at %p", reinterpret_cast<void*>(target));
    }
    else if (g_game.KeyboardMouseInput != nullptr && g_game.JoypadInput != nullptr)
    {
        StartXInputHotSwitch();
    }
    else if (IsDebugMode())
    {
        LogLine("[GamepadHotSwitch] Disabled.");
    }
}

void GamepadHotSwitchFunc::Apply()
{
    m_lastEnabled = g_env->GamepadHotSwitchEnabled != 0 ? 1 : 0;
    if (m_patch != nullptr)
    {
        SetPatchApplied(m_patch, m_lastEnabled != 0);
        return;
    }
    SetInputStateEnabled(m_lastEnabled != 0);
}

bool GamepadHotSwitchFunc::IsEnabled()
{
    return (g_env->GamepadHotSwitchEnabled != 0 ? 1 : 0) != m_lastEnabled;
}

// ===========================================================================
// 15. InLevelClockPageSpeedUp
// ===========================================================================
void InLevelClockPageSpeedUp::Init()
{
    g_game.InLevelClockExtra = reinterpret_cast<void*>(ScanPattern(kPat_InLevelClockExtra));
    if (g_env->Offsets.InLevelClockPageOkButtonClicked != 0)
    {
        void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.InLevelClockPageOkButtonClicked));
        if (target != nullptr)
            g_origInLevelClockOkButton = CreateHook(target, reinterpret_cast<void*>(&InLevelClockPageSpeedUp::Detour));
    }
    if (g_env->Offsets.InLevelClockPageCloseButtonClicked != 0)
        g_inLevelClockClosePage = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.InLevelClockPageCloseButtonClicked));
}

void InLevelClockPageSpeedUp::Detour(void* self)
{
    if (g_env->EnableInLevelClockPageSpeedUp != 0 && g_game.InLevelClockExtra != nullptr && g_inLevelClockClosePage != nullptr)
    {
        if (g_origInLevelClockOkButton != nullptr)
            reinterpret_cast<void(__fastcall*)(void*)>(g_origInLevelClockOkButton)(self);

        void* extra = g_game.InLevelClockExtra;
        EnqueueDelayedTask(GetTickCount64() + 100, [self, extra]()
        {
            reinterpret_cast<void(__fastcall*)(void*, int)>(extra)(self, 0);
        });
        reinterpret_cast<void(__fastcall*)(void*, int)>(g_inLevelClockClosePage)(self, 0);
        return;
    }
    if (g_origInLevelClockOkButton != nullptr)
        reinterpret_cast<void(__fastcall*)(void*)>(g_origInLevelClockOkButton)(self);
}

void* InLevelClockPageSpeedUp::GetDetour()
{
    return reinterpret_cast<void*>(&InLevelClockPageSpeedUp::Detour);
}

bool InLevelClockPageSpeedUp::IsEnabled()
{
    return g_env->EnableInLevelClockPageSpeedUp != 0;
}

// ===========================================================================
// 16. CombineHotkey
// ===========================================================================
void CombineHotkey::Init()
{
    if (g_env->Offsets.FindString != 0)
        g_game.FindString = reinterpret_cast<FindStringFn_t>(GetAddressFromRva(g_env->Offsets.FindString));
    if (g_env->Offsets.CombineEntryPartner != 0)
        g_game.CombineEntryPartner = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.CombineEntryPartner));
    if (g_env->Offsets.CombineEntry != 0)
    {
        void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.CombineEntry));
        if (target != nullptr)
            g_origCombineEntry = CreateHook(target, reinterpret_cast<void*>(&CombineHotkey::Detour));
    }
    if (g_env->Offsets.CheckEnter != 0)
        g_game.CheckEnter = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.CheckEnter));
}

void CombineHotkey::Detour(void* self)
{
    if (g_env->RedirectCombineEntry != 0 && !g_resistState
        && g_game.FindString != nullptr && g_game.CombineEntryPartner != nullptr)
    {
        void* page = g_game.FindString("SynthesisPage");
        if (page != nullptr)
        {
            bool handled = reinterpret_cast<bool(__fastcall*)(void*, void*, void*, void*, void*, void*)>(g_game.CombineEntryPartner)(
                page, nullptr, nullptr, nullptr, nullptr, nullptr);
            if (handled)
                return; // skip original CombineEntry
        }
    }
    if (g_origCombineEntry != nullptr)
        reinterpret_cast<void(__fastcall*)(void*)>(g_origCombineEntry)(self);
}

void CombineHotkey::Apply()
{
    if (!g_combineHotkeyPressed)
        return;
    g_combineHotkeyPressed = false;
    if (g_game.CheckEnter == nullptr)
        return;
    if (!reinterpret_cast<bool(__fastcall*)(void*)>(g_game.CheckEnter)(nullptr))
        return;
    if (g_game.FindString == nullptr || g_game.CombineEntryPartner == nullptr)
        return;
    void* page = g_game.FindString("SynthesisPage");
    if (page == nullptr)
        return;
    reinterpret_cast<bool(__fastcall*)(void*, void*, void*, void*, void*, void*)>(g_game.CombineEntryPartner)(
        page, nullptr, nullptr, nullptr, nullptr, nullptr);
}

void* CombineHotkey::GetDetour()
{
    return reinterpret_cast<void*>(&CombineHotkey::Detour);
}

bool CombineHotkey::IsEnabled()
{
    return true; // 0x180015DB0: always true
}

// ===========================================================================
// 17. WeakMapCheck
// ===========================================================================
void WeakMapCheck::Init()
{
    if (g_env->Offsets.CheckCanOpenMap == 0)
        return;
    void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.CheckCanOpenMap));
    if (target != nullptr)
        g_origCheckCanOpenMap = CreateHook(target, reinterpret_cast<void*>(&WeakMapCheck::Detour));
}

bool WeakMapCheck::Detour(void* a1, void* a2)
{
    if (g_env->WeakMapCheck != 0)
        return false;
    if (g_origCheckCanOpenMap != nullptr)
        return reinterpret_cast<bool(__fastcall*)(void*, void*)>(g_origCheckCanOpenMap)(a1, a2);
    return true;
}

void* WeakMapCheck::GetDetour()
{
    return reinterpret_cast<void*>(&WeakMapCheck::Detour);
}

bool WeakMapCheck::IsEnabled()
{
    return g_env->WeakMapCheck != 0;
}

// ===========================================================================
// 18. FastSkipTalk
// ===========================================================================
static void* VerifyFastSkipTarget(uintptr_t target)
{
    if (target == 0)
        return nullptr;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(target);
    if (p[8] != 0x80 || p[9] != 0x3D || p[0xE] != 1)
        return nullptr;
    // `cmp byte ptr [rip+disp32], 1` at target+8 -> address of the compared byte.
    return reinterpret_cast<void*>(ResolveRel32Target(target + 8, 2, 7));
}

bool FastSkipTalk::CheckHook(void* object)
{
    if (object == nullptr)
        return false;
    if (g_game.FastSkipTalkCheckTarget != nullptr)
    {
        if (reinterpret_cast<bool(__fastcall*)()>(g_game.FastSkipTalkCheckTarget)())
            return true;
    }
    if (g_game.FastSkipTalkCompareByte != nullptr && *reinterpret_cast<uint8_t*>(g_game.FastSkipTalkCompareByte) == 1)
        return false;

    void* holder = *reinterpret_cast<void**>(static_cast<char*>(object) + 0x2E0);
    if (holder == nullptr)
        return false;
    if (*reinterpret_cast<void**>(static_cast<char*>(holder) + 0x10) == nullptr)
        return false;
    void* component = *reinterpret_cast<void**>(static_cast<char*>(holder) + 0x88);
    if (component != nullptr && *reinterpret_cast<void**>(static_cast<char*>(component) + 0x10) != nullptr)
    {
        uintptr_t isObjectActive = GetAddressFromRva(g_env->Offsets.IsObjectActive);
        if (isObjectActive == 0)
            return false;
        if (reinterpret_cast<bool(__fastcall*)(void*)>(isObjectActive)(component))
            return false;
    }

    if (*reinterpret_cast<uint8_t*>(static_cast<char*>(object) + 0x30C) != 0)
        return true;
    if (*reinterpret_cast<uint8_t*>(static_cast<char*>(object) + 0x34E) == 0)
        return true;
    return false;
}

void FastSkipTalk::Init()
{
    if (g_env->Offsets.FastSkipTalk == 0)
        return;
    uintptr_t callSite = GetAddressFromRva(g_env->Offsets.FastSkipTalk);
    if (callSite == 0)
        return;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(callSite);
    if (p[0] != 0xE8)
    {
        if (IsDebugMode())
            LogLine("FastSkipTalk: check function target not resolved.");
        return;
    }
    uintptr_t target = ResolveRel32Target(callSite, 1, 5);
    if (target == 0)
    {
        if (IsDebugMode())
            LogLine("FastSkipTalk: check function target not resolved.");
        return;
    }
    g_game.FastSkipTalkCheckTarget = reinterpret_cast<void*>(target);
    g_game.FastSkipTalkCompareByte = VerifyFastSkipTarget(target);

    uint8_t* trampoline = static_cast<uint8_t*>(AllocateNearMemory(reinterpret_cast<void*>(callSite), 0x20));
    if (trampoline == nullptr)
    {
        if (IsDebugMode())
            LogLine("FastSkipTalk: Failed to allocate near trampoline.");
        return;
    }
    // mov rax, &FastSkipTalk::CheckHook ; jmp rax
    trampoline[0] = 0x48;
    trampoline[1] = 0xB8;
    uint64_t hookAddress = reinterpret_cast<uint64_t>(&FastSkipTalk::CheckHook);
    memcpy(trampoline + 2, &hookAddress, 8);
    trampoline[10] = 0xFF;
    trampoline[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), trampoline, 12);

    m_patchBytes[0] = 0xE8;
    int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(trampoline) - (callSite + 5));
    memcpy(m_patchBytes + 1, &rel, 4);
    m_patch = CreateInlinePatch(reinterpret_cast<void*>(callSite), 5, m_patchBytes);
    if (m_patch == nullptr)
        return;

    m_lastEnabled = g_env->FastSkipTalk != 0;
    if (m_lastEnabled)
    {
        SetPatchApplied(m_patch, true);
        if (IsDebugMode())
            LogLine("FastSkipTalk: dialogue cooldown bypass applied.");
    }
}

void FastSkipTalk::Apply()
{
    if (m_patch == nullptr)
        return;
    bool nowEnabled = g_env->FastSkipTalk != 0;
    if (nowEnabled == m_lastEnabled)
        return;
    m_lastEnabled = nowEnabled;
    SetPatchApplied(m_patch, nowEnabled);
    if (IsDebugMode())
        LogLine(nowEnabled ? "FastSkipTalk: dialogue cooldown bypass applied."
                           : "FastSkipTalk: dialogue cooldown bypass reverted.");
}

// ===========================================================================
// 19. CatherineRedirect
// ===========================================================================
// 0x180018C20: FindString("0") -> ExplorationEntry(nullptr, found)
static bool TryRedirectViaExplorationEntry()
{
    if (g_resolvedExplorationEntry == nullptr || g_game.FindString == nullptr)
        return false;
    void* found = g_game.FindString("0");
    if (found == nullptr)
        return false;
    return reinterpret_cast<bool(__fastcall*)(void*, void*)>(g_resolvedExplorationEntry)(nullptr, found);
}

// 0x180018BB0: captured dialog system -> resolved CatherineOpenDialog(dialogSystem, 0)
static bool TryRedirectViaDialogSystem()
{
    if (g_dialogSystem == nullptr)
    {
        if (IsDebugMode())
            LogLine("CatherineRedirect: dialog system not captured yet - falling back to the original flow");
        return false;
    }
    if (g_resolvedCatherineOpenDialog == nullptr)
        return false;
    reinterpret_cast<void(__fastcall*)(void*, void*)>(g_resolvedCatherineOpenDialog)(g_dialogSystem, nullptr);
    return true;
}

void CatherineRedirect::Init()
{
    uint32_t entryRva = g_env->Offsets.CatherineEntry;
    uint32_t openRva = g_env->Offsets.CatherineOpenDialog;
    bool sameOffset = false;

    if (entryRva != 0)
    {
        void* target = reinterpret_cast<void*>(GetAddressFromRva(entryRva));
        if (target != nullptr)
        {
            if (entryRva == openRva)
            {
                sameOffset = true;
                g_origCatherineEntry = CreateHook(target, reinterpret_cast<void*>(&CatherineRedirect::EntryCombinedDetour));
            }
            else
            {
                g_origCatherineEntry = CreateHook(target, reinterpret_cast<void*>(&CatherineRedirect::EntryDetour));
            }
        }
    }
    if (openRva != 0)
    {
        g_resolvedCatherineOpenDialog = reinterpret_cast<void*>(GetAddressFromRva(openRva));
        if (!sameOffset && g_resolvedCatherineOpenDialog != nullptr)
            g_origCatherineOpenDialog = CreateHook(g_resolvedCatherineOpenDialog, reinterpret_cast<void*>(&CatherineRedirect::OpenDialogDetour));
    }
    if (g_env->Offsets.CatherineDialogCtor != 0)
        g_game.CatherineDialogCtor = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.CatherineDialogCtor));
    if (g_env->Offsets.ExplorationEntry != 0)
        g_resolvedExplorationEntry = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.ExplorationEntry));
    if (g_env->Offsets.FindString != 0 && g_game.FindString == nullptr)
        g_game.FindString = reinterpret_cast<FindStringFn_t>(GetAddressFromRva(g_env->Offsets.FindString));
}

void CatherineRedirect::EntryDetour(void* a1, void* a2, void* a3)
{
    uint32_t counter = ++g_redirectCounter;
    if (g_env->RedirectCatherine != 0 && !g_redirectInProgress && !g_resistState)
    {
        g_redirectInProgress = true;
        bool redirected = (counter & 1) ? TryRedirectViaExplorationEntry() : TryRedirectViaDialogSystem();
        g_redirectInProgress = false;
        if (redirected)
            return;
    }
    if (g_origCatherineEntry != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, void*, void*)>(g_origCatherineEntry)(a1, a2, a3);
}

void CatherineRedirect::EntryCombinedDetour(void* a1, void* a2, void* a3)
{
    if (g_origCatherineEntry == nullptr)
        return;
    uint32_t counter = ++g_redirectCounter;
    if (g_env->RedirectCatherine != 0 && !g_redirectInProgress && !g_resistState)
    {
        g_redirectInProgress = true;
        bool redirected = (counter & 1) ? TryRedirectViaExplorationEntry() : false;
        g_redirectInProgress = false;
        if (redirected)
            return;
    }
    reinterpret_cast<void(__fastcall*)(void*, void*, void*)>(g_origCatherineEntry)(a1, a2, a3);
}

void CatherineRedirect::OpenDialogDetour(void* a1, void* a2)
{
    if (a1 != nullptr && g_dialogSystem == nullptr)
    {
        g_dialogSystem = a1;
        LogFormat("CatherineRedirect: dialog system captured from ctor (%p)", a1);
    }
    if (g_origCatherineOpenDialog != nullptr)
        reinterpret_cast<void(__fastcall*)(void*, void*)>(g_origCatherineOpenDialog)(a1, a2);
}

void* CatherineRedirect::GetDetour()
{
    return reinterpret_cast<void*>(&CatherineRedirect::EntryDetour);
}

bool CatherineRedirect::IsEnabled()
{
    return g_env->RedirectCatherine != 0;
}

// ===========================================================================
// 20. LegacyPaimonMenu
// ===========================================================================
void LegacyPaimonMenu::PatchEntryConfigs()
{
    uintptr_t base = GetGameModuleBase();
    uintptr_t block = *reinterpret_cast<uintptr_t*>(base + g_env->Offsets.UIEntryConfigStaticBlock);
    uintptr_t field = *reinterpret_cast<uintptr_t*>(block + g_env->Offsets.UIEntryConfigStaticField);
    uintptr_t holder = *reinterpret_cast<uintptr_t*>(field + g_env->Offsets.UIEntryConfigEntryConfigs);
    if (holder == 0)
        return;

    int count = *reinterpret_cast<int*>(holder + 0x18);
    char* entries = *reinterpret_cast<char**>(holder + 0x10);
    int newValue = g_env->LegacyPaimonMenu != 0 ? 2 : 1;

    for (int i = 0; i < count; ++i)
    {
        char* entry = entries + static_cast<size_t>(i) * 0x28;
        int entryType = *reinterpret_cast<int*>(entry + 0x20);
        if (entryType == 0x26 || entryType == 0x29)
        {
            const char* name = entryType == 0x26 ? "BeyondMall" : "BeyondRecommended";
            int oldValue = *reinterpret_cast<int*>(entry + 0x40);
            LogFormat("LegacyPaimonMenu: entryType=%d (%s), teyvatList %d -> %d",
                      entryType, name, oldValue, newValue);
            *reinterpret_cast<int*>(entry + 0x40) = newValue;
        }
    }
}

void LegacyPaimonMenu::Init()
{
    if (g_env->Offsets.SetupPaimonConfig == 0)
        return;
    void* target = reinterpret_cast<void*>(GetAddressFromRva(g_env->Offsets.SetupPaimonConfig));
    if (target == nullptr)
        return;
    g_origSetupPaimonConfig = CreateHook(target, reinterpret_cast<void*>(&LegacyPaimonMenu::Detour));
}

void LegacyPaimonMenu::Detour(void* self)
{
    try
    {
        PatchEntryConfigs();
    }
    catch (...)
    {
        if (IsDebugMode())
            LogLine("LegacyPaimonMenu: patch failed");
    }
    if (g_origSetupPaimonConfig != nullptr)
        reinterpret_cast<void(__fastcall*)(void*)>(g_origSetupPaimonConfig)(self);
}

void* LegacyPaimonMenu::GetDetour()
{
    return reinterpret_cast<void*>(&LegacyPaimonMenu::Detour);
}

bool LegacyPaimonMenu::IsEnabled()
{
    return g_env->LegacyPaimonMenu != 0;
}
