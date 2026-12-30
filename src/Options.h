#pragma once

struct Options
{
    // Defaults follow the requirement table's "current value" column (游戏设置功能需求表.csv).
    bool fpsEnabled = true;
    int fps = 240;
    bool fovEnabled = true;
    float fov = 65.0f;
    bool debug = false;
    bool removeTeamProgress = true;
    bool disableEventCameraMove = true;
    bool fixLowFovScene = true;
    bool redirectCombine = true;
    bool fastSkipTalk = false;
    bool disableFog = false;
    bool hideGrass = false;
    bool hidePlayerInfo = false;
    bool disableDamageText = false;
    bool displayPaimon = false;
    bool gamepadHotSwitch = false;
    bool inLevelClockPageSpeedUp = false;
    bool legacyPaimonMenu = false;
    int combineHotkey = 0; // virtual-key code, 0 = None
    bool hideQuestBanner = false;
    bool disablePlayerDiveMosaic = true;
    bool redirectCatherine = true;
    bool weakMapCheck = false;
    bool usingTouchScreen = false;
    bool resinOriginalAllowed = true;
    bool resinPrimogemAllowed = true;
    bool resinFragileAllowed = true;
    bool resinTransientAllowed = true;
    bool resinCondensedAllowed = true;
};
