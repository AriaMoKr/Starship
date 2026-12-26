// VR: what the game is doing, for the headset's 3D settings (flying, inside the cockpit, cutscenes)
#include "global.h"

// VR: the title intro's scene (fox_title.c): Great Fox traveling, the team running, take-off and so on
extern s32 sCutsceneState;

// VR: cutscenes (the title intro, level intros and endings, warps, the ending) get the original 3D
s32 VR_InCutscene(void) {
    if (gGameState == GSTATE_ENDING) {
        return 1;
    }
    if (gGameState == GSTATE_TITLE) {
        // 1-5: the intro's scenes (TITLE_GREAT_FOX_TRAVELING to TITLE_TAKE_OFF_SPACE); not the title screen or rankings
        return (sCutsceneState >= 1) && (sCutsceneState <= 5);
    }
    if ((gGameState != GSTATE_PLAY) || (gPlayer == NULL)) {
        // (Entering a level, the players don't exist yet)
        return 0;
    }
    switch (gPlayer[0].state) {
        case PLAYERSTATE_LEVEL_INTRO:
        case PLAYERSTATE_NEXT:
        case PLAYERSTATE_LEVEL_COMPLETE:
        case PLAYERSTATE_ENTER_WARP_ZONE:
        case PLAYERSTATE_START_360:
            return 1;
        default:
            return 0;
    }
}

// @quest: whether a press of START pauses now (in a level's opening flight it would skip that)
s32 VR_CanPause(void) {
    return (gGameState == GSTATE_PLAY) && (gPlayState == PLAY_UPDATE) && gPauseEnabled && (gPlayer != NULL) &&
           (gPlayer[0].state == PLAYERSTATE_ACTIVE);
}

// VR: which 3D settings apply: 0 flying, 1 inside the cockpit, 2 a cutscene, 3 the title intro's Great Fox shot
s32 VR_3DMode(void) {
    if ((gGameState == GSTATE_TITLE) && (sCutsceneState == 1)) {
        // @vrcoop: TITLE_GREAT_FOX_TRAVELING gets more depth than the other cutscenes
        return 3;
    }
    if (VR_InCutscene()) {
        return 2;
    }
    if ((gGameState == GSTATE_PLAY) && (gPlayer != NULL) && gPlayer[0].alternateView &&
        (gLevelMode == LEVELMODE_ON_RAILS) && (gPlayer[0].state == PLAYERSTATE_ACTIVE)) {
        return 1;
    }
    return 0;
}
