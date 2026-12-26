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

// @ar: AR: how the game would like to be in the player's own room now: 1 as a miniature, 0 behind the window. (It's asked
// once in each step)
s32 VR_ARMode(void) {
    static s32 sMode = 0;

    // One level is made for it so far, while it's flown on rails: Corneria
    if ((gGameState != GSTATE_PLAY) || (gPlayer == NULL) || gVersusMode || (gCurrentLevel != LEVEL_CORNERIA)) {
        sMode = 0;
    } else if ((gPlayState == PLAY_UPDATE) || (gPlayState == PLAY_PAUSE)) { // (before that gPlayer can hold garbage)
        switch (gPlayer[0].state) {
            case PLAYERSTATE_ACTIVE:
            case PLAYERSTATE_DOWN:
                // (Inside the cockpit there would be nothing to see of it)
                sMode = (gLevelMode == LEVELMODE_ON_RAILS) && !gPlayer[0].alternateView;
                break;
            case PLAYERSTATE_INIT:
            case PLAYERSTATE_NEXT: // as it was: the ship was shot down, or the level is over
                break;
            default:
                sMode = 0;
                break;
        }
    }
    return sMode;
}

s32 VR_Paused(void) {
    return (gGameState == GSTATE_PLAY) && (gPlayState == PLAY_PAUSE);
}

// @ar: AR, behind the window: what's drawn next is about things this far away from the camera. They sit right at the window
void VR_FocusAt(f32 distance) {
    if (VR_Showing() == VR_SHOWS_WINDOW) {
        gSPVRWindowDepth(gMasterDisp++, CLAMP(distance, 20.0f, 4000.0f));
    }
}

// @quest: whether a press of START pauses now (in a level's opening flight it would skip that)
s32 VR_CanPause(void) {
    return (gGameState == GSTATE_PLAY) && (gPlayState == PLAY_UPDATE) && gPauseEnabled && (gPlayer != NULL) &&
           (gPlayer[0].state == PLAYERSTATE_ACTIVE);
}

// VR: whoever flies alone pauses while the headset's menu is open: nobody has the controls then. It goes on when the menu
// closes, unless the player had paused before. (With others in the game it doesn't stop.) Play_Main asks in every step
bool VR_MenuPauses(void) {
    static bool sPaused = false; // since the menu was opened (only once: START on a gamepad can still go on)

    if (!VR_MenuOpen()) {
        const bool goOn = sPaused && (gPlayState == PLAY_PAUSE);

        sPaused = false;
        return goOn;
    }
    if (!sPaused && VR_CanPause() && !gCoopMode && !gVersusMode) {
        sPaused = true;
        return true;
    }
    return false;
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
