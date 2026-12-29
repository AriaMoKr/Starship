// @mobile: what the player can do at the moment, so that the buttons on the screen can say it (TouchPad.h)
#ifdef HANDHELD
#include "global.h"
#include "fox_map.h"
#include "fox_option.h"
#include "../../overlays/ovl_menu/fox_title.h"
#include "port/net/CoopNet.h"
#include "TouchPad.h"

extern s32 sCutsceneState;       // (fox_title.c)
extern OptionId sMenuEntryState; // (fox_option.c)
extern s32 sMapState;            // (fox_map.c)
extern s32 sLevelPlayed;         // (as well. The other way round than its name: true for a planet that hasn't been played yet)
extern s32 D_menu_801CEFD0;      // (as well. The course has been chosen already)
extern u8 sSaveSlotFromLevel[];  // (fox_play.c)

static s32 SceneInLevel(bool first) {
    if (gPlayState == PLAY_PAUSE) {
        return first ? TOUCH_PAUSE : TOUCH_NOTHING;
    }
    if ((gPlayState != PLAY_UPDATE) || (gPlayer == NULL)) {
        return TOUCH_NOTHING;
    }
    if (gPlayer[(!first && (CoopNet_OwnPlayer() < gCamCount)) ? CoopNet_OwnPlayer() : 0].state == PLAYERSTATE_INIT) {
        return TOUCH_NOTHING;
    }
    // (All other scenes in a level are short, and the flight goes on after them: the thumbs can stay where they are)
    switch (gPlayer[0].state) {
        case PLAYERSTATE_LEVEL_COMPLETE:
            return TOUCH_NOTHING;

        case PLAYERSTATE_LEVEL_INTRO:
            // (as in Play_Main)
            return (first && (CVarGetInteger("gSkipLevelIntro", 1) ||
                              gSaveFile.save.data.planet[sSaveSlotFromLevel[gCurrentLevel]].normalClear))
                       ? TOUCH_SKIP
                       : TOUCH_NOTHING;

        default:
            break;
    }
    if (first && gPauseEnabled) {
        return TOUCH_FLIGHT;
    }
    // Star Wolf arrives (state 3 in fox_bo.c, fox_fo.c and fox_ve2.c)
    if (first && (gLevelMode == LEVELMODE_ALL_RANGE) && (gPlayer[0].state == PLAYERSTATE_STANDBY) && (gActors[0].state == 3) &&
        ((gCurrentLevel == LEVEL_BOLSE) || (gCurrentLevel == LEVEL_FORTUNA) || (gCurrentLevel == LEVEL_VENOM_2))) {
        return TOUCH_ARRIVAL;
    }
    return TOUCH_FLIGHT_ON;
}

static s32 SceneOnMap(void) {
    switch (sMapState) {
        case MAP_PROLOGUE:
        case MAP_LYLAT_CARD:
            return TOUCH_SKIP;

        case MAP_IDLE:
            if (CVarGetInteger("gLevelSelector", 0)) {
                return TOUCH_MAP_SELECTOR;
            }
            return ((gLastGameState == GSTATE_PLAY) && !D_menu_801CEFD0) ? TOUCH_MAP_COURSE : TOUCH_MAP;

        case MAP_PATH_CHANGE:
            return TOUCH_COURSES;

        case MAP_LEVEL_START:
            // (the first time everybody has to listen)
            return (!sLevelPlayed && (sLevelStartState <= 1)) ? TOUCH_BRIEFING : TOUCH_NOTHING;

        case MAP_GAME_OVER:
            return TOUCH_GO_ON;

        default:
            return TOUCH_NOTHING;
    }
}

s32 TouchPad_Scene(void) {
    // Only Player 1 can pause, and choose something in the menus. In a game over the network the others' devices show them, too
    const bool first = !CoopNet_IsOn() || (CoopNet_OwnPlayer() == 0);

    if (gGameState == GSTATE_PLAY) {
        return SceneInLevel(first);
    }
    if (!first || (gControllerLock > 100)) {
        return TOUCH_NOTHING;
    }
    switch (gGameState) {
        case GSTATE_TITLE:
            if (sLevelStartState != 0) {
                return TOUCH_NOTHING; // (it's on its way out)
            }
            return (sCutsceneState == TITLE_SCREEN) ? TOUCH_START : TOUCH_SKIP;

        case GSTATE_MENU:
            switch ((s32) sMenuEntryState) {
                case OPTION_SOUND:
                    return TOUCH_SOUND;
                case OPTION_EXPERT_SOUND:
                    return TOUCH_MUSIC;
                case OPTION_SCORE:
                case OPTION_INVOICE:
                    return TOUCH_GO_ON;
                default:
                    return TOUCH_MENU;
            }

        case GSTATE_MAP:
            return SceneOnMap();

        case GSTATE_ENDING:
            return (gSaveFile.save.data.padEE[0] == 1) ? TOUCH_SKIP : TOUCH_NOTHING;

        default:
            return TOUCH_NOTHING;
    }
}
#endif
