// @coop: automated test support. Nothing here runs unless the STARSHIP_COOP_AUTOTEST / STARSHIP_COOP_BOT environment
// variables are set, so normal play is never affected.
//
//   STARSHIP_COOP_AUTOTEST=<level>   skip the menus and start that level: corneria, meteo, sectorx, area6, sectory,
//                                    venom1, solar, zoness, andross, macbeth, titania, aquas, fortuna, katina, bolse,
//                                    sectorz, venom2 (or "1" for Corneria). Add "+2" for the second phase / warp
//                                    (meteo+2, sectorx+2, andross+2). Also "training", and "ending" for the scenes and
//                                    credits after Andross; these two only stop after STARSHIP_COOP_TEST_SECONDS.
//                                    And "versus": a point match in Corneria, "versus+2" a battle royal over Katina,
//                                    "versus+3" a time trial at Sector Z
//   STARSHIP_COOP_TEST_ONE_LEVEL=1   quit as soon as the level is over, as Quit in the menu does
//   STARSHIP_COOP_BOT=1|god          every co-op player (and Player 1) is flown by a random bot. "god" keeps all the
//                                    ships at full shields; otherwise they can die, and Player 1 never runs out of lives.
//   STARSHIP_COOP_TEST_SECONDS=<n>   quit after n seconds (without saving settings, except on the headset)
//   STARSHIP_COOP_TEST_LIGHTS=<n>    the menu's "Recommended lights", but going on and off every n seconds
//   STARSHIP_COOP_TEST_OLD_DRAWS=1   on the headset, everything is drawn in the old, slower way (gfx_opengl.cpp)
//   STARSHIP_COOP_TEST_TIMES=1       in VR, once a second the log tells what the pictures' time went into
//   STARSHIP_COOP_TEST_VIEW=1        in VR, whoever wears the headset looks straight ahead, even if it lies on a desk
//   STARSHIP_COOP_TEST_FLAT=1        the headset's app without a headset, on any Android device or the emulator (Engine.cpp)
//   STARSHIP_COOP_TEST_AR=1|window   on the headset, AR is on (with "window" the miniature never shows)
//   STARSHIP_COOP_TEST_TABLE=<how>   on a phone or tablet, AR is on, with a made-up room instead of the camera's picture. "fly":
//                                    the miniature finds its place by itself. "hand": it waits for a tap, the table is only
//                                    known after 11 s, and now and then the camera looks away or gets lost. "rough": the same,
//                                    but its height is measured before. "drift": the table is known soon and its height
//                                    measured all the time, but after 14 s the device's idea of its own height gets wrong
//                                    by 1 cm each second (9 at most, and after 46 s it's right again). "marks": printed markers
//                                    lie on the table, and the device's idea of its place gets wrong in every direction
//   STARSHIP_COOP_SEED=<n>           bot random seed
//   STARSHIP_COOP_BOT_CALM=1         for screenshots: on rails the bots fly side by side near the middle, and take turns
//                                    firing lasers and charging up; no rolls, loops, boosts, bombs or pauses
//   STARSHIP_COOP_BOT_SPREAD=1       like CALM, but the bots hold lanes far out to the sides (Player 1 far right,
//                                    Player 2 far left, Players 3 and 4 in between), to test culling for side players
//   STARSHIP_COOP_BOT_DIVE=<player>  this one (1 to 4) keeps flying as low as possible: under bridges, and through Zoness's waves
//   STARSHIP_COOP_BOT_FINISH=<n>     after n seconds in the level, it ends as if its boss was beaten (the bots hardly
//                                    ever manage to beat one)
//   STARSHIP_COOP_BOT_OUTCOME=<how>  with BOT_FINISH, how it ends: "complete" (the mission's weaker result: another end
//                                    scene in some levels, and another way on the map) or "warp" (into the warp zone,
//                                    Meteo and Sector X); by default the mission is accomplished
//   STARSHIP_COOP_BOT_ROUTE=2        Corneria goes the other way, to the carrier, as if someone had flown through all the
//                                    arches
//   STARSHIP_COOP_BOT_INTROS=1       the bots watch each level's opening scene to its end, instead of skipping it
//   STARSHIP_COOP_BOT_MORTAL_AT=<n>  in god mode: from this place of the level's path on the players can lose their ship
//   STARSHIP_COOP_BOT_AIM=1          every shot of the players hits something: the boss if there is one, else an enemy
//                                    near by; bosses take four times the damage, half of it as if from a bomb, which
//                                    some of their parts need. So the bots do beat them, and their last scenes get
//                                    tried as well. With 2, parts that open up only for moments (Area 6, Aquas, Bolse,
//                                    Macbeth) get hit directly too
//   STARSHIP_COOP_STARS=<n>          no more than n stars in the sky (a memory checker takes ages for the VR sky's 9000)
//   STARSHIP_COOP_EARS=1             once a second cooptest.log tells what the player at this device hears of the ships
//   STARSHIP_COOP_PADLOG=1           write every button press and stick push of each player to cooptest.log
//   STARSHIP_COOP_FAKEPADS=<1-3>     plug in that many virtual test gamepads that take turns pushing their stick (pad
//                                    1 right, pad 2 up, pad 3 left); with STARSHIP_COOP_PADLOG=1 the log shows who
//                                    each one drives
//   STARSHIP_COOP_TEST_PICTURES=<n>  every n seconds of the level, the players' views are saved as view<player>-<step>.ppm
//                                    beside the game, also if its window is hidden. (On Windows the views' width has to be a
//                                    multiple of 64, and anti-aliasing off)
//   STARSHIP_COOP_BOT_HUMAN_P1=1     the bots leave Player 1 alone (a person plays it, e.g. in the VR headset): no
//                                    flying, menu presses, intro skips or pauses for Player 1
//
// The test log lines all start with "[cooptest]" in logs/Starship.log. On the headset the app gets the switches from a
// file (see TestFlight.java), and most of the lines are in Android's log too.

#include "global.h"
#include "sf64audio_provisional.h"
#include "log/luslog.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdio.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

void Play_Setup(void);
f32 Coop_TrackOffset(s32 n);
bool Coop_SeparatePace(void);

typedef struct {
    const char* name;
    LevelId level;
} CoopTestLevel;

static const CoopTestLevel sTestLevels[] = {
    { "corneria", LEVEL_CORNERIA }, { "meteo", LEVEL_METEO },     { "sectorx", LEVEL_SECTOR_X },
    { "area6", LEVEL_AREA_6 },      { "sectory", LEVEL_SECTOR_Y }, { "venom1", LEVEL_VENOM_1 },
    { "solar", LEVEL_SOLAR },       { "zoness", LEVEL_ZONESS },   { "andross", LEVEL_VENOM_ANDROSS },
    { "macbeth", LEVEL_MACBETH },   { "titania", LEVEL_TITANIA }, { "aquas", LEVEL_AQUAS },
    { "fortuna", LEVEL_FORTUNA },   { "katina", LEVEL_KATINA },   { "bolse", LEVEL_BOLSE },
    { "sectorz", LEVEL_SECTOR_Z },  { "venom2", LEVEL_VENOM_2 },   { "training", LEVEL_TRAINING },
    { "versus", LEVEL_VERSUS },
};

// @vrcoop: records a flight, to compare it with another one (CoopRecord.cpp)
bool CoopRecord_Start(void);
void CoopRecord_Step(void);
static void CoopTest_ResetBots(void);

void PfxRecommendedLights(void); // (ImguiUI.cpp)

static const char* CoopTest_Env(const char* name) {
    const char* v = getenv(name);
    return ((v != NULL) && (v[0] != '\0')) ? v : NULL;
}

// Called once on the title screen when STARSHIP_COOP_AUTOTEST is set
void CoopTest_StartLevel(void) {
    const char* want = CoopTest_Env("STARSHIP_COOP_AUTOTEST");
    LevelId level = LEVEL_CORNERIA;
    s32 phase = 0;
    size_t i;

    if (want == NULL) {
        return;
    }
    if (CoopNet_TestBefore() != NULL) {
        want = CoopNet_TestBefore();
    }
    if (strcmp(want, "k") == 0) {
        level = LEVEL_KATINA;
    }
    if (strcmp(want, "ending") == 0) {
        level = LEVEL_VENOM_ANDROSS; // see CoopTest_StartEnding
    }
    for (i = 0; i < ARRAY_COUNT(sTestLevels); i++) {
        size_t n = strlen(sTestLevels[i].name);

        if (strncmp(want, sTestLevels[i].name, n) == 0) {
            level = sTestLevels[i].level;
            if (strstr(want, "+2") != NULL) {
                phase = 1;
            }
            break;
        }
    }
    if (level == LEVEL_VERSUS) { // (what the menu asks for before a match, see fox_option.c)
        const s32 kind = (strstr(want, "+3") != NULL) ? 2 : phase;

        phase = 0;
        gVsMatchType = (kind == 0) ? VS_MATCH_POINTS : (kind == 1) ? VS_MATCH_BATTLE : VS_MATCH_TIME;
        gVersusStage = (kind == 0) ? VS_STAGE_CORNERIA : (kind == 1) ? VS_STAGE_KATINA : VS_STAGE_SECTOR_Z;
        for (i = 0; i < ARRAY_COUNT(gPlayerInactive); i++) {
            gPlayerInactive[i] = (s32) i >= CLAMP(CVarGetInteger("gCoopPlayers", 2), 2, 4);
        }
    }
    Memory_FreeAll();
    Play_ClearObjectData();
    gCurrentLevel = level;
    gGameState = GSTATE_PLAY;
    gNextGameStateTimer = 2;
    gPlayState = PLAY_STANDBY;
    gDrawMode = DRAW_NONE;
    gHitCount = 0;
    // Test runs only: let START skip the level intros (the test runner backs up and restores the save file)
    for (i = 0; i < ARRAY_COUNT(gSaveFile.save.data.planet); i++) {
        gSaveFile.save.data.planet[i].normalClear = 1;
    }
    Play_Setup();
    // @vrcoop: the part comes after the setup, which goes back to the first one (as in Game_SetGameState)
    gLevelPhase = phase;
    if ((phase != 0) && (level != LEVEL_VENOM_ANDROSS)) {
        D_ctx_8017782C = false;
    }
    if ((CoopNet_TestBefore() == NULL) && !CoopNet_TestGoesOn() && (CoopRecord_Start() || CoopNet_IsOn())) {
        CoopTest_ResetBots();
    }
    LUSLOG_INFO("[cooptest] start level %d phase %d (%s), players %d", level, phase, want,
                CVarGetInteger("gCoopPlayers", 2));
}

// Also written to cooptest.log next to the game, flushed line by line (the runner reads it after the game quits)
static void CoopTest_File(const char* text) {
    FILE* f = fopen("cooptest.log", "a");

    if (f != NULL) {
        fprintf(f, "%s\n", text);
        fclose(f);
    }
#ifdef __ANDROID__
    // With the time, next to the headset's own statistics
    __android_log_print(ANDROID_LOG_INFO, "StarshipVR", "[cooptest] %s", text);
#endif
}

// ---- Bot -------------------------------------------------------------------------------------------------------------

typedef struct {
    u32 seed;
    s32 stickX, stickY;
    s32 targetX, targetY;
    s32 retarget;
    s32 fireHold;  // frames left holding A (a charge shot)
    s32 fireTimer; // frames to the next tap
    s32 boostTimer, boostHold, brakeHold;
    s32 loopHold;
} CoopBot;

static CoopBot sBots[4];
static s32 sBotMode = -1; // -1 unknown, 0 off, 1 on, 2 god
static s32 sSyncEvent = 0; // all players at once: 1 boost, 2 brake, 3 somersault, 4 Player 1 brakes / rest boost
static s32 sSyncTimer = 0;
static s32 sPauseStep = 0;
static s32 sPauseCount = 0;
static u32 sBotFrame = 0;

// @vrcoop: a recorded flight has to be the same every time, however long the title screen took
static void CoopTest_ResetBots(void) {
    sBotMode = -1;
    sSyncEvent = sSyncTimer = 0;
    sPauseStep = sPauseCount = 0;
    sBotFrame = 0;
    memset(gControllerHold, 0, sizeof(gControllerHold));
    memset(gControllerPress, 0, sizeof(gControllerPress));
}

static s32 CoopTest_BotMode(void) {
    if (sBotMode < 0) {
        const char* v = CoopTest_Env("STARSHIP_COOP_BOT");
        sBotMode = (v == NULL) ? 0 : ((strcmp(v, "god") == 0) ? 2 : 1);
        if (sBotMode != 0) {
            const char* seed = CoopTest_Env("STARSHIP_COOP_SEED");
            u32 base = (seed != NULL) ? (u32) strtoul(seed, NULL, 10) : 12345u;

            for (s32 i = 0; i < 4; i++) {
                memset(&sBots[i], 0, sizeof(CoopBot));
                sBots[i].seed = base * 2654435761u + (u32) i * 40503u + 1u;
            }
        }
    }
    return sBotMode;
}

static s32 CoopTest_Rand(CoopBot* bot, s32 n) {
    bot->seed = bot->seed * 1103515245u + 12345u;
    return (s32) ((bot->seed >> 16) % (u32) n);
}

// Called for each port before its input is read. Returns true if the bot drove it.
bool CoopTest_OverridePad(s32 port, OSContPad* pad) {
    CoopBot* bot;
    u16 buttons = 0;
    s32 players;
    bool playing;

    if ((CoopTest_BotMode() == 0) || (port < 0) || (port >= 4)) {
        return false;
    }
    players = CLAMP(CVarGetInteger("gCoopPlayers", 2), 2, 4);
    if (port >= players) {
        return false;
    }
    bot = &sBots[port];
    playing = (gGameState == GSTATE_PLAY) && (gPlayState != PLAY_PAUSE);

    if (port == 0) {
        sBotFrame++;
        // Every 30 s: everyone does the same thing at the same moment for 2 s
        if ((sBotFrame % 900) == 450) {
            sSyncEvent = 1 + CoopTest_Rand(bot, 4);
            sSyncTimer = 60;
            LUSLOG_INFO("[cooptest] sync event %d", sSyncEvent);
        }
        if (sSyncTimer > 0) {
            sSyncTimer--;
        } else {
            sSyncEvent = 0;
        }
        // STARSHIP_COOP_BOT_HUMAN_P1=1: a person plays Player 1
        if (CoopTest_Env("STARSHIP_COOP_BOT_HUMAN_P1") != NULL) {
            return false;
        }
    }

    if (gGameState != GSTATE_PLAY) {
        // Menus, map, game over: keep pressing A to move on (STARSHIP_COOP_BOT_MAP_IDLE=1: leave the map alone)
        if ((port == 0) && ((sBotFrame % 40) == 0) &&
            !((gGameState == GSTATE_MAP) && (CoopTest_Env("STARSHIP_COOP_BOT_MAP_IDLE") != NULL))) {
            buttons |= A_BUTTON;
        }
        pad->button = buttons;
        pad->stick_x = pad->stick_y = 0;
        pad->err_no = 0;
        return true;
    }

    // Skip level intros with START (Player 1)
    if ((port == 0) && (gPlayer != NULL) && (gPlayer[0].state == PLAYERSTATE_LEVEL_INTRO)) {
        pad->button =
            (((sBotFrame % 20) == 0) && (CoopTest_Env("STARSHIP_COOP_BOT_INTROS") == NULL)) ? START_BUTTON : 0;
        pad->stick_x = pad->stick_y = 0;
        pad->err_no = 0;
        return true;
    }

    // STARSHIP_COOP_BOT_CALM=1: a tidy formation for screenshots
    if (playing && (gPlayer != NULL) && (gPlayer[port].state == PLAYERSTATE_ACTIVE) && !gVersusMode &&
        (gLevelMode == LEVELMODE_ON_RAILS) &&
        ((CoopTest_Env("STARSHIP_COOP_BOT_CALM") != NULL) || (CoopTest_Env("STARSHIP_COOP_BOT_SPREAD") != NULL))) {
        static const f32 sLaneX[4] = { -90.0f, 230.0f, -400.0f, 540.0f };
        static const f32 sSpreadX[4] = { 1000.0f, -1000.0f, -400.0f, 400.0f };
        static const f32 sLaneY[4] = { 60.0f, 130.0f, 170.0f, 40.0f };
        Player* player = &gPlayer[port];
        bool spread = (CoopTest_Env("STARSHIP_COOP_BOT_SPREAD") != NULL);
        f32 wave = sBotFrame * 0.03f + port * 1.7f;
        f32 dx = spread ? (player->xPath + sSpreadX[port] - player->pos.x)
                        : (player->xPath + sLaneX[port] + SIN_DEG(wave * 57.3f) * 90.0f - player->pos.x);
        f32 dy = player->yPath + sLaneY[port] + SIN_DEG(wave * 40.0f) * 60.0f - player->pos.y;
        s32 step = (sBotFrame + port * 45) % 180;

        if (step < 90) {
            buttons |= ((step % 5) == 0) ? gShootButton[port] : 0;
        } else if (step < 160) {
            buttons |= gShootButton[port];
        }
        pad->button = buttons;
        pad->stick_x = (s8) CLAMP(dx * 0.25f, -45.0f, 45.0f);
        pad->stick_y = (s8) CLAMP(-dy * 0.25f, -45.0f, 45.0f);
        pad->err_no = 0;
        return true;
    }

    // Pause and resume once a minute (Player 1)
    if (port == 0) {
        if ((sBotFrame % 1800) == 1500) {
            sPauseStep = 1;
        }
        if (sPauseStep == 1) {
            buttons |= START_BUTTON;
            sPauseStep = 2;
            sPauseCount++;
            LUSLOG_INFO("[cooptest] pause%s", "");
        } else if ((sPauseStep >= 2) && (sPauseStep < 90)) {
            // STARSHIP_COOP_BOT_RETRY=1: the second pause picks Retry (back to the world map)
            if ((sPauseCount == 2) && (CoopTest_Env("STARSHIP_COOP_BOT_RETRY") != NULL) && (gPlayState == PLAY_PAUSE)) {
                if (sPauseStep == 30) {
                    buttons |= D_JPAD; // Retry is the lower option
                } else if (sPauseStep == 50) {
                    buttons |= A_BUTTON;
                    LUSLOG_INFO("[cooptest] retry%s", "");
                    CoopTest_File("retry");
                }
            }
            sPauseStep++;
        } else if (sPauseStep == 90) {
            if (gPlayState == PLAY_PAUSE) {
                buttons |= START_BUTTON;
                LUSLOG_INFO("[cooptest] resume%s", "");
            }
            sPauseStep = 0;
        }
    }
    if (!playing || (sPauseStep >= 2)) {
        pad->button = buttons;
        pad->stick_x = pad->stick_y = 0;
        pad->err_no = 0;
        return true;
    }

    // Wander the stick
    if (--bot->retarget <= 0) {
        bot->retarget = 20 + CoopTest_Rand(bot, 60);
        bot->targetX = CoopTest_Rand(bot, 151) - 75;
        bot->targetY = CoopTest_Rand(bot, 151) - 75;
    }
    bot->stickX += CLAMP(bot->targetX - bot->stickX, -8, 8);
    bot->stickY += CLAMP(bot->targetY - bot->stickY, -8, 8);

    // Fire: mostly taps, sometimes a charge shot
    if (bot->fireHold > 0) {
        bot->fireHold--;
        buttons |= gShootButton[port];
    } else if (--bot->fireTimer <= 0) {
        bot->fireTimer = 4 + CoopTest_Rand(bot, 6);
        if (CoopTest_Rand(bot, 40) == 0) {
            bot->fireHold = 70;
        } else {
            buttons |= gShootButton[port];
        }
    }

    // Boost / brake now and then
    if (bot->boostHold > 0) {
        bot->boostHold--;
        buttons |= gBoostButton[port];
    } else if (bot->brakeHold > 0) {
        bot->brakeHold--;
        buttons |= gBrakeButton[port];
    } else if (--bot->boostTimer <= 0) {
        bot->boostTimer = 150 + CoopTest_Rand(bot, 250);
        if (CoopTest_Rand(bot, 2) == 0) {
            bot->boostHold = 30 + CoopTest_Rand(bot, 40);
        } else {
            bot->brakeHold = 30 + CoopTest_Rand(bot, 40);
        }
    }

    // Somersault (stick back + boost), bombs, rolls, catch-up
    if (bot->loopHold > 0) {
        bot->loopHold--;
        bot->stickY = -80;
        buttons |= gBoostButton[port];
    } else if (CoopTest_Rand(bot, (CoopTest_Env("STARSHIP_COOP_BOT_LOOPS") != NULL) ? 120 : 700) == 0) {
        bot->loopHold = 20; // STARSHIP_COOP_BOT_LOOPS=1: somersault much more often
    }
    if (CoopTest_Rand(bot, 500) == 0) {
        buttons |= gBombButton[port];
    }
    if (CoopTest_Rand(bot, 300) == 0) {
        buttons |= (CoopTest_Rand(bot, 2) == 0) ? Z_TRIG : R_TRIG;
    }
    if (CoopTest_Rand(bot, 600) == 0) {
        buttons |= U_JPAD;
    }

    switch (sSyncEvent) {
        case 1:
            buttons |= gBoostButton[port];
            break;
        case 2:
            buttons |= gBrakeButton[port];
            break;
        case 3:
            if (sSyncTimer > 40) {
                bot->stickY = -80;
                buttons |= gBoostButton[port];
            }
            break;
        case 4:
            buttons |= (port == 0) ? gBrakeButton[port] : gBoostButton[port];
            break;
    }

    pad->button = buttons;
    pad->stick_x = (s8) CLAMP(bot->stickX, -80, 80);
    pad->stick_y = (s8) CLAMP(bot->stickY, -80, 80);
    // STARSHIP_COOP_BOT_CLIMB=1: keep pulling up (to test how things look from high above the ground)
    {
        static s32 sClimb = -1;
        if (sClimb < 0) {
            sClimb = (getenv("STARSHIP_COOP_BOT_CLIMB") != NULL) ? 1 : 0;
        }
        if (sClimb) {
            pad->stick_y = -50;
        }
    }
    {
        const char* dive = CoopTest_Env("STARSHIP_COOP_BOT_DIVE");

        if ((dive != NULL) && (atoi(dive) == (port + 1))) {
            pad->stick_y = 60;
        }
    }
    pad->err_no = 0;
    return true;
}

// ---- Monitor ---------------------------------------------------------------------------------------------------------

static f64 CoopTest_Now(void) {
#ifdef _WIN32
    return (f64) clock() / (f64) CLOCKS_PER_SEC;
#else
    // (clock() is the time that has passed only on Windows. Elsewhere it's how long the processor has worked)
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (f64) now.tv_sec + (f64) now.tv_nsec * 1e-9;
#endif
}

// STARSHIP_COOP_TEST_LIGHTS=<n>: so that one flight shows how fast the picture is with them and without
static void CoopTest_SwitchLights(f64 time) {
    static s32 sLast = -1;
    const char* seconds = CoopTest_Env("STARSHIP_COOP_TEST_LIGHTS");
    s32 on;

    if ((seconds == NULL) || (atoi(seconds) <= 0)) {
        return;
    }
    if (sLast < 0) {
        PfxRecommendedLights();
    }
    on = ((s32) time / atoi(seconds)) & 1;
    if (on != sLast) {
        sLast = on;
        CVarSetInteger("gPfxLights", on);
        CoopTest_File(on ? "lights on" : "lights off");
    }
}

// @ar: STARSHIP_COOP_BOT_ROUTE
static void CoopTest_TakeRoute(void) {
    const char* route = CoopTest_Env("STARSHIP_COOP_BOT_ROUTE");
    s32 i;

    if ((route == NULL) || (atoi(route) != 2) || (gGameState != GSTATE_PLAY) || (gPlayState != PLAY_UPDATE) ||
        (gPlayer == NULL) || (gCurrentLevel != LEVEL_CORNERIA) || (gLevelMode != LEVELMODE_ON_RAILS)) {
        return;
    }
    gRingPassCount = 7;
    gTeamShields[TEAM_ID_FALCO] = MAX(gTeamShields[TEAM_ID_FALCO], 100); // (he asks for it)
    for (i = 0; i < ARRAY_COUNT(gItems); i++) {
        if ((gItems[i].obj.status == OBJ_ACTIVE) && (gItems[i].obj.id == OBJ_ITEM_PATH_TURN_RIGHT) &&
            ((gItems[i].obj.pos.z + gPathProgress) > -100.0f)) {
            gItems[i].collected = true;
        }
    }
}

// @vrcoop: STARSHIP_COOP_BOT_FINISH, in game steps like all that the bots do
static void CoopTest_FinishLevel(void) {
    const char* seconds = CoopTest_Env("STARSHIP_COOP_BOT_FINISH");
    const char* outcome = CoopTest_Env("STARSHIP_COOP_BOT_OUTCOME");

    if ((seconds == NULL) || ((s32) (sBotFrame / 30) < atoi(seconds)) || (gGameState != GSTATE_PLAY) ||
        (gPlayState != PLAY_UPDATE) || (gPlayer == NULL) || (gPlayer[0].state != PLAYERSTATE_ACTIVE)) {
        return;
    }
    // The end of Sector Y needs the open space around its boss
    if ((gCurrentLevel == LEVEL_SECTOR_Y) && (gLevelMode != LEVELMODE_ALL_RANGE)) {
        return;
    }
    if ((outcome != NULL) && (strcmp(outcome, "warp") == 0)) {
        if ((gLevelPhase != 0) || ((gCurrentLevel != LEVEL_METEO) && (gCurrentLevel != LEVEL_SECTOR_X))) {
            return;
        }
        // As the game does it (and "L To Warp Zone" in PortEnhancements.c)
        if (gCurrentLevel == LEVEL_SECTOR_X) {
            gRingPassCount++;
            gSceneSetup = 1;
        }
        AUDIO_PLAY_SFX(NA_SE_WARP_HOLE, gDefaultSfxSource, 0);
        gMissionStatus = MISSION_WARP;
        gLeveLClearStatus[gCurrentLevel] = 1;
        gPlayer[0].csState = 0;
        gPlayer[0].state = PLAYERSTATE_ENTER_WARP_ZONE;
        return;
    }
    gMissionStatus =
        ((outcome != NULL) && (strcmp(outcome, "complete") == 0)) ? MISSION_COMPLETE : MISSION_ACCOMPLISHED;
    gCsFrameCount = 0;
    gPlayer[0].csState = gPlayer[0].csTimer = 0;
    gPlayer[0].state = PLAYERSTATE_LEVEL_COMPLETE;
}

// STARSHIP_COOP_BOT_AIM: a new shot goes to the middle of one of its target's hitboxes, where the game's own check finds it
static bool CoopTest_AimAt(PlayerShot* shot, Object* obj, f32* hitbox) {
    s32 count = *hitbox++;
    s32 found = 0;
    s32 i;
    Vec3f turn;
    Vec3f boxTurn = { 0.0f, 0.0f, 0.0f };
    Vec3f boxPos = { 0.0f, 0.0f, 0.0f };
    Vec3f toBox;

    for (i = 0; (i < count) && (hitbox[0] < HITBOX_SHADOW); i++, hitbox += 6) {
        turn.x = turn.y = turn.z = 0.0f;
        if (hitbox[0] == HITBOX_ROTATED) {
            turn.x = hitbox[1];
            turn.y = hitbox[2];
            turn.z = hitbox[3];
            hitbox += 4;
        }
        // The game moves the box of a part that is gone, or that can't be hurt just now, far away
        if ((fabsf(hitbox[0]) < 50000.0f) && (CoopTest_Rand(&sBots[0], ++found) == 0)) {
            boxTurn = turn;
            boxPos.z = hitbox[0];
            boxPos.y = hitbox[2];
            boxPos.x = hitbox[4];
        }
    }
    if (found == 0) {
        return false;
    }
    // The way back of PlayerShot_CheckObjectHitbox
    Matrix_RotateY(gCalcMatrix, obj->rot.y * M_DTOR, MTXF_NEW);
    Matrix_RotateX(gCalcMatrix, obj->rot.x * M_DTOR, MTXF_APPLY);
    Matrix_RotateZ(gCalcMatrix, obj->rot.z * M_DTOR, MTXF_APPLY);
    Matrix_RotateY(gCalcMatrix, boxTurn.y * M_DTOR, MTXF_APPLY);
    Matrix_RotateX(gCalcMatrix, boxTurn.x * M_DTOR, MTXF_APPLY);
    Matrix_RotateZ(gCalcMatrix, boxTurn.z * M_DTOR, MTXF_APPLY);
    Matrix_MultVec3fNoTranslate(gCalcMatrix, &boxPos, &toBox);
    shot->obj.pos.x = obj->pos.x + toBox.x - shot->vel.x;
    shot->obj.pos.y = obj->pos.y + toBox.y - shot->vel.y;
    shot->obj.pos.z = obj->pos.z + toBox.z - shot->vel.z;
    return true;
}

// STARSHIP_COOP_BOT_AIM=2: a hit on any of a target's parts, as from a shot of Player 1
static void CoopTest_HitParts(void) {
    static const s16 aquasParts[] = { 13, 14, 15, 18 }; // the eye's lid, both tentacles, the eye
    s32 damage = (gCurrentLevel == LEVEL_AQUAS) ? 31 : (gCurrentLevel == LEVEL_BOLSE) ? 15 : 30; // (31: a torpedo's)
    s32 i;

    for (i = 0; i < ARRAY_COUNT(gBosses); i++) {
        if ((gBosses[i].obj.status == OBJ_ACTIVE) && (gBosses[i].info.hitbox != NULL) &&
            (gBosses[i].info.hitbox[0] >= 1.0f)) {
            gBosses[i].dmgType = DMG_BEAM;
            gBosses[i].dmgPart = (gBosses[i].obj.id == OBJ_BOSS_AQ_BACOON)
                                     ? aquasParts[CoopTest_Rand(&sBots[0], ARRAY_COUNT(aquasParts))]
                                     : CoopTest_Rand(&sBots[0], (s32) gBosses[i].info.hitbox[0]);
            gBosses[i].damage = damage;
        }
    }
    for (i = 0; i < ARRAY_COUNT(gActors); i++) {
        if ((gActors[i].obj.status == OBJ_ACTIVE) && (gActors[i].info.hitbox != NULL) &&
            (gActors[i].info.hitbox[0] >= 1.0f) &&
            ((gActors[i].obj.id == OBJ_ACTOR_MA_LOCOMOTIVE) || (gActors[i].obj.id == OBJ_ACTOR_207) ||
             (gActors[i].obj.id == OBJ_ACTOR_256) || (gActors[i].obj.id == OBJ_ACTOR_257) ||
             (gActors[i].obj.id == OBJ_ACTOR_BO_SHIELD_REACTOR))) {
            gActors[i].dmgType = DMG_BEAM;
            gActors[i].dmgPart = CoopTest_Rand(&sBots[0], (s32) gActors[i].info.hitbox[0]);
            gActors[i].damage = damage;
            gActors[i].dmgSource = Coop_DmgSource(0);
        }
    }
}

static void CoopTest_AimShots(void) {
    static s32 sAimedTimer[ARRAY_COUNT(gPlayerShots)];
    const char* aim = CoopTest_Env("STARSHIP_COOP_BOT_AIM");
    s32 i;
    s32 j;

    if ((aim == NULL) || (gGameState != GSTATE_PLAY) ||
        (gPlayState != PLAY_UPDATE) || (gPlayer == NULL) || (gPlayer[0].state != PLAYERSTATE_ACTIVE)) {
        return;
    }
    for (i = 0; i < ARRAY_COUNT(gBosses); i++) {
        // (the bosses of Aquas and Bolse only count, or count more of, a normal hit)
        if ((gBosses[i].obj.status == OBJ_ACTIVE) && (gBosses[i].dmgType != DMG_NONE) &&
            (gCurrentLevel != LEVEL_AQUAS) && (gCurrentLevel != LEVEL_BOLSE)) {
            // (hit in the step before, and not counted yet; some bosses keep a hit for longer)
            gBosses[i].damage = (gBosses[i].damage > 30) ? 120 : gBosses[i].damage * 4;
            if (CoopTest_Rand(&sBots[0], 2) == 0) {
                gBosses[i].dmgType = DMG_BOMB;
            }
        }
    }
    if ((atoi(aim) >= 2) && ((gGameFrameCount % 5) == 0)) {
        CoopTest_HitParts();
    }
    for (i = 0; i < ARRAY_COUNT(gPlayerShots); i++) {
        PlayerShot* shot = &gPlayerShots[i];
        bool isNew = (shot->obj.status == SHOT_ACTIVE) && (shot->timer > sAimedTimer[i]);
        bool aimed = false;

        sAimedTimer[i] = (shot->obj.status == SHOT_ACTIVE) ? shot->timer : 0; // it only counts down
        if (!isNew || ((shot->sourceId != TEAM_ID_FOX) && !Coop_IsPlayer(shot->sourceId)) ||
            (shot->obj.id == PLAYERSHOT_LOCK_SEARCH)) {
            continue;
        }
        for (j = 0; (j < ARRAY_COUNT(gBosses)) && !aimed; j++) {
            Boss* boss = &gBosses[(j + sBotFrame) % ARRAY_COUNT(gBosses)];
            if ((boss->obj.status == OBJ_ACTIVE) && (boss->info.hitbox != NULL) &&
                (CoopTest_Rand(&sBots[0], 4) != 0)) {
                aimed = CoopTest_AimAt(shot, &boss->obj, boss->info.hitbox);
            }
        }
        for (j = 0; (j < ARRAY_COUNT(gActors)) && !aimed; j++) {
            Actor* actor = &gActors[(j + sBotFrame) % ARRAY_COUNT(gActors)];
            if ((actor->obj.status == OBJ_ACTIVE) && (actor->info.hitbox != NULL) &&
                (fabsf(actor->obj.pos.z - gPlayer[shot->sourceId].trueZpos) < 6000.0f)) {
                aimed = CoopTest_AimAt(shot, &actor->obj, actor->info.hitbox);
            }
        }
    }
}

// STARSHIP_COOP_AUTOTEST=ending: from Andross to the ending, as at the end of Venom's last scene
static void CoopTest_StartEnding(void) {
    extern s32 D_ending_80196D00;
    static bool sDone = false;
    const char* want = CoopTest_Env("STARSHIP_COOP_AUTOTEST");

    if (!sDone && (want != NULL) && (strcmp(want, "ending") == 0) && (gGameState == GSTATE_PLAY) &&
        (gPlayState == PLAY_UPDATE)) {
        sDone = true;
        Play_GenerateStarfield();
        gStarCount = 500;
        gNextGameState = GSTATE_ENDING;
        D_ending_80196D00 = 0;
        AUDIO_SET_SPEC(SFXCHAN_0, AUDIOSPEC_27);
    }
}

// STARSHIP_COOP_TEST_PICTURES: called while the split screen's views have just been drawn. The renderer reads them back when
// it gets there; a step later they're in memory, and are written
void CoopTest_TakePictures(const s32* fbs, const s32* nativeW, const s32* nativeH, s32 first, s32 end, s32 only) {
    static s32 sEvery = -1;
    static s32 sStep = 0;
    static u16* sPicture[4];
    static s32 sWide[4];
    static s32 sHigh[4];
    s32 view;

    if (sEvery < 0) {
        const char* every = CoopTest_Env("STARSHIP_COOP_TEST_PICTURES");

        sEvery = (every != NULL) ? (s32) (atof(every) * 30.0) : 0;
    }
    if (sEvery <= 0) {
        return;
    }
    sStep++;
    for (view = 0; view < 4; view++) {
        if (sPicture[view] != NULL) {
            char name[40];
            FILE* f;

            snprintf(name, sizeof(name), "view%d-%05d.ppm", view + 1, sStep - 1);
            f = fopen(name, "wb");
            if (f != NULL) {
                fprintf(f, "P6\n%d %d\n255\n", sWide[view], sHigh[view]);
                for (s32 i = 0; i < sWide[view] * sHigh[view]; i++) {
                    const u16 c = sPicture[view][i];

                    fputc((c >> 11) * 255 / 31, f);
                    fputc(((c >> 6) & 31) * 255 / 31, f);
                    fputc(((c >> 1) & 31) * 255 / 31, f);
                }
                fclose(f);
            }
            free(sPicture[view]);
            sPicture[view] = NULL;
        }
        if ((view >= first) && (view < end) && ((only < 0) || (view == only)) && ((sStep % sEvery) == 0)) {
            sWide[view] = OTRGetCurrentWidth() * SCREEN_WIDTH / nativeW[view];
            sHigh[view] = OTRGetCurrentHeight() * SCREEN_HEIGHT / nativeH[view];
            sPicture[view] = calloc(sWide[view] * sHigh[view], sizeof(u16));
            gDPReadFB(gMasterDisp++, fbs[view], sPicture[view], 0, 0, sWide[view], sHigh[view], false);
        }
    }
}

// Called once per game update
void CoopTest_Monitor(void) {
    static bool sInit = false;
    static bool sActive = false;
    static f64 sStart;
    static f64 sLastLog;
    static s32 sUpdates = 0;
    static u32 sInside[24]; // (STARSHIP_COOP_EARS)
    static s32 sInsideCount = 0;
    static s32 sLimit = 0;
    static s32 sLastState = -1;
    static s32 sLastLevel = -100;
    static s32 sLastBoss = -1;
    static s32 sLastPhase = -1;
    static s32 sSteps = 0;
    static LevelId sLevel;
    static bool sIsOver = false;
    f64 now;
    s32 i;

    if (!sInit) {
        const char* secs = CoopTest_Env("STARSHIP_COOP_TEST_SECONDS");

        sInit = true;
        sActive = (CoopTest_Env("STARSHIP_COOP_AUTOTEST") != NULL) || (CoopTest_BotMode() != 0);
        sLimit = (secs != NULL) ? atoi(secs) : 0;
        sStart = sLastLog = CoopTest_Now();
    }
    if (!sActive || sIsOver) {
        return;
    }
    CoopRecord_Step();
    CoopTest_TakeRoute();
    CoopTest_FinishLevel();
    CoopTest_AimShots();
    CoopTest_StartEnding();
    sUpdates++;
    now = CoopTest_Now();
    CoopTest_SwitchLights(now - sStart);

    // STARSHIP_COOP_BOOM=<sec>: a boss's big death explosion goes off ahead of Player 1 (to check its light)
    {
        static bool sBoomDone = false;
        const char* boom = CoopTest_Env("STARSHIP_COOP_BOOM");
        if (!sBoomDone && (boom != NULL) && (gGameState == GSTATE_PLAY) && (gPlayState == PLAY_UPDATE) &&
            (gPlayer != NULL) && (gPlayer[0].state == PLAYERSTATE_ACTIVE) && (now - sStart >= atof(boom))) {
            sBoomDone = true;
            Effect_Effect383_Spawn(gPlayer[0].pos.x, gPlayer[0].pos.y, gPlayer[0].trueZpos - 1500.0f, 80.0f);
            LUSLOG_INFO("[cooptest] %s", "boss explosion spawned ahead of Player 1");
        }
        // (it stays 1500 ahead, as a boss's would in a boss fight, where the camera stops)
        if (sBoomDone && (gPlayer != NULL)) {
            s32 e;
            for (e = 0; e < ARRAY_COUNT(gEffects); e++) {
                if ((gEffects[e].obj.status != OBJ_FREE) && (gEffects[e].obj.id == OBJ_EFFECT_383)) {
                    gEffects[e].obj.pos.z = gPlayer[0].trueZpos - 1500.0f;
                }
            }
        }
    }
    // STARSHIP_COOP_SHOOTP2=<sec>: from then on, an enemy laser is fired at Player 2 every second (to check that
    // enemy fire hits the other players too)
    {
        static f64 sNextShot = 0.0;
        const char* shoot = CoopTest_Env("STARSHIP_COOP_SHOOTP2");
        if ((shoot != NULL) && (gGameState == GSTATE_PLAY) && (gPlayState == PLAY_UPDATE) && (gPlayer != NULL) &&
            (gCamCount > 1) && (gPlayer[1].state == PLAYERSTATE_ACTIVE) && (now - sStart >= atof(shoot)) &&
            (now >= sNextShot)) {
            Player* p2 = &gPlayer[1];
            sNextShot = now + 1.0;
            func_effect_8007F04C(OBJ_EFFECT_ENEMY_LASER_1, p2->pos.x, p2->pos.y, p2->trueZpos - 400.0f, 0.0f, 0.0f,
                                 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 40.0f, 1.0f);
            LUSLOG_INFO("[cooptest] %s", "enemy laser fired at Player 2");
        }
    }
    // STARSHIP_COOP_STARS=<n>
    {
        const char* stars = CoopTest_Env("STARSHIP_COOP_STARS");
        if ((stars != NULL) && (gStarCount > atoi(stars) / 3)) {
            gStarCount = atoi(stars) / 3; // (three for each, see Background_DrawStarfield)
        }
    }
    // STARSHIP_COOP_COCKPIT=1: Player 1 flies in the cockpit view, the others don't
    if ((CoopTest_Env("STARSHIP_COOP_COCKPIT") != NULL) && (gGameState == GSTATE_PLAY) && (gPlayer != NULL) &&
        (gPlayer[0].state == PLAYERSTATE_ACTIVE)) {
        gPlayer[0].alternateView = true;
    }
    // Keep the run going: Player 1 never runs out of lives; in god mode nobody takes damage (but in versus mode)
    if (gGameState == GSTATE_PLAY) {
        if (gLifeCount[0] < 3) {
            gLifeCount[0] = 3;
        }
        const char* mortal = CoopTest_Env("STARSHIP_COOP_BOT_MORTAL_AT");
        if ((CoopTest_BotMode() == 2) && !gVersusMode && ((mortal == NULL) || (gPathProgress < atoi(mortal)))) {
            for (i = 0; i < gCamCount; i++) {
                if ((gPlayer != NULL) && (gPlayer[i].state == PLAYERSTATE_ACTIVE)) {
                    gPlayer[i].shields = 255;
                }
            }
        }
    }

    // STARSHIP_COOP_FAKEPADS=<n>: virtual test gamepads
    {
        static u32 sFakeFrame = 0;
        const char* fake = CoopTest_Env("STARSHIP_COOP_FAKEPADS");
        if (fake != NULL) {
            extern void CoopTest_FakePads(int count, unsigned frame);
            CoopTest_FakePads(atoi(fake), sFakeFrame++);
        }
    }

    // STARSHIP_COOP_PADLOG=1: which player each controller really drives
    if (CoopTest_Env("STARSHIP_COOP_PADLOG") != NULL) {
        static bool sPushed[4];
        for (i = 0; i < 4; i++) {
            bool pushed = (abs(gControllerHold[i].stick_x) > 40) || (abs(gControllerHold[i].stick_y) > 40);
            if ((gControllerPress[i].button != 0) || (pushed && !sPushed[i])) {
                char pl[96];
                snprintf(pl, sizeof(pl), "pad t=%.1f P%d press %04X stick %d,%d state %d", now - sStart, i + 1,
                         gControllerPress[i].button, gControllerHold[i].stick_x, gControllerHold[i].stick_y, gGameState);
                CoopTest_File(pl);
            }
            sPushed[i] = pushed;
        }
    }

    if ((gGameState != sLastState) || (gCurrentLevel != sLastLevel) || (gBossActive != sLastBoss) ||
        (gLevelPhase != sLastPhase)) {
        char ev[160];

        snprintf(ev, sizeof(ev), "event t=%.1f gamestate %d level %d phase %d boss %d coop %d cams %d", now - sStart,
                 gGameState, gCurrentLevel, gLevelPhase, gBossActive, gCoopMode, gCamCount);
        LUSLOG_INFO("[cooptest] %s", ev);
        CoopTest_File(ev);
        sLastState = gGameState;
        sLastLevel = gCurrentLevel;
        sLastBoss = gBossActive;
        sLastPhase = gLevelPhase;
    }

    // STARSHIP_COOP_EARS=1: once a second, what the player at this device hears of the ships: for each, whether its engine
    // is on, how the way it moves changes the engine's pitch (1.00: not at all), and where it is (right, up, behind).
    // Then what sounds, with how far away it is, and what has sounded inside the ship since the last line (pick-ups, lock-ons and
    // warnings; they are short, so every step is looked at)
    if ((CoopTest_Env("STARSHIP_COOP_EARS") != NULL) && (gGameState == GSTATE_PLAY) && (gPlayer != NULL)) {
        extern SfxBankEntry sSfxBanks[5][20];
        u8 e = sSfxBanks[SFX_BANK_SYSTEM][0].next;
        s32 most = 20;

        while ((e != 0xFF) && (e < 20) && (most-- > 0)) {
            const u32 id = sSfxBanks[SFX_BANK_SYSTEM][e].sfxId;

            for (i = 0; (i < sInsideCount) && (sInside[i] != id); i++) {}
            if ((i == sInsideCount) && (i < ARRAY_COUNT(sInside)) && (sSfxBanks[SFX_BANK_SYSTEM][e].state >= 3)) {
                sInside[sInsideCount++] = id;
            }
            e = sSfxBanks[SFX_BANK_SYSTEM][e].next;
        }
    }
    if ((CoopTest_Env("STARSHIP_COOP_EARS") != NULL) && (gGameState == GSTATE_PLAY) && (gPlayer != NULL) &&
        ((sUpdates % 30) == 0)) {
        extern PlayerNoiseModulation sPlayerNoise[4];
        extern SfxBankEntry sSfxBanks[5][20];
        char ears[800];
        s32 el = snprintf(ears, sizeof(ears), "ears step %d play %d:", gGameFrameCount, gPlayState);
        s32 bank;

        for (i = 0; (i < gCamCount) && (i < 4); i++) {
            const f32* at = Coop_HeardAt(gPlayer[i].sfxSource);

            el += snprintf(ears + el, sizeof(ears) - el, " P%d st %d engine %d pitch %.2f at %.0f/%.0f/%.0f", i + 1,
                           gPlayer[i].state, sPlayerNoise[i].form != FORM_NONE, sPlayerNoise[i].dopplerShift, at[0], at[1],
                           at[2]);
        }
        for (bank = 0; bank < 4; bank++) {
            u8 e = sSfxBanks[bank][0].next;
            s32 most = 20;

            while ((e != 0xFF) && (e < 20) && (most-- > 0) && (el < (s32) sizeof(ears) - 32)) {
                if (sSfxBanks[bank][e].state >= 3) {
                    el += snprintf(ears + el, sizeof(ears) - el, " %08X@%.0f", sSfxBanks[bank][e].sfxId, sSfxBanks[bank][e].distance);
                }
                e = sSfxBanks[bank][e].next;
            }
        }
        for (i = 0; (i < sInsideCount) && (el < (s32) sizeof(ears) - 24); i++) {
            el += snprintf(ears + el, sizeof(ears) - el, "%s %08X", (i == 0) ? " | inside" : "", sInside[i]);
        }
        sInsideCount = 0;
        CoopTest_File(ears);
    }

    // STARSHIP_COOP_TRACE=1: every 6 updates, the path, how many scenery and sprite objects are loaded, and each
    // player's spot on the track (state/somersault/offset/camera z/camera x)
    if ((CoopTest_Env("STARSHIP_COOP_TRACE") != NULL) && (gGameState == GSTATE_PLAY) && (gPlayer != NULL) &&
        ((sUpdates % 6) == 0)) {
        char tr[320];
        s32 scenery = 0;
        s32 sprites = 0;
        s32 tl;

        for (i = 0; i < ARRAY_COUNT(gScenery); i++) {
            if (gScenery[i].obj.status != OBJ_FREE) {
                scenery++;
            }
        }
        for (i = 0; i < ARRAY_COUNT(gSprites); i++) {
            if (gSprites[i].obj.status != OBJ_FREE) {
                sprites++;
            }
        }
        tl = snprintf(tr, sizeof(tr), "tr path=%.0f vel=%.1f eng=%d sc=%d sp=%d", gPathProgress, gPathVelZ,
                      Coop_SeparatePace(), scenery, sprites);
        for (i = 0; (i < gCamCount) && (tl < (s32) sizeof(tr) - 48); i++) {
            tl += snprintf(tr + tl, sizeof(tr) - tl, " P%d:%d/%d/%.0f/%.0f/%.0f", i + 1, gPlayer[i].state,
                           gPlayer[i].somersault, Coop_TrackOffset(i), gPlayer[i].cam.eye.z, gPlayer[i].cam.eye.x);
        }
        CoopTest_File(tr);
    }

    if (now - sLastLog >= 5.0) {
        char line[768];
        s32 len;
        s32 actors = 0;

        for (i = 0; i < ARRAY_COUNT(gActors); i++) {
            if (gActors[i].obj.status != OBJ_FREE) {
                actors++;
            }
        }
        len = snprintf(line, sizeof(line), "t=%.0f ups=%.1f state=%d level=%d play=%d boss=%d path=%.0f load=%d actors=%d",
                       now - sStart, sUpdates / (now - sLastLog), gGameState, gCurrentLevel, gPlayState, gBossActive,
                       gPathProgress, gObjectLoadIndex, actors);
        if (gBosses[0].obj.status != OBJ_FREE) {
            len += snprintf(line + len, sizeof(line) - len, " | boss %d health %d state %d", gBosses[0].obj.id,
                            gBosses[0].health, gBosses[0].state);
        }
        if ((gGameState == GSTATE_PLAY) && (gPlayer != NULL)) {
            for (i = 0; (i < gCamCount) && (len < (s32) sizeof(line) - 80); i++) {
                len += snprintf(line + len, sizeof(line) - len,
                                " | P%d st=%d hid=%d sh=%d las=%d bmb=%d z=%.0f y=%.0f off=%.0f", i + 1,
                                gPlayer[i].state, (i > 0) ? gCoopHidden[i] : 0, gPlayer[i].shields, gLaserStrength[i],
                                gBombCount[i], gPlayer[i].pos.z, gPlayer[i].pos.y, Coop_TrackOffset(i));
            }
            len += snprintf(line + len, sizeof(line) - len, " | team %d %d %d hits %d", gTeamShields[1],
                            gTeamShields[2], gTeamShields[3], gHitCount);
        }
        LUSLOG_INFO("[cooptest] %s", line);
        CoopTest_File(line);
        sLastLog = now;
        sUpdates = 0;
    }

    // STARSHIP_COOP_TOMAP=<seconds>: go back to the world map the way the pause menu's Retry does (once)
    {
        static bool sToMapDone = false;
        const char* toMap = CoopTest_Env("STARSHIP_COOP_TOMAP");

        if (!sToMapDone && (toMap != NULL) && gCoopMode && (gGameState == GSTATE_PLAY) &&
            (gPlayState == PLAY_UPDATE) && (now - sStart >= atof(toMap))) {
            sToMapDone = true;
            LUSLOG_INFO("[cooptest] %s", "back to the map (as pause > Retry)");
            Coop_ReturnToMap();
        }
    }

    // STARSHIP_COOP_TEST_ONE_LEVEL=1 (the test starts on the title screen, and leaves it at once)
    if ((CoopTest_Env("STARSHIP_COOP_TEST_ONE_LEVEL") != NULL) && (CoopTest_Env("STARSHIP_COOP_AUTOTEST") != NULL)) {
        if ((sSteps == 0) && (gGameState == GSTATE_PLAY)) {
            sLevel = gCurrentLevel;
        }
        if ((sSteps > 0) || (gGameState == GSTATE_PLAY)) {
            sSteps++;
        }
        // (Area 6 leads straight to Venom)
        if ((sSteps > 1) && ((gGameState != GSTATE_PLAY) || (gCurrentLevel != sLevel))) {
            char over[80];

            snprintf(over, sizeof(over), "DONE: the level was over after %d steps, %.0f s", sSteps, now - sStart);
            LUSLOG_INFO("[cooptest] %s", over);
            CoopTest_File(over);
            sIsOver = true;
            GameEngine_Quit();
            return;
        }
    }

    if ((sLimit > 0) && (now - sStart >= sLimit)) {
        LUSLOG_INFO("[cooptest] DONE after %d s", sLimit);
        CoopTest_File("DONE");
#if defined(__ANDROID__) || defined(VR_OPENGL)
        // @quest: (an app has to end properly, or Android takes it for a crash)
        sIsOver = true;
        GameEngine_Quit();
#else
        fflush(NULL);
        _Exit(0);
#endif
    }
}
