// Entry point, initialization thread and feature registration.
// Original functions:
//   0x1800025C0 user DllMain (called from CRT startup 0x18001BEB0)
//   0x180002640 InitHook (thread entry)
//   0x180012900 RegisterFeaturesAndHooks
#include "Common.h"
#include "Patterns.inc"

// ---------------------------------------------------------------------------
// Debug-mode configuration dump (shape of the original std::cout prints)
// ---------------------------------------------------------------------------
static void PrintConfigDebug()
{
    if (g_env == nullptr)
        return;
    std::cout << "Snap.Hutao.Remastered.UnlockerIsland loaded in debug mode." << std::endl;
    std::cout << "=== HookEnvironment Config ===" << std::endl;
    std::cout << "Uid = " << g_env->View.Uid << std::endl;
    std::cout << "IsOversea = " << g_env->IsOversea << std::endl;
    std::cout << "ProvideOffsets = " << g_env->ProvideOffsets << std::endl;
    std::cout << "EnableSetFov = " << g_env->EnableSetFieldOfView << " (FOV=" << g_env->FieldOfView << ")" << std::endl;
    std::cout << "DisablePlayerPerspective = " << g_env->DisablePlayerPerspective << std::endl;
    std::cout << "DisablePlayerDiveMosaic = " << g_env->DisablePlayerDiveMosaic << std::endl;
    std::cout << "DisableFog = " << g_env->DisableFog << std::endl;
    std::cout << "EnableSetFps = " << g_env->EnableSetTargetFrameRate << " (TargetFps=" << g_env->TargetFrameRate << ")" << std::endl;
    std::cout << "RemoveTeamProgress = " << g_env->RemoveOpenTeamProgress << std::endl;
    std::cout << "HideQuestBanner = " << g_env->HideQuestBanner << std::endl;
    std::cout << "DisableCameraMove = " << g_env->DisableEventCameraMove << std::endl;
    std::cout << "DisableDamageText = " << g_env->DisableShowDamageText << std::endl;
    std::cout << "TouchMode = " << g_env->UsingTouchScreen << std::endl;
    std::cout << "RedirectCombine = " << g_env->RedirectCombineEntry << std::endl;
    std::cout << "ResinItem000106 = " << g_env->ResinListItemId000106Allowed << std::endl;
    std::cout << "ResinItem000201 = " << g_env->ResinListItemId000201Allowed << std::endl;
    std::cout << "ResinItem107009 = " << g_env->ResinListItemId107009Allowed << std::endl;
    std::cout << "ResinItem107012 = " << g_env->ResinListItemId107012Allowed << std::endl;
    std::cout << "ResinItem220007 = " << g_env->ResinListItemId220007Allowed << std::endl;
    std::cout << "DisplayPaimon = " << g_env->DisplayPaimon << std::endl;
    std::cout << "DebugMode = " << g_env->DebugMode << std::endl;
    std::cout << "HidePlayerInfo = " << g_env->HidePlayerInfo << std::endl;
    std::cout << "HideGrass = " << g_env->HideGrass << std::endl;
    std::cout << "GamepadHotSwitch = " << g_env->GamepadHotSwitchEnabled << std::endl;
    std::cout << "InLevelClockPageSpeedUp = " << g_env->EnableInLevelClockPageSpeedUp << std::endl;
    std::cout << std::hex << "CombineHotkey = 0x" << g_env->CombineHotkey << std::dec << std::endl;
    std::cout << "WeakMapCheck = " << g_env->WeakMapCheck << std::endl;
    std::cout << "FastSkipTalk = " << g_env->FastSkipTalk << std::endl;
    std::cout << "RedirectCatherine = " << g_env->RedirectCatherine << std::endl;
    std::cout << "LegacyPaimonMenu = " << g_env->LegacyPaimonMenu << std::endl;
}

static void PrintOffsetsDebug()
{
    const HookFunctionOffsets& o = g_env->Offsets;
    std::cout << "HookFunctionOffsets g_Offsets = {" << std::endl;
    std::cout << std::hex;
    std::cout << "    /* SetUid */ 0x" << o.SetUid << std::endl;
    std::cout << "    /* SetFov */ 0x" << o.SetFov << std::endl;
    std::cout << "    /* SetFog */ 0x" << o.SetFog << std::endl;
    std::cout << "    /* GetFps */ 0x" << o.GetFps << std::endl;
    std::cout << "    /* SetFps */ 0x" << o.SetFps << std::endl;
    std::cout << "    /* OpenTeam */ 0x" << o.OpenTeam << std::endl;
    std::cout << "    /* OpenTeamAdvanced */ 0x" << o.OpenTeamAdvanced << std::endl;
    std::cout << "    /* CheckEnter */ 0x" << o.CheckEnter << std::endl;
    std::cout << "    /* QuestBanner */ 0x" << o.QuestBanner << std::endl;
    std::cout << "    /* FindObject */ 0x" << o.FindObject << std::endl;
    std::cout << "    /* ObjectActive */ 0x" << o.ObjectActive << std::endl;
    std::cout << "    /* CameraMove */ 0x" << o.CameraMove << std::endl;
    std::cout << "    /* DamageText */ 0x" << o.DamageText << std::endl;
    std::cout << "    /* TouchInput */ 0x" << o.TouchInput << std::endl;
    std::cout << "    /* KeyboardMouseInput */ 0x" << o.KeyboardMouseInput << std::endl;
    std::cout << "    /* JoypadInput */ 0x" << o.JoypadInput << std::endl;
    std::cout << "    /* CombineEntry */ 0x" << o.CombineEntry << std::endl;
    std::cout << "    /* CombineEntryPartner */ 0x" << o.CombineEntryPartner << std::endl;
    std::cout << "    /* SetupResinList */ 0x" << o.SetupResinList << std::endl;
    std::cout << "    /* ResinList */ 0x" << o.ResinList << std::endl;
    std::cout << "    /* FindString */ 0x" << o.FindString << std::endl;
    std::cout << "    /* PlayerPerspective */ 0x" << o.PlayerPerspective << std::endl;
    std::cout << "    /* IsObjectActive */ 0x" << o.IsObjectActive << std::endl;
    std::cout << "    /* GameUpdate */ 0x" << o.GameUpdate << std::endl;
    std::cout << "    /* CatherineEntry */ 0x" << o.CatherineEntry << std::endl;
    std::cout << "    /* SetupPlayerProfilePage */ 0x" << o.SetupPlayerProfilePage << std::endl;
    std::cout << "    /* SetWaterMaskUID */ 0x" << o.SetWaterMaskUID << std::endl;
    std::cout << "    /* FastSkipTalk */ 0x" << o.FastSkipTalk << std::endl;
    std::cout << "    /* SetText */ 0x" << o.SetText << std::endl;
    std::cout << "    /* AvatarPaimonAppear */ 0x" << o.AvatarPaimonAppear << std::endl;
    std::cout << "    /* AvatarPaimonDisappear */ 0x" << o.AvatarPaimonDisappear << std::endl;
    std::cout << "    /* GetComponent */ 0x" << o.GetComponent << std::endl;
    std::cout << "    /* PlayerDiveMosaic */ 0x" << o.PlayerDiveMosaic << std::endl;
    std::cout << "    /* GetName */ 0x" << o.GetName << std::endl;
    std::cout << "    /* CheckCanOpenMap */ 0x" << o.CheckCanOpenMap << std::endl;
    std::cout << "    /* InLevelClockPageOkButtonClicked */ 0x" << o.InLevelClockPageOkButtonClicked << std::endl;
    std::cout << "    /* InLevelClockPageCloseButtonClicked */ 0x" << o.InLevelClockPageCloseButtonClicked << std::endl;
    std::cout << "    /* ClosePage */ 0x" << o.ClosePage << std::endl;
    std::cout << "    /* CatherineOpenDialog */ 0x" << o.CatherineOpenDialog << std::endl;
    std::cout << "    /* CatherineDialogCtor */ 0x" << o.CatherineDialogCtor << std::endl;
    std::cout << "    /* ExplorationEntry */ 0x" << o.ExplorationEntry << std::endl;
    std::cout << "    /* SetupPaimonConfig */ 0x" << o.SetupPaimonConfig << std::endl;
    std::cout << "    /* UIEntryConfigStaticBlock */ 0x" << o.UIEntryConfigStaticBlock << std::endl;
    std::cout << "    /* UIEntryConfigStaticField */ 0x" << o.UIEntryConfigStaticField << std::endl;
    std::cout << "    /* UIEntryConfigEntryConfigs */ 0x" << o.UIEntryConfigEntryConfigs << std::endl;
    std::cout << "}" << std::endl;
    std::cout << std::dec;
}

// ---------------------------------------------------------------------------
// 0x180012900
// ---------------------------------------------------------------------------
void RegisterFeaturesAndHooks()
{
    HookFunctionOffsets& offsets = g_env->Offsets;

    if (g_env->ProvideOffsets == 0)
        ResolveOffsetsBySignature(offsets);
    ResolveOffsetsFallback(offsets);

    // Resolve SetupPaimonConfig and derive the UIEntryConfig offsets from its code.
    if (offsets.SetupPaimonConfig == 0)
    {
        uintptr_t found = ScanPattern(kPat_SetupPaimonConfig);
        if (found != 0)
            offsets.SetupPaimonConfig = GetRvaFromAddress(found);
    }
    if (offsets.SetupPaimonConfig != 0
        && (offsets.UIEntryConfigStaticBlock == 0 || offsets.UIEntryConfigStaticField == 0 || offsets.UIEntryConfigEntryConfigs == 0))
    {
        uint32_t block = 0, field = 0, entry = 0;
        if (ExtractUIEntryConfigOffsets(offsets.SetupPaimonConfig, block, field, entry))
        {
            offsets.UIEntryConfigStaticBlock = block;
            offsets.UIEntryConfigStaticField = field;
            offsets.UIEntryConfigEntryConfigs = entry;
        }
        else
        {
            if (IsDebugMode())
                LogLine("LegacyPaimonMenu: UIEntryConfig access not found in SetupPaimonConfig - feature disabled");
            offsets.SetupPaimonConfig = 0;
        }
    }

    // Create all feature objects in the same order as the original.
    g_functions.push_back(new FovOverride());
    g_functions.push_back(new DisablePlayerPerspective());
    g_functions.push_back(new DisablePlayerDiveMosaic());
    g_functions.push_back(new DisableFog());
    g_functions.push_back(new EnableSetFps());
    g_functions.push_back(new RemoveTeamProgress());
    g_functions.push_back(new HideQuestBanner());
    g_functions.push_back(new DisableCameraMove());
    g_functions.push_back(new DisableDamageText());
    g_functions.push_back(new TouchMode());
    g_functions.push_back(new ResinItem());
    g_functions.push_back(new DisplayPaimon());
    g_functions.push_back(new HidePlayerInfo());
    g_functions.push_back(new HideGrass());
    g_functions.push_back(new GamepadHotSwitchFunc());
    g_functions.push_back(new InLevelClockPageSpeedUp());
    g_functions.push_back(new CombineHotkey());
    g_functions.push_back(new WeakMapCheck());
    g_functions.push_back(new FastSkipTalk());
    g_functions.push_back(new CatherineRedirect());
    g_functions.push_back(new LegacyPaimonMenu());

    for (IFunction* function : g_functions)
        function->Init();

    // Core hooks (SetFov, SetUid, GameUpdate, SetWaterMaskUID).
    InstallCoreHooks();
}

// ---------------------------------------------------------------------------
// 0x180002640 InitHook thread entry
// ---------------------------------------------------------------------------
static bool InitHook()
{
    // 1. Open the host-created shared memory section.
    HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kIslandEnvironmentName);
    if (mapping != nullptr)
    {
        g_env = static_cast<IslandEnvironment*>(MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0));
    }
    // The original dereferences g_env unconditionally from here on (the host must have created
    // the section before injection). Guarding only against a null view in the reconstruction.
    if (g_env == nullptr)
        return false;

    g_env->View.Size = sizeof(IslandEnvironment); // 0x140
    g_env->View.State = IslandState::Started;     // 2

    // 2. Game module must be loaded.
    if (GetModuleHandleW(L"YuanShen.exe") == nullptr && GetModuleHandleW(L"GenshinImpact.exe") == nullptr)
    {
        g_env->View.State = IslandState::Error; // 1
        return false;
    }

    // 3. Hook library.
    if (!InitHookLib())
    {
        g_env->View.State = IslandState::Error;
        return false;
    }

    // 4. Debug console.
    if (g_env->DebugMode != 0)
    {
        if (AllocConsole())
        {
            FILE* file = nullptr;
            freopen_s(&file, "CONOUT$", "w", stdout);
            freopen_s(&file, "CONOUT$", "w", stderr);
            freopen_s(&file, "CONIN$", "r", stdin);
        }
        PrintConfigDebug();
    }

    // 5. Resolve offsets, construct and initialize features, install core hooks.
    RegisterFeaturesAndHooks();

    if (g_env->DebugMode != 0)
        PrintOffsetsDebug();

    // 6. Enable all registered hooks; on failure tear the hook library down (original 0x180003D28).
    EnableAllHooks();
    return true;
}

static DWORD WINAPI InitHookThread(LPVOID parameter)
{
    (void)parameter;
    bool ok = InitHook();
    if (!ok)
    {
        DisableAllHooks();
        ShutdownHookLib();
        if (g_env != nullptr)
            g_env->View.State = IslandState::Error;
        return static_cast<DWORD>(-1);
    }
    return 0;
}

// ---------------------------------------------------------------------------
// User DLL entry (original 0x1800025C0)
// ---------------------------------------------------------------------------
extern "C" BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, InitHookThread, module, 0, nullptr);
        if (thread != nullptr)
            CloseHandle(thread);
        return TRUE;
    }
    if (reason == DLL_PROCESS_DETACH)
    {
        DisableAllHooks();   // 0x180019860
        ShutdownHookLib();   // 0x180019910
        if (g_env != nullptr)
        {
            g_env->View.State = IslandState::Stopped; // 3
            UnmapViewOfFile(g_env);
            g_env = nullptr;
        }
        return TRUE;
    }
    return TRUE;
}
