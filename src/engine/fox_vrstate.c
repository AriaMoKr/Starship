// VR: what the game is doing, for the headset's 3D settings (flying, inside the cockpit, cutscenes)
#include "global.h"

// VR: cutscenes (level intros and endings, warps, the ending) get the original 3D
s32 VR_InCutscene(void) {
    if (gGameState == GSTATE_ENDING) {
        return 1;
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

// VR: which 3D settings apply: 0 flying, 1 inside the cockpit, 2 a cutscene
s32 VR_3DMode(void) {
    if (VR_InCutscene()) {
        return 2;
    }
    if ((gGameState == GSTATE_PLAY) && (gPlayer != NULL) && gPlayer[0].alternateView &&
        (gLevelMode == LEVELMODE_ON_RAILS) && (gPlayer[0].state == PLAYERSTATE_ACTIVE)) {
        return 1;
    }
    return 0;
}
