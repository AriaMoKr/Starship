// @lan: the settings that the game's own code reads (CVarGetInteger and CVarGetFloat in src/engine, src/overlays, src/sys,
// src/audio, src/mods and src/port/mods). Whoever adds one there has to put it into one of these two lists;
// "tests/coop_repeat_test.py --net" checks it.
#pragma once

namespace Net {

struct Setting {
    const char* name;
    double usual; // what the game's code takes if it was never set
    bool whole;   // a whole number
};

// These change the game. While several copies play together, all of them use the host's
constexpr Setting kShared[] = {
    { "gInvincible", 0, true },
    { "gUnbreakableWings", 0, true },
    { "gRapidFire", 0, true },
    { "gLtoCharge", 0, true },
    { "gHyperLaser", 0, true },
    { "gLaserRangeMult", 100, true },
    { "gInfiniteLives", 0, true },
    { "gInfiniteBombs", 0, true },
    { "gInfiniteBoost", 0, true },
    { "gForceExpertMode", 0, true },
    { "gLevelSelector", 0, true },
    { "gSfxJukebox", 0, true },
    { "gSkipBriefing", 0, true },
    { "gSkipLevelIntro", 1, true },
    { "gScoreEditor", 0, true },
    { "gScoreEditValue", 1, true },
    { "gSpawnerMod", 0, true },
    { "gHit64FalcoDead", 0, true },
    { "gHit64SlippyDead", 0, true },
    { "gHit64PeppyDead", 0, true },
    { "gHit64SelfDestruct", 0, true },
    { "gRestoreBetaBombExplosion", 0, true },
    { "gRestoreBetaBoostGauge", 0, true },
    { "gRestoreBetaCoin", 0, true },
    { "gSzMissileBug", 0, true },
    { "gSzActorFix", 0, true },
    { "gMaCameraFix", 0, true },
    { "gTeamFaces", 1, true },
    { "gDisableLOD", 1, true },
    { "gDisableGorgonFlash", 0, true }, // (on if anybody has it on, see CoopNet.cpp)
    { "gEnemyRedRadio", 0, true },
    { "gVoiceLanguage", 0, true },
    { "gSceneryDrawDistance", 100, true },
    { "gDebugPause", 0, true },
    { "gLToDebugPause", 0, true },
    { "gLToFrameAdvance", 0, true },
    { "gDebugSpeedControl", 0, true },
    { "gDebugJumpToMap", 0, true },
    { "gDebugWarpZone", 0, true },
    { "gDebugNoCollision", 0, true },
    { "gDebugLevelComplete", 0, true },
    { "gDebugJumpToAllRange", 0, true },
    { "gDebugEnding", 0, true },
    { "gCoopSplitscreen", 0, true }, // (always on, see CoopNet.cpp)
    { "gCoopPlayers", 2, true },     // (as many as there are)
    { "gCoopGodMode", 0, true },
    { "gCoopEnemyHealth", 0, true },
    { "gCoopIndependentFlight", 0, true },
    { "gCoopFlightMaxAhead", 700, false },
    { "gCoopFlightMaxBehind", 1100, false },
    { "gCoopFlightRecoverRate", 0.04, false },
    { "gCoopFlightRecoverMax", 12, false },
    { "gCoopFlightLoopLag", 0.2, false },
    { "gCoopFlightBoostGain", 1, false },
};

// These only change the picture or the sound, or how a player's own stick works: everybody keeps theirs
constexpr const char* kOwn[] = {
    "gInvertYAxis", // (of every player: the game asks for the player whose turn it is)
    "gCoopLayout",
    "gCoopLayoutMulti",
    "gCoopAll169",
    "gCockpitOpacity",
    "gVR.CockpitOpacity",
    "gStereo3D",
    "gPostFx",
    "gPfxAO",
    "gPfxBloom",
    "gPfxBloomMask",
    "gPfxLights",
    "gPfxLightFade",
    "gPfxLBossFade",
    "gSceneryFadeIn",
    "gFighterOutlines",
    "gHUDPointFiltering",
    "gRadioCommBox.expand",
    "gDisableStarsInterpolation",
    "gGameMasterVolume",
    "gVolumeRearMusic",
    "gSubwooferThreshold",
    "gPositionFrontLeft",
    "gPositionFrontRight",
    "gPositionRearLeft",
    "gPositionRearRight",
    "gMainMusicVolume", // (these three the game only writes)
    "gVoiceVolume",
    "gSFXMusicVolume",
};

} // namespace Net
