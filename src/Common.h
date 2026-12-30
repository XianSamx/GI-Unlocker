// Common declarations for the reconstructed UnlockerIsland project.
// Addresses in comments refer to the original Snap.Hutao.Remastered.UnlockerIsland_7.3.0.dll.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <CommCtrl.h>
#include <TlHelp32.h>
#include <Psapi.h>
#pragma comment(lib, "comctl32.lib")
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <string>
#include <string_view>
#include <vector>
#include <list>
#include <functional>
#include <memory>
#include <iterator>
#include <iostream>
#include "IslandEnvironment.h"

// ---------------------------------------------------------------------------
// Global shared state (original: .data / .bss globals around 0x18004AD78..)
// ---------------------------------------------------------------------------
extern IslandEnvironment* g_env;   // 0x18004AD80 g_pSharedMem

extern bool g_resistState;         // 0x18004AD78 "resist" flag (set by SetWaterMaskUID hook)
extern bool g_fovFirstCall;        // 0x18004AD79
extern bool g_combineHotkeyPressed;// 0x18004AD7A
extern bool g_redirectInProgress;  // 0x18004AD7B
extern uint32_t g_redirectCounter; // 0x18004AD7C

inline bool IsDebugMode() { return g_env != nullptr && g_env->DebugMode != 0; }

// ---------------------------------------------------------------------------
// Logging helpers
// ---------------------------------------------------------------------------
void LogLine(std::string_view text);              // 0x180003D80 (std::cout << text << endl)
void LogFormat(const char* fmt, ...);             // 0x180013C70 (printf-style to stdout)
void LogWideName(const wchar_t* text);            // 0x180013A80 (wide string -> stdout)

// ---------------------------------------------------------------------------
// Resolver helpers (Resolver.cpp)
// ---------------------------------------------------------------------------
uintptr_t GetGameModuleBase();                                       // GetModuleHandleW("YuanShen.exe"|"GenshinImpact.exe")
uintptr_t GetAddressFromRva(uint32_t rva);                           // 0x180013F40
uint32_t  GetRvaFromAddress(uintptr_t address);                      // 0x180013FA0
uintptr_t ResolveRel32Target(uintptr_t ptr, int relOffset, int nextOffset); // 0x180014720
uintptr_t ScanPattern(const char* pattern);                          // 0x1800142A0
uintptr_t ResolveClientPattern(const char* cnPattern, const char* osPattern); // 0x180014590
uintptr_t FindFastSkipTalkCallsite(uintptr_t function);              // 0x180010B80
uint32_t  FindResinListFieldOffset(uintptr_t function);              // 0x180010AD0
uintptr_t FindPlayerDiveMosaicCallsite();                            // 0x1800109C0
bool ExtractUIEntryConfigOffsets(uint32_t setupPaimonRva, uint32_t& blockRva,
                                 uint32_t& fieldOffset, uint32_t& entryOffset); // 0x180012340
void ResolveOffsetsBySignature(HookFunctionOffsets& offsets);        // 0x180010C50
void ResolveOffsetsFallback(HookFunctionOffsets& offsets);           // 0x180011E20

// ---------------------------------------------------------------------------
// Hook library (HookLib.cpp)
// ---------------------------------------------------------------------------
struct PatchRecord
{
    void* address = nullptr;      // +0x00
    size_t length = 0;            // +0x08
    const void* patchBytes = nullptr; // +0x10
    void* originalBytes = nullptr;    // +0x18
    bool applied = false;         // +0x20
};

PatchRecord* CreateInlinePatch(void* address, size_t length, const void* patchBytes);
void SetPatchApplied(PatchRecord* patch, bool apply);
void DestroyInlinePatch(PatchRecord* patch);

void* AllocateNearMemory(void* nearAddress, size_t size); // ±2GB VirtualAlloc scan

bool InitHookLib();                         // 0x180019880
void ShutdownHookLib();                     // 0x180019910
void* CreateHook(void* target, void* detour); // 0x180019610 -> returns trampoline (original function)
void EnableAllHooks();                      // 0x180019870 -> 0x1800191B0(NULL, TRUE)
void DisableAllHooks();                     // 0x180019860 -> 0x1800191B0(NULL, FALSE)

// ---------------------------------------------------------------------------
// Delayed task queue processed from the GameUpdate hook (0x1800157A0)
// ---------------------------------------------------------------------------
void EnqueueDelayedTask(uint64_t dueTick, std::function<void()> fn);
void ProcessDelayedTasks();

// ---------------------------------------------------------------------------
// Feature interface & classes (Features.cpp)
// ---------------------------------------------------------------------------
class IFunction
{
public:
    virtual ~IFunction() = default;
    virtual void Init() = 0;          // vtable slot 1
    virtual void Apply() {}           // vtable slot 2 (called from SetFov hook)
    virtual void* GetDetour() { return nullptr; } // vtable slot 3
    virtual bool IsEnabled() = 0;     // vtable slot 4
    virtual void OnSomething() {}     // vtable slot 5 (unused no-op in the original)
    virtual int GetId() { return 0; } // vtable slot 6
};

// Shared cached game-function pointers (original keeps one global per (feature, function)).
typedef void* (*FindStringFn_t)(const char* path);
struct GameFunctions
{
    FindStringFn_t FindString = nullptr;
    void* FindObject = nullptr;
    void* ObjectActive = nullptr;
    void* GetComponent = nullptr;
    void* GetName = nullptr;
    void* SetText = nullptr;
    void* IsObjectActive = nullptr;
    void* AvatarPaimonAppear = nullptr;
    void* AvatarPaimonDisappear = nullptr;
    void* TouchInput = nullptr;
    void* KeyboardMouseInput = nullptr;
    void* JoypadInput = nullptr;
    void* SetFog = nullptr;
    void* SetFps = nullptr;
    void* GetFps = nullptr;
    void* CheckEnter = nullptr;
    void* OpenTeamAdvanced = nullptr;
    void* CombineEntryPartner = nullptr;
    void* CatherineEntry = nullptr;
    void* CatherineOpenDialog = nullptr;
    void* CatherineDialogCtor = nullptr;
    void* ExplorationEntry = nullptr;
    void* FastSkipTalkCheckTarget = nullptr;   // call target resolved from FastSkipTalk call-site
    void* FastSkipTalkCompareByte = nullptr;   // byte address compared with 1 by the check function
    void* InLevelClockExtra = nullptr;         // function resolved by kPat_InLevelClockExtra
    void* DisplayPaimonInstance = nullptr;     // pointer to the DisplayPaimon feature object
};

extern GameFunctions g_game;
extern std::vector<IFunction*> g_functions; // global vector of all features

// Feature classes
class FovOverride : public IFunction { public: void Init() override; bool IsEnabled() override; int GetId() override { return 0; } };
class DisablePlayerPerspective : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 1; } private: static void __fastcall Detour(void* self, void* arg); };
class DisablePlayerDiveMosaic : public IFunction { public: void Init() override; void Apply() override; void* GetDetour() override; bool IsEnabled() override { return true; } int GetId() override { return 2; } private: static void __fastcall Detour(void* self, void* arg); PatchRecord* m_patch = nullptr; };
class DisableFog : public IFunction { public: void Init() override; void Apply() override; bool IsEnabled() override; int GetId() override { return 3; } };
class EnableSetFps : public IFunction { public: void Init() override; void Apply() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 4; } private: static int __fastcall GetFpsDetour(); };
class RemoveTeamProgress : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 5; } private: static void __fastcall Detour(void* self); };
class HideQuestBanner : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 6; } private: static void __fastcall Detour(void* self); };
class DisableCameraMove : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 7; } private: static int __fastcall Detour(void* self, void* arg); };
class DisableDamageText : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 8; } private: static void __fastcall Detour(void* a1, void* a2, void* a3, void* a4); };
class TouchMode : public IFunction { public: void Init() override; void Apply() override; bool IsEnabled() override; int GetId() override { return 9; } private: PatchRecord* m_patch = nullptr; int m_lastEnabled = 0; uint8_t m_patchBytes[16] = {}; };
class ResinItem : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 10; } private: static void __fastcall Detour(void* self); };
class DisplayPaimon : public IFunction { public: void Init() override; void Apply() override; bool IsEnabled() override; int GetId() override { return 11; }
private:
    static void __fastcall DisappearDetour(void* self, void* callback, uint8_t directly);
    void* m_paimon = nullptr;          // +0x08
    void* m_dive = nullptr;            // +0x10
    void* m_beyd = nullptr;            // +0x18
    bool m_hasCache = false;           // +0x20
    bool m_showPending = false;        // +0x21
    bool m_visibleLogged = false;      // +0x22
    bool m_cacheMissLogged = false;    // +0x23
    uint64_t m_lastCheckTick = 0;      // +0x28
    uint64_t m_lastResolveTick = 0;    // +0x30
    uint64_t m_nextTriggerTick = 0;    // +0x38
    uint64_t m_lastTriggerTick = 0;    // +0x40
    void ResolveCache(uint64_t now);
    bool HasActivePaimon();
    void Tick(uint64_t now);
};
class HidePlayerInfo : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 12; } private: static void __fastcall Detour(void* self); };
class HideGrass : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 13; } private: static void __fastcall Detour(void* object, int active); };
class GamepadHotSwitchFunc : public IFunction { public: void Init() override; void Apply() override; bool IsEnabled() override; int GetId() override { return 14; } private: PatchRecord* m_patch = nullptr; int m_lastEnabled = 0; uint8_t m_patchBytes[16] = {}; };
class InLevelClockPageSpeedUp : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 15; } private: static void __fastcall Detour(void* self); };
class CombineHotkey : public IFunction { public: void Init() override; void Apply() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 16; } private: static void __fastcall Detour(void* self); };
class WeakMapCheck : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 17; } private: static bool __fastcall Detour(void* a1, void* a2); };
class FastSkipTalk : public IFunction { public: void Init() override; void Apply() override; bool IsEnabled() override { return true; } int GetId() override { return 18; } private: PatchRecord* m_patch = nullptr; bool m_lastEnabled = false; uint8_t m_patchBytes[16] = {}; static bool __fastcall CheckHook(void* object); };
class CatherineRedirect : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 19; } private: static void __fastcall EntryDetour(void* a1, void* a2, void* a3); static void __fastcall EntryCombinedDetour(void* a1, void* a2, void* a3); static void __fastcall OpenDialogDetour(void* a1, void* a2); };
class LegacyPaimonMenu : public IFunction { public: void Init() override; void* GetDetour() override; bool IsEnabled() override; int GetId() override { return 20; } private: static void __fastcall Detour(void* self); static void PatchEntryConfigs(); };

// ---------------------------------------------------------------------------
// Core hooks & window/input helpers (CoreHooks.cpp)
// ---------------------------------------------------------------------------
void InstallCoreHooks();      // called from RegisterFeaturesAndHooks (0x180012900)
void RegisterFeaturesAndHooks(); // 0x180012900

// Window / input (GamepadHotSwitch)
bool EnumUnityWindow(HWND* out);            // callback 0x1800138A0
void OnGameUpdate();                        // per-frame work inside GameUpdate hook (0x1800124E0)
void StartXInputHotSwitch();
void StopXInputHotSwitch();
void SetInputStateEnabled(bool enabled);
void SwitchInputDeviceToJoypad();          // 0x1800137E0
void SwitchInputDeviceToKeyboardMouse();   // 0x180013840

inline uintptr_t ModBase() { return GetGameModuleBase(); }
