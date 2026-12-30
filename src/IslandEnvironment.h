// Reconstructed from Snap.Hutao.Remastered.UnlockerIsland_7.3.0.dll
// Shared-memory contract between Snap Hutao Remastered (host) and UnlockerIsland (DLL).
// Field names/order follow the host's `IslandEnvironment` struct (Snap.Hutao.Remastered.Service.Game.Island)
// and the DLL's field offsets verified by disassembly (see README.md).
#pragma once
#include <cstdint>
#include <cstddef>

enum class IslandState : uint32_t
{
    None = 0,
    Error = 1,
    Started = 2,
    Stopped = 3,
};

// IslandEnvironmentView is the first 16 bytes of the shared memory region.
struct IslandEnvironmentView
{
    uint32_t Size;      // +0x00  DLL writes 0x140 on startup
    IslandState State;  // +0x04  DLL writes Started/Error/Stopped
    uint32_t LastError; // +0x08  (not written by this DLL build)
    uint32_t Uid;       // +0x0C  written by the SetUid hook
};
static_assert(sizeof(IslandEnvironmentView) == 0x10);

// The 45 game-function/field RVAs starting at shared-memory offset 0x8C.
struct HookFunctionOffsets
{
    uint32_t SetUid;                             // +0x00 (env +0x8C)
    uint32_t SetFov;                             // +0x04
    uint32_t SetFog;                             // +0x08
    uint32_t GetFps;                             // +0x0C
    uint32_t SetFps;                             // +0x10
    uint32_t OpenTeam;                           // +0x14
    uint32_t OpenTeamAdvanced;                   // +0x18
    uint32_t CheckEnter;                         // +0x1C
    uint32_t QuestBanner;                        // +0x20
    uint32_t FindObject;                         // +0x24
    uint32_t ObjectActive;                       // +0x28
    uint32_t CameraMove;                         // +0x2C
    uint32_t DamageText;                         // +0x30
    uint32_t TouchInput;                         // +0x34
    uint32_t KeyboardMouseInput;                 // +0x38
    uint32_t JoypadInput;                        // +0x3C
    uint32_t CombineEntry;                       // +0x40
    uint32_t CombineEntryPartner;                // +0x44
    uint32_t SetupResinList;                     // +0x48
    uint32_t ResinList;                          // +0x4C (field offset, derived from SetupResinList)
    uint32_t FindString;                         // +0x50
    uint32_t PlayerPerspective;                  // +0x54
    uint32_t IsObjectActive;                     // +0x58
    uint32_t GameUpdate;                         // +0x5C
    uint32_t CatherineEntry;                     // +0x60
    uint32_t SetupPlayerProfilePage;             // +0x64
    uint32_t SetWaterMaskUID;                    // +0x68
    uint32_t FastSkipTalk;                       // +0x6C (call-site RVA inside the game function)
    uint32_t SetText;                            // +0x70
    uint32_t AvatarPaimonAppear;                 // +0x74
    uint32_t GetComponent;                       // +0x78
    uint32_t PlayerDiveMosaic;                   // +0x7C (call-site RVA)
    uint32_t GetName;                            // +0x80
    uint32_t CheckCanOpenMap;                    // +0x84
    uint32_t InLevelClockPageOkButtonClicked;    // +0x88
    uint32_t InLevelClockPageCloseButtonClicked; // +0x8C
    uint32_t ClosePage;                          // +0x90
    uint32_t CatherineOpenDialog;                // +0x94
    uint32_t CatherineDialogCtor;                // +0x98
    uint32_t ExplorationEntry;                   // +0x9C
    uint32_t AvatarPaimonDisappear;              // +0xA0
    uint32_t SetupPaimonConfig;                  // +0xA4
    uint32_t UIEntryConfigStaticBlock;           // +0xA8 (RVA of a game global pointer)
    uint32_t UIEntryConfigStaticField;           // +0xAC (disp32 field offset)
    uint32_t UIEntryConfigEntryConfigs;          // +0xB0 (disp8 offset)
};
static_assert(sizeof(HookFunctionOffsets) == 45 * 4);

struct IslandEnvironment
{
    IslandEnvironmentView View;              // +0x00
    int32_t IsOversea;                       // +0x10
    int32_t ProvideOffsets;                  // +0x14  0 => DLL resolves offsets by signature scan
    int32_t EnableSetFieldOfView;            // +0x18
    float FieldOfView;                       // +0x1C
    int32_t DisablePlayerPerspective;        // +0x20
    int32_t DisableFog;                      // +0x24
    int32_t EnableSetTargetFrameRate;        // +0x28
    int32_t TargetFrameRate;                 // +0x2C
    int32_t RemoveOpenTeamProgress;          // +0x30
    int32_t HideQuestBanner;                 // +0x34
    int32_t DisableEventCameraMove;          // +0x38
    int32_t DisableShowDamageText;           // +0x3C
    int32_t UsingTouchScreen;                // +0x40  ("TouchMode")
    int32_t RedirectCombineEntry;            // +0x44
    int32_t ResinListItemId000106Allowed;    // +0x48
    int32_t ResinListItemId000201Allowed;    // +0x4C
    int32_t ResinListItemId107009Allowed;    // +0x50
    int32_t ResinListItemId107012Allowed;    // +0x54
    int32_t ResinListItemId220007Allowed;    // +0x58
    int32_t DisplayPaimon;                   // +0x5C
    int32_t DebugMode;                       // +0x60
    int32_t HidePlayerInfo;                  // +0x64
    int32_t HideGrass;                       // +0x68
    int32_t GamepadHotSwitchEnabled;         // +0x6C
    int32_t EnableInLevelClockPageSpeedUp;   // +0x70
    int32_t CombineHotkey;                   // +0x74  virtual-key code
    int32_t WeakMapCheck;                    // +0x78
    int32_t DisablePlayerDiveMosaic;         // +0x7C
    int32_t FastSkipTalk;                    // +0x80
    int32_t RedirectCatherine;               // +0x84
    int32_t LegacyPaimonMenu;                // +0x88
    HookFunctionOffsets Offsets;             // +0x8C
};
static_assert(sizeof(IslandEnvironment) == 0x140);
static_assert(offsetof(IslandEnvironment, IsOversea) == 0x10);
static_assert(offsetof(IslandEnvironment, Offsets) == 0x8C);

inline constexpr wchar_t kIslandEnvironmentName[] = L"4F3E8543-40F7-4808-82DC-21E48A6037A7";
