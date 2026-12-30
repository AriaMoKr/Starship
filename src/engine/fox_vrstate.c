// VR: what the game is doing, for the headset's 3D settings (flying, inside the cockpit, cutscenes)
#include "global.h"
#include "port/handheld/Handheld.h"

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

// @table: Whose ship the miniature is about. In a game together that's this copy's own player's, and while they wait for their next one,
// Player 1's: that's what they see then
static Player* VR_OwnShip(void) {
    const s32 own = CoopNet_OwnPlayer();

    return &gPlayer[((own > 0) && (own < gCamCount) && !gCoopHidden[own]) ? own : 0];
}

// @ar: AR: how the game would like to be in the player's own room now: 0 behind the window, 1 as a miniature, 2 as one
// that shows more of the level, because the ship flies in every direction, 3 as one in space: it has no ground, and
// things come from above and below, too. (It's asked once in each step)
s32 VR_ARMode(void) {
    static s32 sMode = 0;

    // Two levels are made for it so far: Corneria, on rails and in the open, where its boss Granga is, and Meteo. (Not
    // its warp zone: that's all about the strange sky there, which only the window shows)
    if ((gGameState != GSTATE_PLAY) || (gPlayer == NULL) || gVersusMode ||
        ((gCurrentLevel != LEVEL_CORNERIA) && ((gCurrentLevel != LEVEL_METEO) || (gLevelPhase != 0)))) {
        sMode = 0;
    } else if ((gPlayState == PLAY_UPDATE) || (gPlayState == PLAY_PAUSE)) { // (before that gPlayer can hold garbage)
        switch (gPlayer[0].state) {
            case PLAYERSTATE_ACTIVE:
            case PLAYERSTATE_DOWN:
            case PLAYERSTATE_START_360: // the ship leaves the rails: "switch to all-range mode"
            case PLAYERSTATE_U_TURN:
                // (Inside the cockpit there would be nothing to see of it. In the open there is no cockpit, but the button
                // for it still changes over to the window. @table: and it would follow one ship there, and turn with that.
                // Several players around one table can't share that)
                sMode = VR_OwnShip()->alternateView           ? 0
                        : (CoopNet_IsOn() && ((gLevelMode == LEVELMODE_ALL_RANGE) ||
                                              (gPlayer[0].state == PLAYERSTATE_START_360)))
                            ? 0
                        : (gLevelMode == LEVELMODE_ALL_RANGE) ? 2
                        : (gLevelType == LEVELTYPE_SPACE)     ? 3
                                                              : 1;
                break;
            case PLAYERSTATE_LEVEL_COMPLETE:
                // The boss's end still belongs to the fight: Granga's, and that of Meteo's boss, whose explosion lasts
                // until csTimer is over. The window opens when the scene turns to the ships flying off
                if ((sMode == 1) || (gPlayer[0].csState > ((gCurrentLevel == LEVEL_METEO) ? 2 : 1)) ||
                    ((gPlayer[0].csState == 2) && (gPlayer[0].csTimer == 0))) {
                    sMode = 0;
                }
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

// @table: A level with a miniature is about to begin: the last moment to choose its place, before the flight does
bool VR_MiniatureComes(void) {
    return (gGameState == GSTATE_PLAY) && (gPlayer != NULL) && !gVersusMode && (gPlayState == PLAY_UPDATE) &&
           (gPlayer[0].state == PLAYERSTATE_LEVEL_INTRO) &&
           ((gCurrentLevel == LEVEL_CORNERIA) || ((gCurrentLevel == LEVEL_METEO) && (gLevelPhase == 0)));
}

// @ar: Where the miniature stands in the level: which place on the ground is its origin, and how far it's turned (radians).
// In space, where the ship flies up to 612 above the middle of its way and 544 below, the origin is a bit below that.
// On rails that's the middle of the way. In the open it follows the ship, a little behind, and turns with it, so that the
// ship always flies away from the player; when the boss is beaten, it stops at him. True: it's in the open
static bool VR_MiniaturePlaceNow(Vec3f* origin, f32* turn) {
    static Vec3f sBehind;   // how far it's behind the ship
    static f32 sTurn;       // degrees
    static s32 sStep = -10; // when it was asked last
    Player* player = &gPlayer[0];
    const f32 shipZ = player->trueZpos + player->zPath;

    if ((gLevelMode != LEVELMODE_ALL_RANGE) && (player->state != PLAYERSTATE_START_360)) {
        // (kept up to date: from here it starts to follow the ship)
        sBehind.x = player->pos.x - player->xPath;
        sBehind.z = shipZ;
        sTurn = 0.0f;
        sStep = gGameFrameCount;
        origin->x = player->xPath;
        origin->y = (gLevelType == LEVELTYPE_SPACE) ? player->yPath - 560.0f : 0.0f;
        origin->z = 0.0f;
        *turn = 0.0f;
        return false;
    }
    if ((gGameFrameCount - sStep < 0) || (gGameFrameCount - sStep > 1)) {
        // It has just come
        sBehind.x = player->vel.x * 5.0f;
        sBehind.z = player->vel.z * 5.0f;
        sTurn = player->yRot_114;
    } else if ((gGameFrameCount != sStep) && (player->state == PLAYERSTATE_LEVEL_COMPLETE)) {
        // To where the boss stands in its middle, however the ship flies on
        const f32 toX = gBosses[0].obj.pos.x + SIN_DEG(sTurn) * 1500.0f;
        const f32 toZ = gBosses[0].obj.pos.z + COS_DEG(sTurn) * 1500.0f;

        sBehind.x += player->vel.x;
        sBehind.z += player->vel.z;
        sBehind.x += (player->pos.x - sBehind.x - toX) * 0.06f;
        sBehind.z += (shipZ - sBehind.z - toZ) * 0.06f;
    } else if (gGameFrameCount != sStep) {
        // It turns a bit ahead of the ship, to where that points its nose: there is more to see of what comes in a curve
        f32 rest = player->yRot_114 + player->rot.y * 0.3f - sTurn;

        // (The ship's own steps, not its place: that jumps when the level opens up)
        sBehind.x = (sBehind.x + player->vel.x) * 0.85f;
        sBehind.z = (sBehind.z + player->vel.z) * 0.85f;
        while (rest > 180.0f) {
            rest -= 360.0f;
        }
        while (rest < -180.0f) {
            rest += 360.0f;
        }
        sTurn += CLAMP(rest * 0.15f, -7.0f, 7.0f); // (at the level's limits the ship turns around at once)
    }
    sStep = gGameFrameCount;
    origin->x = player->pos.x - sBehind.x;
    origin->y = 0.0f;
    origin->z = shipZ - sBehind.z;
    *turn = sTurn * M_DTOR;
    return true;
}

// (what it was last time)
static Vec3f sMiniatureOrigin;
static f32 sMiniatureTurn;

bool VR_MiniaturePlace(Vec3f* origin, f32* turn) {
    const bool open = VR_MiniaturePlaceNow(origin, turn);

    sMiniatureOrigin = *origin;
    sMiniatureTurn = *turn;
    return open;
}

// @ar: Where the player's ship is in the miniature: from its origin, and turned as that is
void VR_MiniatureShip(f32* x, f32* y, f32* z) {
    f32 toX = 0.0f;
    f32 toY = 300.0f;
    f32 toZ = 0.0f;

    if ((gGameState == GSTATE_PLAY) && (gPlayer != NULL)) {
        const Player* own = VR_OwnShip();

        toX = own->pos.x - sMiniatureOrigin.x;
        toY = own->pos.y - sMiniatureOrigin.y;
        toZ = own->trueZpos + own->zPath - sMiniatureOrigin.z;
    }
    *x = toX * cosf(sMiniatureTurn) - toZ * sinf(sMiniatureTurn);
    *y = toY;
    *z = toX * sinf(sMiniatureTurn) + toZ * cosf(sMiniatureTurn);
}

// Whether others play too, here or (@lan) with a copy of the game somewhere else: then nobody stops the game for themselves
static bool VR_WithOthers(void) {
    return gCoopMode || gVersusMode || CoopNet_IsOn();
}

// @ar: The photo pause: the game stands still exactly as it is, to look around or to take pictures. There's no pause screen,
// nothing disappears, and the miniature stays where it is. The headset's button for it (VR_PhotoButton) starts and ends it
static bool sPhotoPause = false;

// Play_Main asks in every step: whether the game stops now, or goes on
bool VR_PhotoPauses(void) {
    const bool pressed = VR_PhotoButton();

    if (gPlayState != PLAY_PAUSE) {
        sPhotoPause = pressed && (gPlayState == PLAY_UPDATE) && gPauseEnabled && !VR_WithOthers();
        return sPhotoPause;
    }
    return sPhotoPause && pressed;
}

bool VR_PhotoPause(void) {
    return sPhotoPause && (gPlayState == PLAY_PAUSE);
}

// @ar: Whether a level is being flown. (Also when the ship was shot down, and it begins once more)
bool VR_InLevel(void) {
    return gGameState == GSTATE_PLAY;
}

// The normal pause, with its screen
s32 VR_Paused(void) {
    return (gGameState == GSTATE_PLAY) && (gPlayState == PLAY_PAUSE) && !sPhotoPause;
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
#ifdef HANDHELD
        // @mobile: whoever comes back from another app finds the game paused, and goes on with START
        if (Handheld_WasAway() && VR_CanPause() && !VR_WithOthers()) {
            return true;
        }
#endif
        return goOn;
    }
    if (!sPaused && VR_CanPause() && !VR_WithOthers()) {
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
