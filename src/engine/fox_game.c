#include "prevent_bss_reordering.h"
#include "global.h"
#include "sf64dma.h"
#include "assets/ast_logo.h"
#include "assets/ast_common.h"
#include "mods.h"
#include "port/interpolation/FrameInterpolation.h"
#include "port/hooks/list/EngineEvent.h"
#include "port/mods/PortEnhancements.h"
#include <stdlib.h>

f32 gNextVsViewScale;
f32 gVsViewScale;
s32 gPlayerInactive[4];
s32 gVsMenuSelection;
u8 gShowHud;
u16 gNextLevelPhase;
u16 gNextLevel;
u16 gNextGameState;
u16 gLastGameState;
u16 gBgColor;
u8 gBlurAlpha;
u8 gGameStandby;
f32 gFovY;
f32 gProjectNear;
f32 gProjectFar;

bool gShowReticles[4] = { true, true, true, true };
bool D_game_800D2870 = false;
s32 sVsCameraULx[] = { 0, SCREEN_WIDTH / 2, 0, SCREEN_WIDTH / 2 };
s32 sVsCameraLRx[] = { SCREEN_WIDTH / 2 - 1, SCREEN_WIDTH - 1, SCREEN_WIDTH / 2 - 1, SCREEN_WIDTH - 1 };
s32 sVsCameraULy[] = { 0, 0, SCREEN_HEIGHT / 2, SCREEN_HEIGHT / 2 };
s32 sVsCameraLRy[] = { SCREEN_HEIGHT / 2 - 1, SCREEN_HEIGHT / 2 - 1, SCREEN_HEIGHT - 1, SCREEN_HEIGHT - 1 };
s32 sLevelSceneIds[] = {
    /* LEVEL_CORNERIA */ SCENE_CORNERIA,
    /* LEVEL_METEO */ SCENE_METEO,
    /* LEVEL_SECTOR_X */ SCENE_SECTOR_X,
    /* LEVEL_AREA_6 */ SCENE_AREA_6,
    /* LEVEL_UNK_4 */ SCENE_UNK_4,
    /* LEVEL_SECTOR_Y */ SCENE_SECTOR_Y,
    /* LEVEL_VENOM_1 */ SCENE_VENOM_1,
    /* LEVEL_SOLAR */ SCENE_SOLAR,
    /* LEVEL_ZONESS */ SCENE_ZONESS,
    /* LEVEL_VENOM_ANDROSS */ SCENE_VENOM_ANDROSS,
    /* LEVEL_TRAINING */ SCENE_TRAINING,
    /* LEVEL_MACBETH */ SCENE_MACBETH,
    /* LEVEL_TITANIA */ SCENE_TITANIA,
    /* LEVEL_AQUAS */ SCENE_AQUAS,
    /* LEVEL_FORTUNA */ SCENE_FORTUNA,
    /* LEVEL_UNK_15 */ SCENE_TITLE,
    /* LEVEL_KATINA */ SCENE_KATINA,
    /* LEVEL_BOLSE */ SCENE_BOLSE,
    /* LEVEL_SECTOR_Z */ SCENE_SECTOR_Z,
    /* LEVEL_VENOM_2 */ SCENE_VENOM_2,
    /* LEVEL_VERSUS */ SCENE_VERSUS,
};

void Game_Initialize(void) {
    Memory_FreeAll();
    Rand_Init();
    Rand_SetSeed(1, 29000, 9876);
    gGameState = GSTATE_BOOT;
#ifdef MODS_BOOT_STATE
    gNextGameState = GSTATE_INIT;
    if (Save_Read() != 0) {
#ifdef AVOID_UB
        gSaveFile.save = gDefaultSave;
        gSaveFile.backup = gDefaultSave;
#else
        gSaveFile = *((SaveFile*) &gDefaultSave);
#endif
        Save_Write();
    }
#endif
    gNextGameStateTimer = 0;
    gBgColor = 0;
    gBlurAlpha = 255;
    gFovY = 45.0f;
    gProjectNear = 10.0f;
    gProjectFar = 12800.0f;
    gNextVsViewScale = gVsViewScale = 0.0f;
    gSceneId = SCENE_LOGO;
    gSceneSetup = 0;
    Load_InitDmaAndMsg();
    gGameStandby = true;
}

void Game_SetGameState(void) {
    gVsViewScale = gNextVsViewScale;

    if (gNextGameState == GSTATE_NONE) {
        return;
    }

    switch (gNextGameState) {
        case GSTATE_PLAY:
            gCurrentLevel = gNextLevel;
            Play_Setup();
            gPlayState = PLAY_STANDBY;
            gLevelPhase = gNextLevelPhase;
            gNextLevelPhase = 0;
            if ((gLevelPhase != 0) && (gCurrentLevel != LEVEL_VENOM_ANDROSS)) {
                D_ctx_8017782C = false;
            }
            break;
        case GSTATE_MAP:
            gMapState = 0;
            break;
        case GSTATE_GAME_OVER:
            D_ctx_80177868 = 0;
            break;
    }
    Memory_FreeAll();
    Play_ClearObjectData();
    gGameState = gNextGameState;
    gNextGameStateTimer = 3;
    gAllRangeCheckpoint = 0;
    gNextGameState = GSTATE_NONE;
    gSceneSetup = 0;
    gFillScreenColor = gBgColor = 0;
    gPathProgress = 0.0f;
    if ((gCurrentLevel == LEVEL_VENOM_2) && (gLevelPhase == 2)) {
        gFillScreenColor = gBgColor = 0xFFFF; // 248, 248, 248
        gFillScreenRed = gFillScreenGreen = gFillScreenBlue = 255;
    } else {
        gFillScreenRed = gFillScreenGreen = gFillScreenBlue = 0;
        Audio_FadeOutAll(1);
    }
    gFillScreenAlpha = 255;
    gPlayerGlareAlphas[0] = 0;
    gRadioState = 0;
    gStarfieldRoll = 0.0f;
    gBlurAlpha = 255;
    gDrawMode = DRAW_NONE;
    Audio_ClearVoice();
    Audio_SetEnvSfxReverb(0);
}

bool Game_ChangeScene(void) {
    static u8 sHoldTimer = 0;
    static u8 sSceneSelect = SCENE_LOGO;
    static u8 sCurrentSceneId = SCENE_LOGO;
    static u8 sCurrentSetup = SCENE_LOGO;

    if (gSceneId != sCurrentSceneId) {
        sHoldTimer = 2;
        sCurrentSceneId = gSceneId;
    }
    if (sHoldTimer == 0) {
        sSceneSelect = sCurrentSceneId;
        sCurrentSetup = gSceneSetup;
    }
    Load_SceneSetup(sSceneSelect, sCurrentSetup);

    if (sHoldTimer) {
        sHoldTimer--;
        return true;
    }
    return false;
}

#define LEFT_MARGIN OTRGetRectDimensionFromLeftEdge(SCREEN_MARGIN)
#define RIGHT_MARGIN OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH - SCREEN_MARGIN)

void Game_InitMasterDL(Gfx** dList) {
    gSPDisplayList((*dList)++, gRcpInitDL);
    gDPSetScissor((*dList)++, G_SC_NON_INTERLACE, SCREEN_MARGIN, SCREEN_MARGIN, SCREEN_WIDTH - SCREEN_MARGIN,
                  SCREEN_HEIGHT - SCREEN_MARGIN);
    gDPSetDepthImage((*dList)++, &gZBuffer);
    gDPSetColorImage((*dList)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, RIGHT_MARGIN, &gZBuffer);
    gDPSetFillColor((*dList)++, FILL_COLOR(GPACK_ZDZ(G_MAXFBZ, 0)));
    gDPFillWideRectangle((*dList)++, LEFT_MARGIN, SCREEN_MARGIN, RIGHT_MARGIN, SCREEN_HEIGHT - SCREEN_MARGIN);
    gDPSetColorImage((*dList)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, RIGHT_MARGIN, gFrameBuffer);

    if (gBlurAlpha < 255) {
        gDPPipeSync((*dList)++);
        gDPSetCycleType((*dList)++, G_CYC_1CYCLE);
        gDPSetCombineMode((*dList)++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
        gDPSetRenderMode((*dList)++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
        gDPSetPrimColor((*dList)++, 0x00, 0x00, RGBA16_RED(gBgColor) * 8, RGBA16_GRN(gBgColor) * 8,
                        RGBA16_BLU(gBgColor) * 8, gBlurAlpha);
    } else {
        gDPSetFillColor((*dList)++, FILL_COLOR(gBgColor | 1));
    }
    gDPFillWideRectangle((*dList)++, LEFT_MARGIN, SCREEN_MARGIN, RIGHT_MARGIN, SCREEN_HEIGHT - SCREEN_MARGIN);
    gDPPipeSync((*dList)++);
    gDPSetColorDither((*dList)++, G_CD_MAGICSQ);
}

void Game_InitStandbyDL(Gfx** dList) {
    gSPDisplayList((*dList)++, gRcpInitDL);
    gDPSetScissor((*dList)++, G_SC_NON_INTERLACE, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT * 3);
    gDPSetFillColor((*dList)++, FILL_COLOR(0x0001));
    gDPSetColorImage((*dList)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, RIGHT_MARGIN, gFrameBuffers[0].data);
    gDPFillWideRectangle((*dList)++, OTRGetDimensionFromLeftEdge(0), 0, OTRGetRectDimensionFromRightEdge(0),
                         SCREEN_HEIGHT * 3 - 1);
    gDPPipeSync((*dList)++);
    gDPSetColorDither((*dList)++, G_CD_MAGICSQ);
}

void Game_InitFullViewport(void) {
    gViewport->vp.vscale[0] = gViewport->vp.vtrans[0] = SCREEN_WIDTH * 2;
    gViewport->vp.vscale[1] = gViewport->vp.vtrans[1] = SCREEN_HEIGHT * 2;
    gViewport->vp.vscale[2] = gViewport->vp.vtrans[2] = G_MAXZ / 2;
    gViewport->vp.vscale[3] = gViewport->vp.vtrans[3] = 0;
}

void Game_InitViewport(Gfx** dList, u8 camCount, u8 camIndex) {
    switch (camCount) {
        case 4:
            switch (camIndex) {
                case 0:
                    gViewport->vp.vscale[0] = SCREEN_WIDTH * (gVsViewScale - 1.0f) * 2;
                    gViewport->vp.vscale[1] = SCREEN_HEIGHT * (gVsViewScale - 1.0f) * 2;
                    gViewport->vp.vscale[2] = G_MAXZ / 2;
                    gViewport->vp.vscale[3] = 0;
                    gViewport->vp.vtrans[0] = SCREEN_WIDTH * (2.0f - gVsViewScale) * 2;
                    gViewport->vp.vtrans[1] = SCREEN_HEIGHT * (2.0f - gVsViewScale) * 2;
                    gViewport->vp.vtrans[2] = G_MAXZ / 2;
                    gViewport->vp.vtrans[3] = 0;
                    gDPSetScissor((*dList)++, G_SC_NON_INTERLACE, SCREEN_MARGIN, SCREEN_MARGIN, SCREEN_WIDTH / 2,
                                  SCREEN_HEIGHT / 2);
                    break;
                case 1:
                    gViewport->vp.vscale[0] = SCREEN_WIDTH * (gVsViewScale - 1.0f) * 2;
                    gViewport->vp.vscale[1] = SCREEN_HEIGHT * (gVsViewScale - 1.0f) * 2;
                    gViewport->vp.vscale[2] = G_MAXZ / 2;
                    gViewport->vp.vscale[3] = 0;
                    gViewport->vp.vtrans[0] = SCREEN_WIDTH * gVsViewScale * 2;
                    gViewport->vp.vtrans[1] = SCREEN_HEIGHT * (2.0f - gVsViewScale) * 2;
                    gViewport->vp.vtrans[2] = G_MAXZ / 2;
                    gViewport->vp.vtrans[3] = 0;
                    gDPSetScissor((*dList)++, G_SC_NON_INTERLACE, SCREEN_WIDTH / 2, SCREEN_MARGIN,
                                  SCREEN_WIDTH - SCREEN_MARGIN, SCREEN_HEIGHT / 2);
                    break;
                case 2:
                    gViewport->vp.vscale[0] = SCREEN_WIDTH * (gVsViewScale - 1.0f) * 2;
                    gViewport->vp.vscale[1] = SCREEN_HEIGHT * (gVsViewScale - 1.0f) * 2;
                    gViewport->vp.vscale[2] = G_MAXZ / 2;
                    gViewport->vp.vscale[3] = 0;
                    gViewport->vp.vtrans[0] = SCREEN_WIDTH * (2.0f - gVsViewScale) * 2;
                    gViewport->vp.vtrans[1] = SCREEN_HEIGHT * gVsViewScale * 2;
                    gViewport->vp.vtrans[2] = G_MAXZ / 2;
                    gViewport->vp.vtrans[3] = 0;
                    gDPSetScissor((*dList)++, G_SC_NON_INTERLACE, SCREEN_MARGIN, SCREEN_HEIGHT / 2, SCREEN_WIDTH / 2,
                                  SCREEN_HEIGHT - SCREEN_MARGIN);
                    break;
                case 3:
                    gViewport->vp.vscale[0] = SCREEN_WIDTH * (gVsViewScale - 1.0f) * 2;
                    gViewport->vp.vscale[1] = SCREEN_HEIGHT * (gVsViewScale - 1.0f) * 2;
                    gViewport->vp.vscale[2] = G_MAXZ / 2;
                    gViewport->vp.vscale[3] = 0;
                    gViewport->vp.vtrans[0] = SCREEN_WIDTH * gVsViewScale * 2;
                    gViewport->vp.vtrans[1] = SCREEN_HEIGHT * gVsViewScale * 2;
                    gViewport->vp.vtrans[2] = G_MAXZ / 2;
                    gViewport->vp.vtrans[3] = 0;
                    gDPSetScissor((*dList)++, G_SC_NON_INTERLACE, SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2,
                                  SCREEN_WIDTH - SCREEN_MARGIN, SCREEN_HEIGHT - SCREEN_MARGIN);
                    break;
                default:
                    Game_InitFullViewport();
                    break;
            }
            break;
        case 1:
        default:
            Game_InitFullViewport();
            break;
    }
    gSPViewport((*dList)++, gViewport++);
}

static void Versus_BackToScene(void);

void Game_Draw(s32 playerNum) {
    FrameInterpolation_StartRecord();
    switch (gDrawMode) {
        case DRAW_NONE:
            break;
        case DRAW_TITLE:
            Stereo_Mark(STEREO_SKY); // @coop: stereo 3D: behind the menus and planets, the stars are far away
            Background_DrawStarfield();
            Stereo_Mark(STEREO_FLAT);
            OvlMenu_CallFunction(OVLCALL_TITLE_DRAW, NULL);
            break;
        case DRAW_OPTION:
            Stereo_Mark(STEREO_SKY);
            Background_DrawStarfield();
            Stereo_Mark(STEREO_FLAT);
            OvlMenu_CallFunction(OVLCALL_OPTION_DRAW, NULL);
            break;
        case DRAW_MAP:
            Stereo_Mark(STEREO_SKY);
            Background_DrawStarfield();
            Stereo_Mark(STEREO_FLAT);
            OvlMenu_CallFunction(OVLCALL_MAP_DRAW, NULL);
            break;
        case DRAW_PLAY:
            gPlayerNum = playerNum;
            Display_Update();
            break;
        case DRAW_UNK_MAP: // likely game over
            Background_DrawStarfield();
            OvlMenu_CallFunction(OVLCALL_UNKMAP_DRAW, NULL);
            break;
        case DRAW_UNK_VS:
            func_versus_800C2190();
            break;
        case DRAW_UNK_7:
            gPlayerNum = playerNum;
            func_pause_800A3CA0();
            break;
        case DRAW_ENDING:
            Stereo_Mark(STEREO_SKY);
            Background_DrawStarfield();
            gPlayerNum = playerNum;
            Ending_Draw();
            break;
    }
    Versus_BackToScene();
    FrameInterpolation_StopRecord();
}

void Game_SetScene(void) {
    switch (gGameState) {
        case GSTATE_INIT:
            gSceneId = SCENE_TITLE;
            gSceneSetup = 0;
            break;
        case GSTATE_TITLE:
            gSceneId = SCENE_TITLE;
            gSceneSetup = 0;
            break;
        case GSTATE_MENU:
            gSceneId = SCENE_MENU;
            gSceneSetup = 0;
            break;
        case GSTATE_MAP:
            gSceneId = SCENE_MAP;
            gSceneSetup = 0;
            return;
        case GSTATE_VS_INIT:
            gSceneId = SCENE_VERSUS;
            break;
        case GSTATE_PLAY:
            gSceneId = sLevelSceneIds[gCurrentLevel];
            break;
        case GSTATE_GAME_OVER:
            gSceneId = SCENE_GAME_OVER;
            gSceneSetup = 0;
            break;
        case GSTATE_ENDING:
            gSceneId = SCENE_CREDITS;
            break;
    }
}

// @coop: split-screen co-op. Each player's view is drawn into its own off-screen 4:3 frame, exactly as a
// single-player frame would be (backgrounds, water, effects and HUD included), then the two frames are shown side
// by side, letterboxed to keep 4:3.
extern int gfx_create_framebuffer(uint32_t width, uint32_t height, uint32_t native_width, uint32_t native_height,
                                  uint8_t resize);
extern float GameEngine_GetAspectRatio(void);
extern bool gCoopNoInterpolation;
void HUD_CoopPlayer_Draw(s32 n);
void HUD_CoopPaused_Draw(void);
void HUD_RadioDamage_DrawShared(void);
void CoopTest_StartLevel(void);
void CoopTest_Monitor(void);

#define COOP_MAX_VIEWS 4
static s32 sCoopFb[COOP_MAX_VIEWS] = { -1, -1, -1, -1 };

// @lan: they are the renderer's, which never gives one back. So they stay when the game goes back to its beginning
// (GameState_GoBack, SaveState.cpp)
s32* Coop_ViewFrames(void) {
    return sCoopFb;
}
// The view being drawn is shown in a window of its own (it gets the final post effects itself)
static bool sCoopViewOwnWindow = false;
// A 3D scene got its post effects this frame (otherwise the screen gets the menu-screen ones)
static bool sPfxSceneMarked = false;
// Which player's view is being drawn (0 without split screen)
static s32 sPfxSlot = 0;
extern void gfx_postfx_set_view(int slot, float nearZ, float farZ, float fovY, const float* sun, int count,
                                const float* lights, const float* ground);

// The flat ground drawn in this view and its height (see Background_GroundDepth): it has no depth, so the lights
// are told where it is
static bool sPfxGround = false;
static f32 sPfxGroundY = 0.0f;

void Pfx_GroundDrawn(f32 y) {
    sPfxGround = true;
    sPfxGroundY = y;
}

// Light kinds the renderer knows (colour, brightness and reach are set in the Post Effects menu)
typedef enum {
    PFX_LIGHT_LASER,
    PFX_LIGHT_BOMB,
    PFX_LIGHT_BLAST,
    PFX_LIGHT_ENEMY,
    PFX_LIGHT_EXPLOSION,
    PFX_LIGHT_BOOSTER,
    PFX_LIGHT_RING,
    PFX_LIGHT_BOSS,
    PFX_LIGHT_CHARGE,      // a charge shot on its way
    PFX_LIGHT_CHARGE_BURST // a charge shot bursting
} PfxLightKind;
#define PFX_MAX_LIGHTS 32
#define PFX_LIGHT_FLOATS 9 // view-space x, y, z, kind, size (scales reach), fade (scales brightness), r, g, b (r < 0:
                           // the kind's colour from the menu)
extern bool Coop_ShotColor(s32 player, u8* r, u8* g, u8* b);

typedef struct {
    Vec3f eye, right, up, fwd;
} PfxCamera;

static Vec3f Pfx_ToView(PfxCamera* cam, f32 x, f32 y, f32 z) {
    Vec3f v = { x - cam->eye.x, y - cam->eye.y, z - cam->eye.z };
    Vec3f out;
    out.x = v.x * cam->right.x + v.y * cam->right.y + v.z * cam->right.z;
    out.y = v.x * cam->up.x + v.y * cam->up.y + v.z * cam->up.z;
    out.z = v.x * cam->fwd.x + v.y * cam->fwd.y + v.z * cam->fwd.z;
    return out;
}

static void Pfx_Normalize(Vec3f* v) {
    f32 len = sqrtf(SQ(v->x) + SQ(v->y) + SQ(v->z));
    if (len > 0.0001f) {
        v->x /= len;
        v->y /= len;
        v->z /= len;
    }
}

// A light this frame: where (world), what kind, its size and brightness, its colour (r < 0: the kind's colour
// from the menu), and which shot or effect it belongs to (key)
typedef struct {
    s32 key;
    f32 x, y, z;
    s32 kind;
    f32 size, fade;
    f32 r, g, b;
    f32 life; // fades in when it appears, out after its shot or blast is gone
    f32 outTime; // seconds to fade out once gone (0: the Fade time setting)
    bool seen;
} PfxSource;

// Lights remembered from earlier frames, per player's view, so they can fade out
static PfxSource sPfxFades[4][PFX_MAX_LIGHTS];
static s32 sPfxFadeCount[4];

static void Pfx_Push(PfxSource* cur, s32* n, s32 key, f32 x, f32 y, f32 z, s32 kind, f32 size, f32 fade, f32 r, f32 g,
                     f32 b) {
    PfxSource* l;

    if (*n >= PFX_MAX_LIGHTS) {
        return;
    }
    l = &cur[(*n)++];
    l->key = key;
    l->x = x;
    l->y = y;
    l->z = z;
    l->kind = kind;
    l->size = size;
    l->fade = fade;
    l->r = r;
    l->g = g;
    l->b = b;
    l->life = 0.0f;
    l->outTime = 0.0f;
    l->seen = true;
}

// The boss explosion's colours, read from its own texture (the one scrolling over the spheres): the bright texels
// (the white-hot band), all of them (the fireball), and the dark ones (the embers). Each is the colour only, at full
// strength; how bright the light is comes from the explosion and the menu
static f32 sPfxBossCol[3][3] = { { 1.0f, 0.95f, 0.85f }, { 1.0f, 0.6f, 0.35f }, { 0.8f, 0.25f, 0.12f } };

static void Pfx_BossColours(void) {
    static bool sDone = false;
    const u8* tex;
    f32 sum[3][4] = { 0 };
    f32 maxL = 0.0f;
    s32 k;
    s32 pass;

    if (sDone) {
        return;
    }
    sDone = true;
    tex = (const u8*) LOAD_ASSET(D_10190C0); // RGBA16 (5-5-5-1, big-endian), 16 x 32
    if (tex == NULL) {
        return;
    }
    for (pass = 0; pass < 2; pass++) {
        for (k = 0; k < 16 * 32; k++) {
            u16 px = (tex[k * 2] << 8) | tex[k * 2 + 1];
            f32 r = ((px >> 11) & 31) / 31.0f;
            f32 g = ((px >> 6) & 31) / 31.0f;
            f32 b = ((px >> 1) & 31) / 31.0f;
            f32 l = 0.299f * r + 0.587f * g + 0.114f * b;

            if (pass == 0) {
                maxL = MAX(maxL, l);
                continue;
            }
            if (l >= maxL * 0.75f) {
                sum[0][0] += r, sum[0][1] += g, sum[0][2] += b, sum[0][3] += 1.0f;
            }
            sum[1][0] += r, sum[1][1] += g, sum[1][2] += b, sum[1][3] += 1.0f;
            if ((l < maxL * 0.45f) && (l > 0.04f)) {
                sum[2][0] += r, sum[2][1] += g, sum[2][2] += b, sum[2][3] += 1.0f;
            }
        }
    }
    for (k = 0; k < 3; k++) {
        f32 top;
        if (sum[k][3] < 1.0f) {
            continue;
        }
        top = MAX(sum[k][0], MAX(sum[k][1], sum[k][2]));
        if (top > 0.0001f) {
            sPfxBossCol[k][0] = sum[k][0] / top;
            sPfxBossCol[k][1] = sum[k][1] / top;
            sPfxBossCol[k][2] = sum[k][2] / top;
        }
    }
    LUSLOG_INFO("[pfx] boss explosion colours from its texture: hot %.2f %.2f %.2f, fire %.2f %.2f %.2f, embers "
                "%.2f %.2f %.2f",
                sPfxBossCol[0][0], sPfxBossCol[0][1], sPfxBossCol[0][2], sPfxBossCol[1][0], sPfxBossCol[1][1],
                sPfxBossCol[1][2], sPfxBossCol[2][0], sPfxBossCol[2][1], sPfxBossCol[2][2]);
}

// A boss's big death explosion (the expanding spheres). Everything follows the spheres themselves: they burst for 50
// frames (timer_50, fully solid), grow to full size (scale2 -> scale1), then fade over about 100 frames (unk_44 200 ->
// 0), about 5 seconds in all at 30 frames a second. The colours come from the spheres' texture (see above):
// - the core: tight around the spheres; blinding while they burst, then as strong as they are solid, cooling from the
//   hot colour through the fire colour to the embers. It keeps glowing as embers until the spheres are gone, then
//   fades out (Boss explosion fade)
// - the shockwave: a wide light reaching out over the ground as the spheres grow, gone when they're fully grown
// - three fireballs: smaller flickering lights circling the spheres while they're visible
static void Pfx_BossExplosion(PfxSource* cur, s32* n, s32 i, Effect* effect, f32 x, f32 y, f32 z) {
    f32 grow = (effect->scale1 > 0.0f) ? CLAMP(effect->scale2 / effect->scale1, 0.0f, 1.0f) : 1.0f;
    f32 alpha = CLAMP(effect->unk_44 / 200.0f, 0.0f, 1.0f); // how solid the spheres are
    f32 burst = CLAMP(effect->timer_50 / 50.0f, 0.0f, 1.0f); // 1 -> 0 while they burst
    f32 cool = (effect->timer_50 > 0) ? (1.0f - burst) * 0.5f : 0.5f + (1.0f - alpha) * 0.5f; // 0 hot, 1 embers
    f32 t = gGameFrameCount + i * 13.0f;
    f32 flicker = 1.0f + 0.12f * sinf(t * 1.7f) + 0.08f * sinf(t * 4.3f + 1.0f);
    f32 flash = 1.0f + 1.2f * burst; // blinding while the spheres burst
    f32 radius = 10.0f * MAX(effect->scale2, 1.0f); // about the spheres' size
    f32 r, g, b;
    f32 u;
    const f32* c0;
    const f32* c1;
    s32 k;
    s32 before;

    Pfx_BossColours();
    // Hot -> fire -> embers
    if (cool < 0.5f) {
        c0 = sPfxBossCol[0];
        c1 = sPfxBossCol[1];
        u = cool * 2.0f;
    } else {
        c0 = sPfxBossCol[1];
        c1 = sPfxBossCol[2];
        u = (cool - 0.5f) * 2.0f;
    }
    r = c0[0] + (c1[0] - c0[0]) * u;
    g = c0[1] + (c1[1] - c0[1]) * u;
    b = c0[2] + (c1[2] - c0[2]) * u;

    // The core
    before = *n;
    Pfx_Push(cur, n, 2000 + i, x, y, z, PFX_LIGHT_BOSS, 0.25f + 0.35f * grow,
             MIN(2.5f, MAX(alpha, 0.55f) * flash * flicker), r, g, b);
    if (*n > before) {
        cur[*n - 1].outTime = CVarGetFloat("gPfxLBossFade", 4.0f);
    }
    // The shockwave
    if (grow < 0.98f) {
        Pfx_Push(cur, n, 6000 + i * 4, x, y, z, PFX_LIGHT_BOSS, 0.3f + 1.2f * grow,
                 (1.6f * (1.0f - grow) + 0.2f) * alpha, r, g, b);
    }
    // The fireballs
    for (k = 0; k < 3; k++) {
        f32 a = t * (0.05f + 0.03f * k) + k * 2.094f;
        f32 fx = x + cosf(a) * radius;
        f32 fy = y + sinf(a * 1.3f + k) * radius * 0.6f;
        f32 fz = z + sinf(a) * radius;
        f32 ff = (0.7f + 0.3f * sinf(t * (2.1f + k) + k)) * alpha * MIN(1.0f, grow * 2.0f);

        Pfx_Push(cur, n, 6000 + i * 4 + 1 + k, fx, fy, fz, PFX_LIGHT_BOSS, 0.12f, MIN(2.5f, ff * 1.8f),
                 sPfxBossCol[1][0], sPfxBossCol[1][1], sPfxBossCol[1][2]);
    }
}

// Merges this frame's lights into the remembered ones (fading new ones in and gone ones out), then writes them in
// view space for the renderer. Returns how many
static s32 Pfx_UpdateFades(s32 slot, PfxSource* cur, s32 n, PfxCamera* cam, f32* lights) {
    PfxSource* list = sPfxFades[slot & 3];
    s32* count = &sPfxFadeCount[slot & 3];
    // Seconds to fade out (Post Effects menu); fading in takes a third of that. The scene is built 30 times a second
    f32 fadeTime = CVarGetFloat("gPfxLightFade", 0.3f);
    f32 outStep = (fadeTime > 0.01f) ? 1.0f / (fadeTime * 30.0f) : 1.0f;
    f32 inStep = MIN(1.0f, outStep * 3.0f);
    s32 i;
    s32 j;
    s32 out = 0;

    for (i = 0; i < *count; i++) {
        list[i].seen = false;
    }
    for (j = 0; j < n; j++) {
        PfxSource* found = NULL;
        for (i = 0; i < *count; i++) {
            if (list[i].key == cur[j].key) {
                found = &list[i];
                break;
            }
        }
        if (found == NULL) {
            if (*count < PFX_MAX_LIGHTS) {
                found = &list[(*count)++];
            } else {
                // Full: replace the faintest
                found = &list[0];
                for (i = 1; i < *count; i++) {
                    if (list[i].life < found->life) {
                        found = &list[i];
                    }
                }
            }
            *found = cur[j];
            found->life = 0.0f;
        } else {
            f32 life = found->life;
            *found = cur[j];
            found->life = life;
        }
        found->life = MIN(1.0f, found->life + inStep);
        found->seen = true;
    }
    // Gone ones fade out where they were last seen
    for (i = 0; i < *count;) {
        if (!list[i].seen) {
            f32 t = list[i].outTime;
            list[i].life -= (t > 0.01f) ? 1.0f / (t * 30.0f) : outStep;
            if (list[i].life <= 0.0f) {
                list[i] = list[--(*count)];
                continue;
            }
        }
        i++;
    }
    for (i = 0; i < *count; i++) {
        PfxSource* l = &list[i];
        Vec3f lv = Pfx_ToView(cam, l->x, l->y, l->z);
        f32* o;

        // Lights a little behind the camera still light what's in front
        if ((lv.z < -300.0f) || (lv.z > gProjectFar)) {
            continue;
        }
        o = &lights[out * PFX_LIGHT_FLOATS];
        o[0] = lv.x;
        o[1] = lv.y;
        o[2] = lv.z;
        o[3] = l->kind;
        o[4] = l->size;
        o[5] = l->fade * l->life;
        o[6] = l->r;
        o[7] = l->g;
        o[8] = l->b;
        out++;
    }
    return out;
}

// Set when the 3D scene of the view being drawn already had its post effects (see Pfx_MarkSceneEarly)
static bool sPfxViewDone;
static void Pfx_MarkScene(void);

// Versus mode has four views in one picture, and the post effects work on a picture as a whole: after the first view they would only reach
// that quarter. So they come when all four scenes are drawn, and what each view shows on top of its scene (reticles, radar, shields) is set
// aside until then
static Gfx sVsOnTopDisp[2][4][0x1000];
static bool sVsOnTop[4];
static Gfx* sVsSceneDisp = NULL; // the list with the scenes, while something is set aside

static void Versus_SetAside(void) {
    // (only when Game_Update will draw it, later in this frame)
    if (CVarGetInteger("gPostFx", 0) && (gCamCount == 4) && (gGameState == GSTATE_PLAY) && (gDrawMode == DRAW_PLAY) &&
        (sVsSceneDisp == NULL)) {
        sVsSceneDisp = gMasterDisp;
        gMasterDisp = sVsOnTopDisp[gSysFrameCount % 2][gPlayerNum];
        sVsOnTop[gPlayerNum] = true;
    }
}

static void Versus_BackToScene(void) {
    if (sVsSceneDisp != NULL) {
        gSPEndDisplayList(gMasterDisp++);
        gMasterDisp = sVsSceneDisp;
        sVsSceneDisp = NULL;
    }
}

static void Versus_DrawOnTop(void) {
    s32 view;

    for (view = 0; view < 4; view++) {
        if (sVsOnTop[view]) {
            sVsOnTop[view] = false;
            Game_InitViewport(&gMasterDisp, gCamCount, view);
            Lib_InitPerspective(&gMasterDisp);
            gSPDisplayList(gMasterDisp++, sVsOnTopDisp[gSysFrameCount % 2][view]);
        }
    }
}

// Called from Display_Update once the world is drawn but before the reticles, lock-on markers and bonus text, so
// post effects (bloom, grading, AO...) don't touch those
void Pfx_MarkSceneEarly(void) {
    if (gVersusMode) {
        Versus_SetAside();
        return;
    }
    if (!sPfxViewDone && ((gGameState == GSTATE_PLAY) || (gGameState == GSTATE_ENDING))) {
        Pfx_MarkScene();
        sPfxViewDone = true;
    }
}

// Shots and blasts glow: while they're drawn they don't write depth, so AO and sun shadows neither shade them nor
// let them cast shadows. They still hide behind things
void Pfx_GlowBegin(void) {
    if (CVarGetInteger("gPostFx", 0) && CVarGetInteger("gPfxAO", 0)) {
        gsSPPostFx(gMasterDisp++, 8);
    }
}

void Pfx_GlowEnd(void) {
    if (CVarGetInteger("gPostFx", 0) && CVarGetInteger("gPfxAO", 0)) {
        gsSPPostFx(gMasterDisp++, 9);
    }
}

// Selective bloom: each surface's share of the bloom (Post Effects > Bloom > Bloom per material). Only while the
// scene's post effects will follow, since they read (and reset) the weights the renderer keeps in the alpha channel
static bool Pfx_BloomOn(void) {
    return CVarGetInteger("gPostFx", 0) && CVarGetInteger("gPfxBloom", 0) && CVarGetInteger("gPfxBloomMask", 1);
}

// The 3D scene of this view begins (called from Display_Update, whose end marks the scene for post effects)
void Pfx_BloomBegin(void) {
    if (Pfx_BloomOn() && ((gGameState == GSTATE_PLAY) || (gGameState == GSTATE_ENDING))) {
        gsSPPostFx(gMasterDisp++, 10);
    }
}

// What's drawn next: PFX_BLOOM_AUTO (lit surfaces / unlit glows by themselves), SKY, GROUND, HULL or GLOW
void Pfx_BloomTag(s32 kind) {
    if (Pfx_BloomOn()) {
        gsSPPostFx(gMasterDisp++, 11);
        (gMasterDisp - 1)->words.w1 = (u32) (kind & 7) << 8;
    }
}

// Stereo 3D (3D menu). Flying, the cockpit view and cutscenes each have their own 3D, as in the VR version
typedef struct {
    const char* strengthVar;
    f32 strength;
    const char* screenVar;
} StereoSet;
static const StereoSet sStereoSets[3] = {
    { "gStereoStrength", 0.4f, "gStereoScreen" },
    { "gStereoCockpitStrength", 0.4f, "gStereoCockpitScreen" },
    { "gStereoCutsceneStrength", 0.25f, "gStereoCutsceneScreen" },
};
#define STEREO_CS_SLOT 4 // (0-3 are the players' views)
static f32 sStereoScreen[5];
static f32 sStereoStrength[5];
static Vec3f sStereoEye[5];
static s32 sStereoSlot;

// 0 flying, 1 inside the cockpit, 2 a cutscene
static s32 Stereo_PlayerSet(Player* player) {
    switch (player->state) {
        case PLAYERSTATE_LEVEL_INTRO:
        case PLAYERSTATE_NEXT:
        case PLAYERSTATE_LEVEL_COMPLETE:
        case PLAYERSTATE_ENTER_WARP_ZONE:
        case PLAYERSTATE_START_360:
            return 2;
        case PLAYERSTATE_ACTIVE:
            return (player->alternateView && (gLevelMode == LEVELMODE_ON_RAILS)) ? 1 : 0;
        default:
            return 0;
    }
}

static void Stereo_Emit(s32 mode, f32 nearness) {
    gsSPPostFx(gMasterDisp++, 12);
    (gMasterDisp - 1)->words.w0 |= (u32) (CLAMP(nearness, 0.0f, 1.0f) * 255.0f) << 8;
    (gMasterDisp - 1)->words.w1 = ((u32) (mode & 3) << 8) | ((u32) sStereoScreen[sStereoSlot] << 16);
}

// A view begins: how strong its 3D is, and how far away the things are that sit exactly at the screen (what the
// view is about, moved by the 3D menu's "Screen distance"). Both ease over when they change, except at a camera cut
static void Stereo_Begin(s32 slot, s32 set, Vec3f* eye, f32 dist) {
    f32 strength = CLAMP(CVarGetFloat(sStereoSets[set].strengthVar, sStereoSets[set].strength), 0.0f, 1.0f);
    f32 screen = CLAMP(dist, 60.0f, 500.0f) * CLAMP(CVarGetFloat(sStereoSets[set].screenVar, 1.0f), 0.2f, 4.0f);
    f32 moved = sqrtf(SQ(eye->x - sStereoEye[slot].x) + SQ(eye->y - sStereoEye[slot].y) +
                      SQ(eye->z - sStereoEye[slot].z));

    if ((sStereoScreen[slot] <= 0.0f) || (moved > 250.0f)) {
        sStereoScreen[slot] = screen;
        sStereoStrength[slot] = strength;
    } else {
        // (quicker towards something near, so it doesn't jump out of the screen meanwhile)
        sStereoScreen[slot] += (screen - sStereoScreen[slot]) * ((screen < sStereoScreen[slot]) ? 0.2f : 0.08f);
        sStereoStrength[slot] += (strength - sStereoStrength[slot]) * 0.08f;
    }
    sStereoEye[slot] = *eye;
    sStereoSlot = slot;
    gsSPPostFx(gMasterDisp++, 13);
    (gMasterDisp - 1)->words.w1 = (u32) (sStereoStrength[slot] * 65535.0f);
}

// How far away the things are that a view is about
static f32 Stereo_Distance(Player* player, s32 set) {
    f32 fx = gPlayCamAt.x - gPlayCamEye.x;
    f32 fy = gPlayCamAt.y - gPlayCamEye.y;
    f32 fz = gPlayCamAt.z - gPlayCamEye.z;
    f32 dist = sqrtf(SQ(fx) + SQ(fy) + SQ(fz)); // in cutscenes: what the camera looks at

    if (set == 1) {
        dist = STEREO_COCKPIT_DISTANCE; // the cockpit's frame is the screen; what's outside is behind it
    } else if ((player->state == PLAYERSTATE_ACTIVE) && (dist > 1.0f)) {
        // The view's own ship (the submarine's camera is much closer than the Arwing's)
        dist = ((player->pos.x - gPlayCamEye.x) * fx + (player->pos.y - gPlayCamEye.y) * fy +
                (player->trueZpos + player->zPath - gPlayCamEye.z) * fz) / dist;
    }
    return dist;
}

extern bool gVrBuildingMonitor; // what's being drawn isn't for the headset

// @ar: AR, the game behind a window in the player's room: the same rule as for 3D TVs says what sits right at the window
void Stereo_FocusWindow(void) {
    static Vec3f sEye;
    static f32 sFocus = 0.0f;
    Player* player = &gPlayer[gPlayerNum];
    f32 dist;

    if (gVrBuildingMonitor) { // (@lan: another player's view)
        return;
    }
    if (VR_Showing() != VR_SHOWS_WINDOW) {
        sFocus = 0.0f;
        return;
    }
    dist = CLAMP(Stereo_Distance(player, Stereo_PlayerSet(player)), 60.0f, 500.0f);
    if ((sFocus <= 0.0f) ||
        ((SQ(gPlayCamEye.x - sEye.x) + SQ(gPlayCamEye.y - sEye.y) + SQ(gPlayCamEye.z - sEye.z)) > SQ(250.0f))) {
        sFocus = dist;
    } else {
        sFocus += (dist - sFocus) * ((dist < sFocus) ? 0.2f : 0.08f);
    }
    sEye = gPlayCamEye;
    VR_FocusAt(sFocus);
}

static bool Stereo_On(void) {
    if (CVarGetInteger("gStereo3D", 0)) {
        return true;
    }
    sStereoScreen[sPfxSlot & 3] = sStereoScreen[STEREO_CS_SLOT] = 0.0f;
    return false;
}

// What's drawn next is flat (STEREO_FLAT: menus, fades), the 3D scene (STEREO_SCENE), the sky (STEREO_SKY) or the HUD
void Stereo_Mark(s32 mode) {
    if (!Stereo_On()) {
        return;
    }
    if (mode == STEREO_BEGIN) {
        Player* player = &gPlayer[gPlayerNum];
        s32 set = Stereo_PlayerSet(player);

        Stereo_Begin(sPfxSlot & 3, set, &gPlayCamEye, Stereo_Distance(player, set));
        mode = STEREO_SKY;
    }
    Stereo_Emit(mode, 1.0f);
}

void Stereo_MarkScene(f32 nearness) {
    if (Stereo_On()) {
        Stereo_Emit(STEREO_SCENE, nearness);
    }
}

void Stereo_MarkConsole(f32 nearness) {
    if (Stereo_On()) {
        Stereo_Emit(STEREO_SCENE, nearness);
        (gMasterDisp - 1)->words.w1 |= 1 << 10; // (so AO and lights know that what's this close is drawn this way)
    }
}

void Stereo_BeginCutscene(void) {
    if (Stereo_On()) {
        Vec3f eye = { gCsCamEyeX, gCsCamEyeY, gCsCamEyeZ };

        Stereo_Begin(STEREO_CS_SLOT, 2, &eye,
                     sqrtf(SQ(gCsCamAtX - gCsCamEyeX) + SQ(gCsCamAtY - gCsCamEyeY) + SQ(gCsCamAtZ - gCsCamEyeZ)));
        Stereo_Emit(STEREO_SCENE, 1.0f);
    }
}

// Post effects on the 3D scene drawn so far, before the HUD. Tells the renderer this view's camera, the sun's
// direction and where the lasers, bombs and explosions are
static void Pfx_MarkScene(void) {
    Player* camPlayer = &gPlayer[gPlayerNum];
    PfxCamera cam;
    Vec3f src;
    Vec3f up;
    Vec3f sunWorld;
    Vec3f sunView;
    f32 sun[3];
    f32 lights[PFX_MAX_LIGHTS * PFX_LIGHT_FLOATS];
    s32 count = 0;
    s32 i;

    if (gVersusMode) {
        // Four players' views in one picture. Lights and ambient occlusion go by one camera, so they'd be in the wrong places: no lights,
        // and all of it as far away as can be, where the occlusion ends. Everything else is for a picture as a whole
        sPfxFadeCount[sPfxSlot & 3] = 0;
        sPfxGround = false;
#if defined(_WIN32) || defined(__ANDROID__)
        gfx_postfx_set_view(sPfxSlot, gProjectFar - 1.0f, gProjectFar, gFovY, NULL, 0, NULL, NULL);
#endif
        gsSPPostFx(gMasterDisp++, 1);
        (gMasterDisp - 1)->words.w1 = sPfxSlot;
        sPfxSceneMarked = true;
        return;
    }

    // The camera, as the scene was drawn (see Play_Draw)
    cam.eye = gPlayCamEye;
    cam.fwd.x = gPlayCamAt.x - gPlayCamEye.x;
    cam.fwd.y = gPlayCamAt.y - gPlayCamEye.y;
    cam.fwd.z = gPlayCamAt.z - gPlayCamEye.z;
    Pfx_Normalize(&cam.fwd);
    Matrix_Push(&gCalcMatrix);
    Matrix_RotateY(gCalcMatrix, -camPlayer->camYaw, MTXF_NEW);
    Matrix_RotateX(gCalcMatrix, camPlayer->camPitch, MTXF_APPLY);
    Matrix_RotateZ(gCalcMatrix, -camPlayer->camRoll * M_DTOR, MTXF_APPLY);
    src.x = 0.0f;
    src.y = 100.0f;
    src.z = 0.0f;
    Matrix_MultVec3fNoTranslate(gCalcMatrix, &src, &up);
    // The sun (the scene's main light), pointing towards it
    Matrix_RotateX(gCalcMatrix, M_DTOR * gLight1xRot, MTXF_NEW);
    Matrix_RotateY(gCalcMatrix, M_DTOR * gLight1yRot, MTXF_APPLY);
    Matrix_RotateZ(gCalcMatrix, M_DTOR * gLight1zRot, MTXF_APPLY);
    src.x = 0.0f;
    src.y = 0.0f;
    src.z = 100.0f;
    Matrix_MultVec3fNoTranslate(gCalcMatrix, &src, &sunWorld);
    Matrix_Pop(&gCalcMatrix);
    cam.right.x = cam.fwd.y * up.z - cam.fwd.z * up.y;
    cam.right.y = cam.fwd.z * up.x - cam.fwd.x * up.z;
    cam.right.z = cam.fwd.x * up.y - cam.fwd.y * up.x;
    Pfx_Normalize(&cam.right);
    cam.up.x = cam.right.y * cam.fwd.z - cam.right.z * cam.fwd.y;
    cam.up.y = cam.right.z * cam.fwd.x - cam.right.x * cam.fwd.z;
    cam.up.z = cam.right.x * cam.fwd.y - cam.right.y * cam.fwd.x;
    sunView = Pfx_ToView(&cam, cam.eye.x + sunWorld.x, cam.eye.y + sunWorld.y, cam.eye.z + sunWorld.z);
    Pfx_Normalize(&sunView);
    sun[0] = sunView.x;
    sun[1] = sunView.y;
    sun[2] = sunView.z;

    // @coop: no dynamic lights on Aquas, which has its own underwater lighting (everything else stays on there)
    if (CVarGetInteger("gPfxLights", 0) && (gCurrentLevel != LEVEL_AQUAS)) {
        PfxSource cur[PFX_MAX_LIGHTS];
        s32 n = 0;

        for (i = 0; i < ARRAY_COUNT(gPlayerShots); i++) {
            PlayerShot* shot = &gPlayerShots[i];
            f32 x = shot->obj.pos.x;
            f32 y = shot->obj.pos.y;
            f32 z = shot->obj.pos.z + gPathProgress;
            u8 r, g, b;

            if (shot->obj.status == 0) {
                continue;
            }
            switch (shot->obj.id) {
                case PLAYERSHOT_SINGLE_LASER:
                case PLAYERSHOT_TWIN_LASER:
                case PLAYERSHOT_TANK:
                case PLAYERSHOT_ON_FOOT:
                case PLAYERSHOT_GFOX_LASER:
                case PLAYERSHOT_LOCK_ON: {
                    // A player's laser or charge shot lights things in that player's shot colour. A charge shot has
                    // its own light (Charge shots), and its burst too (the burst effect below)
                    s32 kind = (shot->obj.id == PLAYERSHOT_LOCK_ON) ? PFX_LIGHT_CHARGE : PFX_LIGHT_LASER;

                    if ((shot->obj.id == PLAYERSHOT_LOCK_ON) && (shot->scale > 1.5f)) {
                        break; // bursting: the burst lights it
                    }
                    if ((shot->sourceId >= 0) && (shot->sourceId < 4)) {
                        Coop_ShotColor(shot->sourceId, &r, &g, &b);
                        Pfx_Push(cur, &n, 1000 + i, x, y, z, kind, 1.0f, 1.0f, r / 255.0f, g / 255.0f, b / 255.0f);
                    } else {
                        Pfx_Push(cur, &n, 1000 + i, x, y, z, kind, 1.0f, 1.0f, -1.0f, 0.0f, 0.0f);
                    }
                    break;
                }
                case PLAYERSHOT_BOMB:
                    if (shot->unk_5C == 0) {
                        Pfx_Push(cur, &n, 1000 + i, x, y, z, PFX_LIGHT_BOMB, 1.0f, 1.0f, -1.0f, 0.0f, 0.0f);
                    } else {
                        // The blast grows to its full size (reach), then fades out with it (brightness). Its colour
                        // goes from light orange as it bursts, to light blue at full size, to the bomb's blue as it
                        // fades
                        f32 full = (shot->unk_48 > 1.0f) ? shot->unk_48 : 30.0f;
                        f32 grow = CLAMP(shot->scale / full, 0.0f, 1.0f);
                        f32 fade = CLAMP(shot->unk_58 / 150.0f, 0.0f, 1.0f);
                        f32 cr, cg, cb;

                        if (fade >= 1.0f) {
                            cr = 1.0f + (0.6f - 1.0f) * grow; // light orange -> light blue
                            cg = 0.7f + (0.85f - 0.7f) * grow;
                            cb = 0.4f + (1.0f - 0.4f) * grow;
                        } else {
                            cr = 0.6f + (0.2f - 0.6f) * (1.0f - fade); // light blue -> blue
                            cg = 0.85f + (0.4f - 0.85f) * (1.0f - fade);
                            cb = 1.0f;
                        }
                        Pfx_Push(cur, &n, 1000 + i, x, y, z, PFX_LIGHT_BLAST, MAX(grow, 0.25f), fade, cr, cg, cb);
                    }
                    break;
                default:
                    break;
            }
        }
        for (i = 0; i < ARRAY_COUNT(gEffects); i++) {
            Effect* effect = &gEffects[i];
            f32 x = effect->obj.pos.x;
            f32 y = effect->obj.pos.y;
            f32 z = effect->obj.pos.z + gPathProgress;

            if (effect->obj.status == 0) {
                continue;
            }
            switch (effect->obj.id) {
                case OBJ_EFFECT_ENEMY_LASER_1:
                case OBJ_EFFECT_376:
                case OBJ_EFFECT_377:
                case OBJ_EFFECT_378:
                case OBJ_EFFECT_380:
                    Pfx_Push(cur, &n, 2000 + i, x, y, z, PFX_LIGHT_ENEMY, 1.0f, 1.0f, -1.0f, 0.0f, 0.0f);
                    break;
                case OBJ_EFFECT_383:
                    Pfx_BossExplosion(cur, &n, i, effect, x, y, z);
                    break;
                case OBJ_EFFECT_384:
                    // A charge shot's burst (colour 20 + player): grows with the burst, fades with it, in that
                    // player's shot colour
                    if ((effect->unk_4C >= 20) && (effect->unk_4C <= 23)) {
                        u8 r, g, b;
                        f32 grow = (effect->scale1 > 0.0f) ? CLAMP(effect->scale2 / effect->scale1, 0.25f, 1.0f) : 1.0f;

                        Coop_ShotColor(effect->unk_4C - 20, &r, &g, &b);
                        Pfx_Push(cur, &n, 2000 + i, x, y, z, PFX_LIGHT_CHARGE_BURST, grow,
                                 CLAMP(effect->unk_44 / 255.0f, 0.0f, 1.0f), r / 255.0f, g / 255.0f, b / 255.0f);
                        break;
                    }
                    Pfx_Push(cur, &n, 2000 + i, x, y, z, PFX_LIGHT_EXPLOSION, 1.0f, 1.0f, -1.0f, 0.0f, 0.0f);
                    break;
                case OBJ_EFFECT_385:
                case OBJ_EFFECT_386:
                    Pfx_Push(cur, &n, 2000 + i, x, y, z, PFX_LIGHT_EXPLOSION, 1.0f, 1.0f, -1.0f, 0.0f, 0.0f);
                    break;
                default:
                    break;
            }
        }
        // Each player's boosters: brighter and wider while boosting, dimmer while braking. Same colour as the
        // exhaust (in single player: red on planets, blue in space)
        for (i = 0; i < ((gCoopMode && !gVersusMode) ? gCamCount : 1); i++) {
            static const f32 sBoost[4][3] = {
                // Pale, so they show on any surface (lights mostly brighten a surface's own colour: a deep blue
                // light barely shows on green or brown ground)
                { 0.6f, 0.78f, 1.0f }, { 1.0f, 0.5f, 0.42f }, { 0.55f, 1.0f, 0.6f }, { 1.0f, 0.8f, 0.45f }
            };
            Player* p = &gPlayer[i];
            f32 glow = p->unk_194; // engine glow size: 1 cruising, up to 5 boosting, 0.3 braking
            f32 speed;
            f32 x = p->pos.x;
            f32 y = p->pos.y;
            f32 z = p->trueZpos + p->zPath;
            const f32* c;

            if (((i > 0) && gCoopHidden[i]) || ((p->form != FORM_ARWING) && (p->form != FORM_LANDMASTER)) || (glow <= 0.05f) ||
                ((p->state != PLAYERSTATE_ACTIVE) && (p->state != PLAYERSTATE_U_TURN) &&
                 (p->state != PLAYERSTATE_LEVEL_INTRO) && (p->state != PLAYERSTATE_LEVEL_COMPLETE))) {
                continue;
            }
            // A little behind the ship, where the engines are
            speed = sqrtf(SQ(p->vel.x) + SQ(p->vel.y) + SQ(p->vel.z));
            if (speed > 1.0f) {
                x -= p->vel.x / speed * 50.0f;
                y -= p->vel.y / speed * 50.0f;
                z -= p->vel.z / speed * 50.0f;
            }
            if (gCoopMode) {
                c = sBoost[i];
            } else {
                c = (gLevelType == LEVELTYPE_SPACE) ? sBoost[0] : sBoost[1];
            }
            Pfx_Push(cur, &n, 3000 + i, x, y, z, PFX_LIGHT_BOOSTER, CLAMP(0.6f + glow * 0.2f, 0.5f, 1.6f),
                     CLAMP(glow * 0.5f, 0.15f, 2.5f), c[0], c[1], c[2]);
        }
        // Gold rings glow yellow, silver rings white: a light that runs round the ring's rim, turning with the ring
        // (same rotations as the ring's model, see Item_Draw), with a gentle flicker
        Matrix_Push(&gCalcMatrix);
        for (i = 0; i < ARRAY_COUNT(gItems); i++) {
            Item* item = &gItems[i];
            Vec3f rim;
            Vec3f rimOut;
            f32 t;
            f32 orbit;
            bool gold;

            if ((item->obj.status != OBJ_ACTIVE) ||
                ((item->obj.id != OBJ_ITEM_GOLD_RING) && (item->obj.id != OBJ_ITEM_SILVER_RING) &&
                 (item->obj.id != OBJ_ITEM_SILVER_STAR))) {
                continue;
            }
            gold = (item->obj.id == OBJ_ITEM_GOLD_RING);
            t = gGameFrameCount * 0.25f + i * 1.7f;
            // Once round every 2 seconds (the scene runs at 30 frames a second). The rim is about 60 units out at
            // the ring's normal size (width 0.4)
            orbit = (gGameFrameCount * 6.0f + i * 47.0f) * M_DTOR;
            rim.x = 150.0f * item->width * cosf(orbit);
            rim.y = 150.0f * item->width * sinf(orbit);
            rim.z = 0.0f;
            Matrix_RotateY(gCalcMatrix, item->obj.rot.y * M_DTOR, MTXF_NEW);
            Matrix_RotateX(gCalcMatrix, item->obj.rot.x * M_DTOR, MTXF_APPLY);
            Matrix_RotateZ(gCalcMatrix, item->obj.rot.z * M_DTOR, MTXF_APPLY);
            Matrix_MultVec3fNoTranslate(gCalcMatrix, &rim, &rimOut);
            Pfx_Push(cur, &n, 4000 + i, item->obj.pos.x + rimOut.x, item->obj.pos.y + rimOut.y,
                     item->obj.pos.z + gPathProgress + rimOut.z, PFX_LIGHT_RING, 1.0f,
                     0.8f + 0.1f * sinf(t) + 0.05f * sinf(t * 2.3f), gold ? 1.0f : 0.9f, gold ? 0.82f : 0.95f,
                     gold ? 0.3f : 1.0f);
        }
        Matrix_Pop(&gCalcMatrix);
        count = Pfx_UpdateFades(sPfxSlot, cur, n, &cam, lights);
    } else {
        sPfxFadeCount[sPfxSlot & 3] = 0;
    }

    // The ground's plane in view space (its up direction and height), if this view drew it with the camera above it
    {
        f32 ground[4];
        bool hasGround = sPfxGround && (cam.eye.y > sPfxGroundY + 1.0f);

        if (hasGround) {
            Vec3f below = Pfx_ToView(&cam, cam.eye.x, sPfxGroundY, cam.eye.z);

            ground[0] = cam.right.y;
            ground[1] = cam.up.y;
            ground[2] = cam.fwd.y;
            ground[3] = ground[0] * below.x + ground[1] * below.y + ground[2] * below.z;
        }
        sPfxGround = false;
#if defined(_WIN32) || defined(__ANDROID__) // only Direct3D 11 and OpenGL ES have this function
        gfx_postfx_set_view(sPfxSlot, gProjectNear, gProjectFar, gFovY,
                            (gLevelType == LEVELTYPE_PLANET) ? sun : NULL, count, lights, hasGround ? ground : NULL);
#endif
    }
    gsSPPostFx(gMasterDisp++, 1);
    (gMasterDisp - 1)->words.w1 = sPfxSlot;
    sPfxSceneMarked = true;
}

static bool Coop_SplitActive(void) {
    return gCoopMode && (gCamCount >= 2) && (gGameState == GSTATE_PLAY) && (gDrawMode == DRAW_PLAY);
}

// toScreen (@vrcoop: Player 1 in the headset): straight into the frame being rendered, laid out like a one-player
// frame, instead of into the view's own off-screen frame
static void Coop_DrawView(s32 view, bool toScreen) {
    // While a player is waiting to (re)spawn, their view shows Player 1's
    s32 camPlayer = ((view > 0) && gCoopHidden[view]) ? 0 : view;
    // Drawing a busy scene can leave matrices on the stacks. Unwind after each view so several views never use more
    // stack than one; otherwise the stack runs off its end and corrupts memory.
    Matrix* savedGfxMatrix = gGfxMatrix;
    Matrix* savedCalcMatrix = gCalcMatrix;

    if (!toScreen) {
        gsSPSetFB(gMasterDisp++, sCoopFb[view]);
    }
    gCoopForce43 = !toScreen;
    if (gCurrentLevel == LEVEL_ZONESS) {
        Zoness_SetWater(Zoness_IsInWater(&gPlayer[camPlayer])); // (dark, for whoever's camera is under water)
    }

    Game_InitMasterDL(&gMasterDisp);
    Lib_InitPerspective(&gMasterDisp);
    Game_InitFullViewport();
    gSPViewport(gMasterDisp++, gViewport++);

    gPlayerNum = camPlayer;
    Display_Update();

    // Post effects on this player's scene, before their HUD is drawn (unless done already, before the reticles)
    if (!sPfxViewDone) {
        Pfx_MarkScene();
    }
    sPfxViewDone = false;

    {
        // The whole width of this view (wide views had no glare on their sides)
        s32 left = OTRGetRectDimensionFromLeftEdge(0);
        s32 right = OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH);
        s32 glare = camPlayer;
        // @ar: the HUD's parts with depth would stand somewhere in the room: all of it is flat, in the window (as in Game_Update,
        // where the HUD of somebody who plays alone is drawn)
        const bool flat = toScreen && (VR_Showing() != VR_SHOWS_AROUND);
        bool wasRecording;

        if (flat) {
            gSPVRScreen(gMasterDisp++, 1);
        }

        // Andross's white-out is only written for Player 1: everyone sees it
        if ((gCurrentLevel == LEVEL_VENOM_ANDROSS) && (gPlayerGlareAlphas[0] > gPlayerGlareAlphas[camPlayer])) {
            glare = 0;
        }
        Graphics_FillRectangle(&gMasterDisp, left, 0, right, SCREEN_HEIGHT, gPlayerGlareReds[glare],
                               gPlayerGlareGreens[glare], gPlayerGlareBlues[glare], gPlayerGlareAlphas[glare]);
        // This player's own fade (Great Fox repair) and damage flash
        if (gCoopFillAlpha[camPlayer] > 0) {
            Graphics_FillRectangle(&gMasterDisp, left, 0, right, SCREEN_HEIGHT, 0, 0, 0, gCoopFillAlpha[camPlayer]);
        }
        if (gCoopDmgFlash[camPlayer] > 0) {
            Graphics_FillRectangle(&gMasterDisp, left, 0, right, SCREEN_HEIGHT, 255, 0, 0, gCoopDmgFlash[camPlayer]);
        }

        // The HUD isn't frame-smoothed (as in single player): pieces that come and go (edge arrows, radar, alarms)
        // were blended with unrelated ones and flickered
        wasRecording = FrameInterpolation_PauseRecord();
        // (no HUD for a player being repaired inside the Great Fox)
        Stereo_Mark(STEREO_HUD);
        if (gShowHud && (gPlayer[camPlayer].state != PLAYERSTATE_GFOX_REPAIR)) {
            if (view == 0) {
                gPlayerNum = 0;
                HUD_Draw();
                CALL_CANCELLABLE_EVENT(DrawEdgeArrowsHUDEvent) {
                    HUD_EdgeArrows_Update();
                }
            } else if (!gCoopHidden[view]) {
                HUD_CoopPlayer_Draw(view);
            }
        }
        if ((view > 0) && (CoopNet_IsOn() || gVrBuildingMonitor) && (gPlayState == PLAY_PAUSE) &&
            (gPlayer[0].state != PLAYERSTATE_STANDBY)) {
            // @lan: only Player 1's view has the pause screen. At a device of their own, or at the monitor beside a headset, the others
            // would only see everything stop
            HUD_CoopPaused_Draw();
        }
        FrameInterpolation_ResumeRecord(wasRecording);
        Stereo_Mark(STEREO_FLAT);

        // Fades and flashes for everyone (level fades, bomb strobe, boss flashes) on every view, so views in their
        // own windows get them too (Game_Draw no longer draws them once over the combined picture)
        if (gFillScreenAlpha > 0) {
            Graphics_FillRectangle(&gMasterDisp, left, 0, right, SCREEN_HEIGHT, gFillScreenRed, gFillScreenGreen,
                                   gFillScreenBlue, gFillScreenAlpha);
        }
        if (flat) {
            gSPVRScreen(gMasterDisp++, 0);
        }
    }
    if (sCoopViewOwnWindow) {
        gsSPPostFx(gMasterDisp++, 2);
    }

    // The original game sometimes pops one matrix too many while drawing (harmless in single player, where the
    // stacks are reset before they're used again). Put both stacks back exactly where this view found them.
    while (gGfxMatrix > savedGfxMatrix) {
        Matrix_Pop(&gGfxMatrix);
    }
    while (gCalcMatrix > savedCalcMatrix) {
        Matrix_Pop(&gCalcMatrix);
    }
    gGfxMatrix = savedGfxMatrix;
    gCalcMatrix = savedCalcMatrix;

    gPlayerNum = 0;
    gCoopForce43 = false;
    if ((gCurrentLevel == LEVEL_ZONESS) && (camPlayer != 0)) {
        Zoness_SetWater(Zoness_IsInWater(&gPlayer[0])); // (as the game left it)
    }
}

// @lan: in a game together every copy shows only its own player's view, on the whole window. The others' views have to be
// worked out all the same: the game decides some things while it draws (which object is out of sight, for example), and
// that has to come out the same in every copy. But nobody sees them, so they go into a list that is never drawn.
static Gfx sCoopUnseen[ARRAY_COUNT(((GfxPool*) NULL)->masterDL)];
static Gfx* sCoopSeen = NULL; // (where the seen ones go on)
static bool sCoopWasRecording;

void Coop_UnseenBegin(void) {
    sCoopSeen = gMasterDisp;
    sCoopWasRecording = FrameInterpolation_PauseRecord();
    gMasterDisp = sCoopUnseen;
    gVrBuildingMonitor = true; // (a headset here doesn't show it either: its horizon goes by its own player's camera)
}

void Coop_UnseenEnd(void) {
    Gfx* cmd;

    gVrBuildingMonitor = false;
    // The first view that shows an object also changes its textures (flowing water, say). The renderer has to hear of that
    for (cmd = sCoopUnseen; cmd < gMasterDisp; cmd++) {
        if ((u8) (cmd->words.w0 >> 24) == (u8) G_INVALTEXCACHE) {
            *sCoopSeen++ = *cmd;
        }
    }
    gMasterDisp = sCoopSeen;
    sCoopSeen = NULL;
    FrameInterpolation_ResumeRecord(sCoopWasRecording);
}

bool Coop_IsUnseen(void) {
    return sCoopSeen != NULL;
}

static void Coop_WorkOutView(s32 view) {
    Coop_UnseenBegin();
    Coop_DrawView(view, false);
    Coop_UnseenEnd();
}

extern void gfx_set_framebuffer_wide(int fb, bool wide);
extern void gfx_create_framebuffer_resize(int fb, uint32_t width, uint32_t height, uint32_t native_width,
                                          uint32_t native_height);
extern int FrameInterpolation_GetPathDepth(void);
extern void FrameInterpolation_SetPathDepth(int depth);

// @coop: gCoopLayout values (2 players)
#define COOP_LAYOUT_SIDE_BY_SIDE 0 // two 4:3 views side by side, letterboxed
#define COOP_LAYOUT_OVER_UNDER 1   // Player 1 on top, Player 2 below, each the full window width
#define COOP_LAYOUT_OVER_UNDER_169 2 // Player 1 on top, Player 2 below, each 16:9, pillarboxed
#define COOP_LAYOUT_TWO_WINDOWS 3    // Player 1 in this window, Player 2 in a window of its own, both 16:9
#define COOP_LAYOUT_SIDE_BY_SIDE_169 4 // two 16:9 views side by side, letterboxed
// @coop: gCoopLayoutMulti values (3 or 4 players)
#define COOP_MULTI_ONE_SCREEN 0 // 4: a 2x2 grid of 16:9 views. 3: Player 1 on top (16:9), Players 2 and 3 below (4:3)
#define COOP_MULTI_OWN_WINDOWS 1 // every player in a window of their own, 16:9
#define COOP_MULTI_TWO_WINDOWS 2 // Players 1+2 side by side (4:3) here; Players 3(+4) in a second window

// @coop: read by the renderer at the end of the frame: the extra windows (up to 3). State 0 hidden, 1 black, 2 shows
// the frames below (one, or two side by side), each tile drawn at the given aspect ratio. Players: bitmask for the
// window title.
extern int gCoopExtraWindowState[3];
extern int gCoopExtraWindowFb[3][2];
extern float gCoopExtraWindowTileAspect[3];
extern int gCoopExtraWindowPlayers[3];

// Where each view goes. Rectangles are in the game's square-pixel units: the main window spans x from
// 160 - 120 * aspect to 160 + 120 * aspect, and y from 0 to 240. A view shown in an extra window gets the rectangle it
// would have in a main-sized window, so its frame has about the right number of pixels.
typedef struct {
    f32 x, y, w, h;
    s32 window; // 0: the main window, 1-3: an extra window
} CoopViewPlan;

// Size of a 16:9 view as large as fits the whole window
static void Coop_GetFull169ViewSize(f32 aspect, f32* viewW, f32* viewH) {
    *viewH = SCREEN_HEIGHT;
    *viewW = *viewH * (16.0f / 9.0f);
    if (*viewW > SCREEN_HEIGHT * aspect) {
        *viewW = SCREEN_HEIGHT * aspect;
        *viewH = *viewW * (9.0f / 16.0f);
    }
}

// Size of one 16:9 view, as big as fits two stacked in the window
static void Coop_Get169ViewSize(f32 aspect, f32* viewW, f32* viewH) {
    *viewH = SCREEN_HEIGHT / 2.0f;
    *viewW = *viewH * (16.0f / 9.0f);
    if (*viewW > SCREEN_HEIGHT * aspect) {
        *viewW = SCREEN_HEIGHT * aspect;
        *viewH = *viewW * (9.0f / 16.0f);
    }
}

static void Coop_PlanSet(CoopViewPlan* plan, f32 x, f32 y, f32 w, f32 h, s32 window) {
    plan->x = x;
    plan->y = y;
    plan->w = w;
    plan->h = h;
    plan->window = window;
}

// Two 4:3 views side by side, as large as the window allows, centered (views a and b)
static void Coop_PlanSideBySide(CoopViewPlan* plan, s32 a, s32 b, f32 aspect, s32 window) {
    f32 viewH = (aspect <= 8.0f / 3.0f) ? (90.0f * aspect) : 240.0f;
    f32 viewW = viewH * (4.0f / 3.0f);
    f32 y = 120.0f - viewH / 2.0f;

    Coop_PlanSet(&plan[a], 160.0f - viewW, y, viewW, viewH, window);
    Coop_PlanSet(&plan[b], 160.0f, y, viewW, viewH, window);
}

// @vrcoop: two 16:9 views side by side, as large as the window allows, centered (views a and b)
static void Coop_PlanSideBySide169(CoopViewPlan* plan, s32 a, s32 b, f32 aspect, s32 window) {
    f32 w = MIN(120.0f * aspect, SCREEN_HEIGHT * (16.0f / 9.0f));
    f32 h = w * (9.0f / 16.0f);

    Coop_PlanSet(&plan[a], 160.0f - w, 120.0f - h / 2.0f, w, h, window);
    Coop_PlanSet(&plan[b], 160.0f, 120.0f - h / 2.0f, w, h, window);
}

// One 16:9 view filling a window
static void Coop_PlanFull169(CoopViewPlan* plan, f32 aspect, s32 window) {
    f32 w;
    f32 h;

    Coop_GetFull169ViewSize(aspect, &w, &h);
    Coop_PlanSet(plan, 160.0f - w / 2.0f, 120.0f - h / 2.0f, w, h, window);
}

// Lays out the views for the current player count and layout. Returns the number of views.
// (@vrcoop: players is the number of views to lay out: with a headset, the players on the monitor, which may be 1)
static s32 Coop_PlanViews(CoopViewPlan* plan, f32 aspect, s32 players, s32* layoutKey) {
    f32 left = 160.0f - 120.0f * aspect;
    f32 w;
    f32 h;
    s32 i;
    // @vrcoop: "Every view 16:9" (gCoopAll169): the layouts that have 4:3 or stretched views use 16:9 ones instead
    bool all169 = CVarGetInteger("gCoopAll169", 0) != 0;

    if (players <= 1) {
        // @vrcoop: one player on the monitor, beside the headset: the whole window, 16:9
        *layoutKey = 10;
        Coop_PlanFull169(&plan[0], aspect, 0);
        return 1;
    }
    if (players == 2) {
        s32 layout = CVarGetInteger("gCoopLayout", COOP_LAYOUT_SIDE_BY_SIDE);

        if ((layout < COOP_LAYOUT_SIDE_BY_SIDE) || (layout > COOP_LAYOUT_SIDE_BY_SIDE_169)) {
            layout = COOP_LAYOUT_SIDE_BY_SIDE;
        }
        if (all169) {
            layout = (layout == COOP_LAYOUT_SIDE_BY_SIDE) ? COOP_LAYOUT_SIDE_BY_SIDE_169
                     : (layout == COOP_LAYOUT_OVER_UNDER)  ? COOP_LAYOUT_OVER_UNDER_169
                                                           : layout;
        }
        *layoutKey = 20 + layout;
        switch (layout) {
            case COOP_LAYOUT_OVER_UNDER:
                Coop_PlanSet(&plan[0], left, 0.0f, 240.0f * aspect, 120.0f, 0);
                Coop_PlanSet(&plan[1], left, 120.0f, 240.0f * aspect, 120.0f, 0);
                break;
            case COOP_LAYOUT_OVER_UNDER_169:
                Coop_Get169ViewSize(aspect, &w, &h);
                Coop_PlanSet(&plan[0], 160.0f - w / 2.0f, 120.0f - h, w, h, 0);
                Coop_PlanSet(&plan[1], 160.0f - w / 2.0f, 120.0f, w, h, 0);
                break;
            case COOP_LAYOUT_TWO_WINDOWS:
                Coop_PlanFull169(&plan[0], aspect, 0);
                Coop_PlanFull169(&plan[1], aspect, 1);
                break;
            case COOP_LAYOUT_SIDE_BY_SIDE_169:
                w = MIN(120.0f * aspect, SCREEN_HEIGHT * (16.0f / 9.0f));
                h = w * (9.0f / 16.0f);
                Coop_PlanSet(&plan[0], 160.0f - w, 120.0f - h / 2.0f, w, h, 0);
                Coop_PlanSet(&plan[1], 160.0f, 120.0f - h / 2.0f, w, h, 0);
                break;
            default:
                Coop_PlanSideBySide(plan, 0, 1, aspect, 0);
                break;
        }
        return 2;
    }

    {
        s32 layout = CVarGetInteger("gCoopLayoutMulti", COOP_MULTI_ONE_SCREEN);

        if ((layout < COOP_MULTI_ONE_SCREEN) || (layout > COOP_MULTI_TWO_WINDOWS)) {
            layout = COOP_MULTI_ONE_SCREEN;
        }
        *layoutKey = players * 10 + layout + (all169 ? 500 : 0);
        switch (layout) {
            case COOP_MULTI_OWN_WINDOWS:
                for (i = 0; i < players; i++) {
                    Coop_PlanFull169(&plan[i], aspect, i);
                }
                break;
            case COOP_MULTI_TWO_WINDOWS:
                if (all169) {
                    Coop_PlanSideBySide169(plan, 0, 1, aspect, 0);
                } else {
                    Coop_PlanSideBySide(plan, 0, 1, aspect, 0);
                }
                if (players == 4) {
                    if (all169) {
                        Coop_PlanSideBySide169(plan, 2, 3, aspect, 1);
                    } else {
                        Coop_PlanSideBySide(plan, 2, 3, aspect, 1);
                    }
                } else {
                    Coop_PlanFull169(&plan[2], aspect, 1);
                }
                break;
            default:
                if ((players == 4) || all169) {
                    // 2x2 grid, every view 16:9, as large as fits (@vrcoop: 3 players with "Every view 16:9":
                    // Player 1 centered on top, Players 2 and 3 below)
                    h = 120.0f;
                    w = h * (16.0f / 9.0f);
                    if (2.0f * w > 240.0f * aspect) {
                        w = 120.0f * aspect;
                        h = w * (9.0f / 16.0f);
                    }
                    if (players == 4) {
                        for (i = 0; i < 4; i++) {
                            Coop_PlanSet(&plan[i], (i % 2 == 0) ? (160.0f - w) : 160.0f,
                                         (i < 2) ? (120.0f - h) : 120.0f, w, h, 0);
                        }
                    } else {
                        Coop_PlanSet(&plan[0], 160.0f - w / 2.0f, 120.0f - h, w, h, 0);
                        Coop_PlanSet(&plan[1], 160.0f - w, 120.0f, w, h, 0);
                        Coop_PlanSet(&plan[2], 160.0f, 120.0f, w, h, 0);
                    }
                } else {
                    // Player 1 on top in 16:9, Players 2 and 3 below side by side in 4:3; the top half and the
                    // bottom half are the same height
                    f32 bottomH = 120.0f;
                    f32 topW;

                    if ((bottomH * (8.0f / 3.0f)) > (240.0f * aspect)) {
                        bottomH = 240.0f * aspect * (3.0f / 8.0f);
                    }
                    topW = bottomH * (16.0f / 9.0f);
                    if (topW > (240.0f * aspect)) {
                        topW = 240.0f * aspect;
                    }
                    Coop_PlanSet(&plan[0], 160.0f - topW / 2.0f, 120.0f - bottomH, topW, topW * (9.0f / 16.0f), 0);
                    plan[0].y = 120.0f - plan[0].h;
                    Coop_PlanSet(&plan[1], 160.0f - bottomH * (4.0f / 3.0f), 120.0f, bottomH * (4.0f / 3.0f),
                                 bottomH, 0);
                    Coop_PlanSet(&plan[2], 160.0f, 120.0f, bottomH * (4.0f / 3.0f), bottomH, 0);
                }
                break;
        }
        return players;
    }
}

// @coop: a few of the original game's draw functions also move things along: they count down, spawn explosions, play
// sounds or start radio messages. With one view per player they would do it once per view (twice as fast with two
// players, four times with four). Those spots ask Coop_FirstDraw, which lets only the first view that draws the object
// in a frame do it (whichever player can see it), so it happens once per frame, as in the original game.
// (Also used for each object's sound position, so sounds are heard from Player 1's point of view whenever Player 1
// can see the object, instead of from whichever view happened to be drawn last.)
// (@lan: where an object lands in the table depends on its address, which is another one in every copy of the game. So there has
// to be room for all of them, wherever they land)
#define COOP_DRAWN_SLOTS 8192 // a power of two; more than enough for every object in a level
static s32 sCoopDrawingView = -1; // the view being drawn, -1 outside the split screen
static u32 sCoopDrawStamp = 1;    // changes every frame, so the table never needs clearing
static struct {
    const void* obj;
    u32 stamp;
    s8 view;
} sCoopDrawn[COOP_DRAWN_SLOTS];

// @lan: whose view is being drawn, or -1
s32 Coop_DrawingView(void) {
    return sCoopDrawingView;
}

// @coop: the place of the view that is being drawn (0 to 3), for what a view has to remember until its next picture: how far the
// horizon had turned, say. With one place for all of them, each view would compare itself with somebody else's
s32 Coop_ViewSlot(void) {
    const s32 view = (sCoopDrawingView >= 0) ? sCoopDrawingView : gPlayerNum;

    return ((view >= 0) && (view < COOP_MAX_VIEWS)) ? view : 0;
}

bool Coop_FirstDraw(const void* obj) {
    uintptr_t key = (uintptr_t) obj;
    u32 slot;
    s32 probe;

    if (!gCoopMode || (sCoopDrawingView < 0)) {
        return true;
    }
    slot = (u32) ((key >> 4) ^ (key >> 14)) & (COOP_DRAWN_SLOTS - 1);
    for (probe = 0; probe < 128; probe++, slot = (slot + 1) & (COOP_DRAWN_SLOTS - 1)) {
        if (sCoopDrawn[slot].stamp != sCoopDrawStamp) {
            // First time this frame
            sCoopDrawn[slot].obj = obj;
            sCoopDrawn[slot].stamp = sCoopDrawStamp;
            sCoopDrawn[slot].view = sCoopDrawingView;
            return true;
        }
        if (sCoopDrawn[slot].obj == obj) {
            return sCoopDrawn[slot].view == sCoopDrawingView;
        }
    }
    return true; // table crowded: behave as before
}

static s32 sCoopFbKey[COOP_MAX_VIEWS] = { -1, -1, -1, -1 };
static f32 sCoopFbWindowAspect = 0.0f;
static s32 sCoopFbW[COOP_MAX_VIEWS];
static s32 sCoopFbH[COOP_MAX_VIEWS];

// The extra windows while no level is being played: kept open (black) for the chosen layout, closed otherwise
void Coop_IdleExtraWindows(void) {
    s32 players = CLAMP(CVarGetInteger("gCoopPlayers", 2), 2, COOP_MAX_VIEWS);
    s32 windows = 0;
    s32 i;

    if (VR_IsActive()) {
        players--; // @vrcoop: Player 1 is in the headset; the layouts are for the players on the monitor
    }
    if (CoopNet_IsOn()) {
        players = 1; // @lan: everybody has a copy of the game, which only shows their own view
    }
    if ((CVarGetInteger("gCoopSplitscreen", 0) == 1) && (players >= 2)) {
        if (players == 2) {
            windows = (CVarGetInteger("gCoopLayout", 0) == COOP_LAYOUT_TWO_WINDOWS) ? 1 : 0;
        } else if (CVarGetInteger("gCoopLayoutMulti", 0) == COOP_MULTI_OWN_WINDOWS) {
            windows = players - 1;
        } else if (CVarGetInteger("gCoopLayoutMulti", 0) == COOP_MULTI_TWO_WINDOWS) {
            windows = 1;
        }
    }
    for (i = 0; i < 3; i++) {
        gCoopExtraWindowState[i] = (i < windows) ? 1 : 0;
    }
}

// (CoopTest.c)
void CoopTest_TakePictures(const s32* fbs, const s32* nativeW, const s32* nativeH, s32 first, s32 end, s32 only);

static void Coop_DrawImage(s32 fb, f32 x, f32 y, f32 w, f32 h) {
    s32 x0 = (s32) (x * 4.0f);
    s32 y0 = (s32) (y * 4.0f);
    s32 x1 = (s32) ((x + w) * 4.0f);
    s32 y1 = (s32) ((y + h) * 4.0f);

    gDPSetTextureImageFB(gMasterDisp++, G_IM_FMT_RGBA, G_IM_SIZ_16b, SCREEN_WIDTH, fb);
    gDPImageRectangle(gMasterDisp++, x0, y0, 0, 0, x1, y1, SCREEN_WIDTH, SCREEN_HEIGHT, G_TX_RENDERTILE,
                      SCREEN_WIDTH, SCREEN_HEIGHT);
}

// first (@vrcoop): the first view on this screen. 0 normally; 1 with a headset, which shows Player 1 (Coop_DrawVrSplit
// draws that view and makes the frame smoothing recording around both)
static void Coop_DrawSplitScreen(s32 first) {
    CoopViewPlan planAt[COOP_MAX_VIEWS];
    CoopViewPlan* plan = planAt - first; // plan[view], for the views shown here
    f32 aspect = GameEngine_GetAspectRatio();
    s32 layoutKey = 0;
    s32 count;
    s32 end;
    s32 view;
    s32 i;
    const s32 own = CoopNet_OwnPlayer(); // @lan: the only view that shows, or -1: all of them

    if (own >= 0) {
        count = CLAMP(gCamCount, 2, COOP_MAX_VIEWS);
        for (i = 0; i < count; i++) {
            Coop_PlanSet(&plan[i], 160.0f - 120.0f * aspect, 0.0f, 240.0f * aspect, 240.0f, 0);
        }
        layoutKey = 900;
    } else {
        count = Coop_PlanViews(planAt, aspect, CLAMP(gCamCount, 2, COOP_MAX_VIEWS) - first, &layoutKey);
    }
    layoutKey += first * 100;
    end = first + count;

    // Make (or remake, after a layout or window change) the off-screen frames, sized to exactly the pixels each view
    // covers so it is copied 1:1 and stays sharp
    for (view = first; view < end; view++) {
        s32 nativeW = (s32) (SCREEN_WIDTH * (SCREEN_HEIGHT * aspect) / plan[view].w);
        s32 nativeH = (s32) (SCREEN_HEIGHT * SCREEN_HEIGHT / plan[view].h);

        if ((own >= 0) && (view != own)) {
            continue;
        }
        if ((sCoopFb[view] < 0) || (sCoopFbKey[view] != layoutKey) || (sCoopFbW[view] != nativeW) ||
            (sCoopFbH[view] != nativeH)) {
            if (sCoopFb[view] < 0) {
                sCoopFb[view] = gfx_create_framebuffer(SCREEN_WIDTH, SCREEN_HEIGHT, nativeW, nativeH, true);
            } else {
                // Same frame, new size
                gfx_create_framebuffer_resize(sCoopFb[view], SCREEN_WIDTH, SCREEN_HEIGHT, nativeW, nativeH);
            }
            // A 4:3 view is drawn like the 4:3 game; any other shape like the game in widescreen
            gfx_set_framebuffer_wide(sCoopFb[view], fabsf((plan[view].w / plan[view].h) - (4.0f / 3.0f)) > 0.01f);
            sCoopFbKey[view] = layoutKey;
            sCoopFbW[view] = nativeW;
            sCoopFbH[view] = nativeH;
        }
    }
    sCoopFbWindowAspect = aspect;

    // Frame smoothing: all views go in one recording, each in its own group, so every matrix is only ever matched
    // with the same view's matrix from the previous frame
    if (first == 0) {
        FrameInterpolation_StartRecord();
        sCoopDrawStamp++;
        if (sCoopDrawStamp == 0) {
            sCoopDrawStamp = 1;
        }
    }
    for (view = first; view < end; view++) {
        s32 depth = FrameInterpolation_GetPathDepth();

        sCoopDrawingView = view;

        // While drawing a view the game sees that view's shape
        gCoopViewAspect = plan[view].w / plan[view].h;
        FrameInterpolation_RecordOpenChild("CoopView", view);
        gCoopKeepRadarMarks = (view < end - 1); // the other players' radars need the same marks
        sCoopViewOwnWindow = (plan[view].window != 0);
        sPfxSlot = view & 3;
        if ((own >= 0) && (view != own)) {
            Coop_WorkOutView(view);
        } else {
            Coop_DrawView(view, false);
        }
        sCoopViewOwnWindow = false;
        sPfxSlot = 0;
        // Back to where this view started, whatever the game's drawing opened or closed inside it
        FrameInterpolation_SetPathDepth(depth);
    }
    if (first == 0) {
        FrameInterpolation_StopRecord();
    }
    sCoopDrawingView = -1;
    gCoopViewAspect = 0.0f;
    gCoopKeepRadarMarks = false;
    // Every radar is drawn: clear the marks now
    for (i = 0; i < ARRAY_COUNT(gRadarMarks); i++) {
        gRadarMarks[i].enabled = false;
    }

    CoopTest_TakePictures(sCoopFb, sCoopFbW, sCoopFbH, first, end, own);
    gsSPResetFB(gMasterDisp++);

    Game_InitFullViewport();
    gSPViewport(gMasterDisp++, gViewport++);
    gDPPipeSync(gMasterDisp++);
    gDPSetScissor(gMasterDisp++, G_SC_NON_INTERLACE, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), 0,
                           OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH), SCREEN_HEIGHT, 0, 0, 0, 255);

    gDPPipeSync(gMasterDisp++);
    gDPSetCycleType(gMasterDisp++, G_CYC_1CYCLE);
    // No dithering or noise when copying the finished views to the screen; it washes the picture out
    gDPSetColorDither(gMasterDisp++, G_CD_DISABLE);
    gDPSetAlphaDither(gMasterDisp++, G_AD_DISABLE);
    gDPSetRenderMode(gMasterDisp++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    // Colour straight from the view's frame, alpha forced to fully opaque
    gDPSetCombineLERP(gMasterDisp++, 0, 0, 0, TEXEL0, 0, 0, 0, 1, 0, 0, 0, TEXEL0, 0, 0, 0, 1);
    gDPSetTextureFilter(gMasterDisp++, G_TF_BILERP);

    // The extra windows show their players' frames (the renderer picks them up at the end of the frame)
    for (i = 0; i < 3; i++) {
        gCoopExtraWindowState[i] = 0;
        gCoopExtraWindowFb[i][0] = gCoopExtraWindowFb[i][1] = -1;
        gCoopExtraWindowPlayers[i] = 0;
    }
    for (view = first; view < end; view++) {
        s32 win = plan[view].window;

        if ((own >= 0) && (view != own)) {
            continue;
        }
        if (win == 0) {
            Coop_DrawImage(sCoopFb[view], plan[view].x, plan[view].y, plan[view].w, plan[view].h);
        } else if (win <= 3) {
            s32 slot = (gCoopExtraWindowFb[win - 1][0] < 0) ? 0 : 1;

            gCoopExtraWindowState[win - 1] = 2;
            gCoopExtraWindowFb[win - 1][slot] = sCoopFb[view];
            gCoopExtraWindowTileAspect[win - 1] = plan[view].w / plan[view].h;
            gCoopExtraWindowPlayers[win - 1] |= 1 << view;
        }
    }

    // Thin dividers between views that touch
    for (view = first; view < end; view++) {
        CoopViewPlan* a = &plan[view];

        if ((a->window != 0) || (own >= 0)) {
            continue;
        }
        for (i = first; i < end; i++) {
            CoopViewPlan* b = &plan[i];

            if ((i == view) || (b->window != 0)) {
                continue;
            }
            // b directly right of a
            if ((fabsf(b->x - (a->x + a->w)) < 0.5f) && (b->y < a->y + a->h) && (a->y < b->y + b->h)) {
                f32 y0 = MAX(a->y, b->y);
                f32 y1 = MIN(a->y + a->h, b->y + b->h);

                Graphics_FillRectangle(&gMasterDisp, (s32) b->x - 1, (s32) y0, (s32) b->x + 1, (s32) y1, 0, 0, 0,
                                       255);
            }
            // b directly below a
            if ((fabsf(b->y - (a->y + a->h)) < 0.5f) && (b->x < a->x + a->w) && (a->x < b->x + b->w)) {
                f32 x0 = MAX(a->x, b->x);
                f32 x1 = MIN(a->x + a->w, b->x + b->w);

                Graphics_FillRectangle(&gMasterDisp, (s32) x0, (s32) b->y - 1, (s32) x1, (s32) b->y + 1, 0, 0, 0,
                                       255);
            }
        }
    }
}

// @vrcoop: co-op with a VR headset (Starship-VR's way of drawing it). Player 1 flies in the headset: their view goes
// straight into the main list, which the headset runs once per eye, just like a one-player VR frame. Players 2 to 4 are
// on the monitor: their views are laid out with the co-op screen layouts (for one player fewer), extra windows
// included, in a list of their own that the engine runs once per game frame in the window (gVrMonitorDisp, Engine.cpp).
// What both screens show once (the radio, boss health, status screens) is drawn a single time into a shared list that
// both lists call, so nothing in it runs twice.
extern Gfx* gVrMonitorDisp;
static Gfx sVrMonitorDisp[2][ARRAY_COUNT(((GfxPool*) NULL)->masterDL)];
static Gfx sVrSharedDisp[2][0x4000];
static Gfx* sVrMonitorTail = NULL; // where the monitor's list goes on; NULL while there is none this frame
static Gfx* sVrSharedStart = NULL;

static void Coop_DrawVrSplit(void) {
    Gfx* savedMasterDisp;
    s32 depth;

    FrameInterpolation_StartRecord();
    sCoopDrawStamp++;
    if (sCoopDrawStamp == 0) {
        sCoopDrawStamp = 1;
    }

    // Player 1, straight into the headset's frame
    depth = FrameInterpolation_GetPathDepth();
    sCoopDrawingView = 0;
    FrameInterpolation_RecordOpenChild("CoopView", 0);
    gCoopKeepRadarMarks = true; // the other players' radars need the same marks
    sPfxSlot = 0;
    Coop_DrawView(0, true);
    FrameInterpolation_SetPathDepth(depth);

    // The other players, into the monitor's list
    savedMasterDisp = gMasterDisp;
    gVrMonitorDisp = gMasterDisp = sVrMonitorDisp[gSysFrameCount % 2];
    gVrBuildingMonitor = true;
    Coop_DrawSplitScreen(1);
    gVrBuildingMonitor = false;
    sVrMonitorTail = gMasterDisp;
    gMasterDisp = savedMasterDisp;

    FrameInterpolation_StopRecord();
}

// @lan: in a game together with a headset. Everybody has a copy of the game, so its player's view is drawn as if they were
// alone: straight into the headset's frame. The others' views are only worked out (see Coop_WorkOutView)
static void Coop_DrawVrOwn(s32 own) {
    const s32 count = CLAMP(gCamCount, 2, COOP_MAX_VIEWS);
    s32 view;
    s32 i;

    FrameInterpolation_StartRecord();
    sCoopDrawStamp++;
    if (sCoopDrawStamp == 0) {
        sCoopDrawStamp = 1;
    }
    for (view = 0; view < count; view++) {
        const s32 depth = FrameInterpolation_GetPathDepth();

        sCoopDrawingView = view;
        FrameInterpolation_RecordOpenChild("CoopView", view);
        gCoopKeepRadarMarks = (view < count - 1);
        // (each view hands its camera and its lights to the renderer at once, long before the picture is drawn. The own view has
        // the first place, as when one plays alone)
        sPfxSlot = (view == own) ? 0 : ((view == 0) ? own : view);
        if (view == own) {
            Coop_DrawView(view, true);
        } else {
            gCoopViewAspect = 16.0f / 9.0f;
            Coop_WorkOutView(view);
            gCoopViewAspect = 0.0f;
        }
        FrameInterpolation_SetPathDepth(depth);
    }
    FrameInterpolation_StopRecord();
    sCoopDrawingView = -1;
    sPfxSlot = 0;
    gCoopKeepRadarMarks = false;
    for (i = 0; i < ARRAY_COUNT(gRadarMarks); i++) {
        gRadarMarks[i].enabled = false;
    }
}

// The shared list: opened before the radio, closed after the status screens
static void Coop_VrSharedBegin(void) {
    sVrSharedStart = gMasterDisp;
    gMasterDisp = sVrSharedDisp[gSysFrameCount % 2];
}

static void Coop_VrSharedEnd(void) {
    Gfx* shared = sVrSharedDisp[gSysFrameCount % 2];

    gSPEndDisplayList(gMasterDisp++);
    gMasterDisp = sVrSharedStart;
    gSPDisplayList(gMasterDisp++, shared);
    gSPDisplayList(sVrMonitorTail++, shared);
}

// The end of the monitor's frame: the circular wipe over the whole window, the final post effects
static void Coop_VrMonitorEnd(void) {
    Gfx* savedMasterDisp = gMasterDisp;

    gMasterDisp = sVrMonitorTail;
    gVrBuildingMonitor = true;
    Wipe_Draw(WIPE_CIRCULAR, gCircleWipeFrame);
    gsSPPostFx(gMasterDisp++, 2);
    gSPEndDisplayList(gMasterDisp++);
    gVrBuildingMonitor = false;
    gMasterDisp = savedMasterDisp;
    sVrMonitorTail = NULL;
}

void Game_Update(void) {
    s32 i;
    u8 partialFill;
    u8 soundMode;
    bool coopSplit = false;
    bool coopVr = false;

    // @coop: gamepad 1 drives Player 1 and gamepad 2 drives Player 2 while split-screen co-op is switched on
    // (a co-op level in progress keeps its controllers even if co-op is switched off mid-mission)
    // (@lan: with a copy of the game for everybody, all gamepads here are this copy's one player's)
    Coop_AssignGamepads(!CoopNet_IsOn() && ((CVarGetInteger("gCoopSplitscreen", 0) == 1) || gCoopMode));

    // @coop: test mode, only when the STARSHIP_COOP_AUTOTEST environment variable is set: skip the menus and go
    // straight into Corneria, so the split screen can be checked without anyone at the controls
    {
        static bool sCoopAutotestDone = false;
        if (!sCoopAutotestDone && (gGameState == GSTATE_TITLE) && (getenv("STARSHIP_COOP_AUTOTEST") != NULL) &&
            !CoopNet_IsWaiting()) {
            sCoopAutotestDone = true;
            CoopTest_StartLevel(); // see CoopTest.c for the level names
        }
        CoopTest_Monitor();
    }

    // @port: @event: Call GamePreUpdateEvent
    CALL_EVENT(GamePreUpdateEvent);

    Game_SetGameState();

    // @coop: split-screen only lasts while a level is being played
    if (gCoopMode && (gGameState != GSTATE_PLAY)) {
        gCoopMode = false;
        gCoopHidden[1] = gCoopHidden[2] = gCoopHidden[3] = true;
        gCamCount = 1;
    }

    if (gGameStandby) {
        Game_InitStandbyDL(&gUnkDisp1);
        gGameStandby = false;
        return;
    }

    Game_InitMasterDL(&gUnkDisp1);
    Game_SetScene();

    if (Game_ChangeScene() != true) {
        Lib_InitPerspective(&gUnkDisp1);
        Game_InitViewport(&gUnkDisp1, gCamCount, 0);

        if (gNextGameStateTimer != 0) {
            gNextGameStateTimer--;
        }

        switch (gGameState) {
            case GSTATE_BOOT:
                gNextGameStateTimer = 2;
                gGameState++;
                break;

            case GSTATE_BOOT_WAIT:
                if (gNextGameStateTimer == 0) {
                    gGameState++;
                }
                break;

            case GSTATE_SHOW_LOGO:
                RCP_SetupDL(&gMasterDisp, SETUPDL_76_OPTIONAL);
                gDPSetPrimColor(gMasterDisp++, 0x00, 0x00, 255, 255, 255, 255);
                Lib_TextureRect_IA8(&gMasterDisp, gNintendoLogo, 128, 74, 100.0f, 86.0f, 1.0f, 1.0f);
                gGameState++;
                break;

            case GSTATE_CHECK_SAVE:
                if (Save_Read() != 0) {
#ifdef AVOID_UB
                    gSaveFile.save = gDefaultSave;
                    gSaveFile.backup = gDefaultSave;
#else
                    gSaveFile = *((SaveFile*) &gDefaultSave);
#endif
                    Save_Write();
                }
                gGameState++;
                Timer_CreateTask(MSEC_TO_CYCLES(1000), Timer_Increment, (s32*) &gGameState, 1);
                /* fallthrough */
            case GSTATE_LOGO_WAIT:
                RCP_SetupDL(&gMasterDisp, SETUPDL_76_OPTIONAL);
                gDPSetPrimColor(gMasterDisp++, 0x00, 0x00, 255, 255, 255, 255);
                Lib_TextureRect_IA8(&gMasterDisp, gNintendoLogo, 128, 74, 100.0f, 86.0f, 1.0f, 1.0f);
                break;

            case GSTATE_START:
                gGameState = GSTATE_INIT;
                gSceneId = SCENE_TITLE;
                gSceneSetup = 0;
                break;

            case GSTATE_INIT:
                gGameState = GSTATE_TITLE;
                gTitleState = 1;
                gClearPlayerInfo = true;
                Memory_FreeAll();
                Play_ClearObjectData();
                gCamCount = 1;
                gLifeCount[0] = 2;
                gPathProgress = 0.0f;
                D_hud_8016170C = gCsFrameCount = gShowLevelClearStatusScreen = gLevelStartStatusScreenTimer =
                    gLevelClearScreenTimer = gVsMatchState = gVersusMode = gTitleState = gStarCount = gMapState =
                        gPlayState = gOptionMenuStatus = gDrawMode = gShowBossHealth = gShowHud = gBgColor =
                            gFillScreenAlpha = 0;
                gNextGameState = D_ctx_80177C94 = D_ctx_80177CAC = D_ctx_80177CB4 = D_ctx_80177CBC = D_ctx_80177CC4 =
                    D_ctx_80177C9C = D_ctx_80177CA4 = D_play_80161A5C = gLastGameState = GSTATE_NONE;
#ifdef MODS_BOOT_STATE
                gNextGameState = MODS_BOOT_STATE;
#endif
                CVarSetFloat("gMainMusicVolume", gSaveFile.save.data.musicVolume / 100.0f);
                CVarSetFloat("gVoiceVolume", gSaveFile.save.data.voiceVolume / 100.0f);
                CVarSetFloat("gSFXMusicVolume", gSaveFile.save.data.sfxVolume / 100.0f);
                for (i = 0; i < 4; i++) {
                    gBoostButton[i] = L_CBUTTONS;
                    gBrakeButton[i] = D_CBUTTONS;
                    gShootButton[i] = A_BUTTON;
                    gBombButton[i] = B_BUTTON;

                    D_ctx_80177958[i] = 1.0f;

                    D_ctx_80177858[i] = 3;
                    gPlayerForms[i] = FORM_ARWING;
                    gShowReticles[i] = true;
                    gPlayerGlareAlphas[i] = 0;
                }

                gVersusStage = 0;
                gVsPointsToWin = 3;
                gBlurAlpha = 255;
                for (i = 0; i < ARRAY_COUNT(gLeveLClearStatus); i++) {
                    gLeveLClearStatus[i] = 0;
                }

                gExpertMode = false;
                gOptionSoundMode = gSaveFile.save.data.soundMode;
                switch (gOptionSoundMode) {
                    case OPTIONSOUND_STEREO:
                        soundMode = SOUNDMODE_STEREO;
                        break;
                    case OPTIONSOUND_MONO:
                        soundMode = SOUNDMODE_MONO;
                        break;
                    case OPTIONSOUND_HEADSET:
                        soundMode = SOUNDMODE_HEADSET;
                        break;
                    default:
                        gOptionSoundMode = OPTIONSOUND_STEREO;
                        soundMode = SOUNDMODE_STEREO;
                        break;
                }
                SEQCMD_SET_SOUND_MODE(soundMode);
                gVolumeSettings[AUDIO_TYPE_MUSIC] = gSaveFile.save.data.musicVolume;
                gVolumeSettings[AUDIO_TYPE_VOICE] = gSaveFile.save.data.voiceVolume;
                gVolumeSettings[AUDIO_TYPE_SFX] = gSaveFile.save.data.sfxVolume;
                if (gVolumeSettings[AUDIO_TYPE_MUSIC] > 99) {
                    gVolumeSettings[AUDIO_TYPE_MUSIC] = 99;
                }
                if (gVolumeSettings[AUDIO_TYPE_VOICE] > 99) {
                    gVolumeSettings[AUDIO_TYPE_VOICE] = 99;
                }
                if (gVolumeSettings[AUDIO_TYPE_SFX] > 99) {
                    gVolumeSettings[AUDIO_TYPE_SFX] = 99;
                }
                Audio_SetVolume(AUDIO_TYPE_MUSIC, gVolumeSettings[AUDIO_TYPE_MUSIC]);
                Audio_SetVolume(AUDIO_TYPE_VOICE, gVolumeSettings[AUDIO_TYPE_VOICE]);
                Audio_SetVolume(AUDIO_TYPE_SFX, gVolumeSettings[AUDIO_TYPE_SFX]);
                break;

            case GSTATE_TITLE:
                OvlMenu_CallFunction(OVLCALL_TITLE_UPDATE, NULL);
                break;
            case GSTATE_MENU:
                OvlMenu_CallFunction(OVLCALL_OPTION_UPDATE, NULL);
                break;
            case GSTATE_MAP:
                Map_Main();
                break;
            case GSTATE_VS_INIT:
                Versus_StartMatch();
                break;
            case GSTATE_PLAY:
                Play_Main();
                break;
            case GSTATE_GAME_OVER:
                OvlMenu_CallFunction(OVLCALL_GAME_OVER_UPDATE, NULL);
                break;
            case GSTATE_ENDING:
                gDrawMode = DRAW_ENDING;
                Ending_Main();
                break;
            default:
                break;
        }

        coopSplit = Coop_SplitActive();
        // @vrcoop: with a headset, Player 1 flies in it and the others are on the monitor
        // (@lan: unless everybody has a copy of the game)
        coopVr = coopSplit && VR_IsActive() && !CoopNet_IsOn();
        gVrMonitorDisp = NULL;
        sVrMonitorTail = NULL;
        // @coop: the Player 2 window stays open (black) between levels while that layout is chosen; it closes when
        // another layout is picked or split screen is turned off. Coop_DrawSplitScreen points it at Player 2's view.
        Coop_IdleExtraWindows();
        // Frame smoothing stays on in co-op (each view is recorded in its own group)
        gCoopNoInterpolation = false;

        if (coopVr) {
            Coop_DrawVrSplit();
        } else if (coopSplit && VR_IsActive()) {
            Coop_DrawVrOwn(CoopNet_OwnPlayer());
        } else if (coopSplit) {
            // @coop: each player's view is drawn as a whole 4:3 game frame, then shown side by side
            Coop_DrawSplitScreen(0);
        } else {
            Game_Draw(0);
            if (gGameState == GSTATE_TITLE) {
                // @coop: credit on the title screen
                RCP_SetupDL(&gMasterDisp, SETUPDL_83);
                gDPSetPrimColor(gMasterDisp++, 0, 0, 255, 255, 255, 255);
                Graphics_DisplaySmallText(OTRGetRectDimensionFromLeftEdge(4.0f), 228, 1.0f, 1.0f,
                                          "CO-OP UNLEASHED BY RIONRAGE");
            }
        }

        if (coopSplit) {
            // drawn above
        } else if (gCamCount == 2) {
            Game_InitViewport(&gMasterDisp, gCamCount, 1);
            Game_Draw(1);
            gDPPipeSync(gMasterDisp++);
            gDPSetScissor(gMasterDisp++, G_SC_NON_INTERLACE, SCREEN_MARGIN, SCREEN_MARGIN, SCREEN_WIDTH - SCREEN_MARGIN,
                          SCREEN_HEIGHT - SCREEN_MARGIN);
        } else if ((gCamCount == 4) && (gDrawMode != DRAW_NONE)) {
            Game_InitViewport(&gMasterDisp, gCamCount, 3);
            Game_Draw(3);
            Game_InitViewport(&gMasterDisp, gCamCount, 2);
            Game_Draw(2);
            Game_InitViewport(&gMasterDisp, gCamCount, 1);
            Game_Draw(1);
            if (gVersusMode && (gGameState == GSTATE_PLAY)) {
                Pfx_MarkScene(); // (all four scenes, see Versus_SetAside)
                sPfxViewDone = true;
                Versus_DrawOnTop();
            }
            gDPPipeSync(gMasterDisp++);
            gDPSetScissor(gMasterDisp++, G_SC_NON_INTERLACE, SCREEN_MARGIN, SCREEN_MARGIN, SCREEN_WIDTH - SCREEN_MARGIN,
                          SCREEN_HEIGHT - SCREEN_MARGIN);
            gDPSetColorDither(gMasterDisp++, G_CD_NOISE);
            gDPSetAlphaDither(gMasterDisp++, G_AD_NOISE);
            gDPSetCycleType(gMasterDisp++, G_CYC_1CYCLE);
            gDPSetCombineMode(gMasterDisp++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
            gDPSetRenderMode(gMasterDisp++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
            gDPSetPrimColor(gMasterDisp++, 0x00, 0x00, 0, 0, 0, 0);
            gDPFillRectangle(gMasterDisp++, SCREEN_WIDTH / 2 - 2 - 1, SCREEN_MARGIN, SCREEN_WIDTH / 2 + 2,
                             SCREEN_HEIGHT - SCREEN_MARGIN);
            gDPFillRectangle(gMasterDisp++, SCREEN_MARGIN, SCREEN_HEIGHT / 2 - 2 - 1, SCREEN_WIDTH - SCREEN_MARGIN,
                             SCREEN_HEIGHT / 2 + 2);

            if (gLevelType == LEVELTYPE_PLANET) {
                gDPSetPrimColor(gMasterDisp++, 0x00, 0x00, 0, 0, 0, 255);
            } else {
                gDPSetPrimColor(gMasterDisp++, 0x00, 0x00, 100, 100, 255, 255);
            }
            gDPFillRectangle(gMasterDisp++, SCREEN_WIDTH / 2 - 1 - 1, SCREEN_MARGIN, SCREEN_WIDTH / 2 + 1,
                             SCREEN_HEIGHT - SCREEN_MARGIN);
            gDPFillRectangle(gMasterDisp++, SCREEN_MARGIN, SCREEN_HEIGHT / 2 - 1 - 1, SCREEN_WIDTH - SCREEN_MARGIN,
                             SCREEN_HEIGHT / 2 + 1);

            HUD_8008CB8C();
        }

        // Post effects on the finished 3D scene, before the HUD (split screen does this inside each view)
        if (!coopSplit && ((gGameState == GSTATE_PLAY) || (gGameState == GSTATE_ENDING)) && (gDrawMode != DRAW_NONE) &&
            !sPfxViewDone) {
            Pfx_MarkScene();
        }
        sPfxViewDone = false;

        partialFill = false;

        if (coopVr) {
            Coop_VrSharedBegin();
        }
        if (VR_Showing() != VR_SHOWS_AROUND) {
            // @ar: the HUD's parts with depth would stand somewhere in the scene: all of it is flat, in the window or on
            // the miniature's panel
            gSPVRScreen(gMasterDisp++, 1);
        }
        if (coopSplit) {
            // @coop: the radio and boss health are shared, drawn once across the middle of the screen.
            // Each player's own HUD was drawn inside their view.
            Stereo_Mark(STEREO_HUD);
            Radio_Draw();
            HUD_RadioDamage_DrawShared();
            CALL_CANCELLABLE_EVENT(DrawBossHealthHUDEvent) {
                HUD_DrawBossHealth();
            }
        } else if ((gCamCount == 1) || gCoopMode) {
            Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), 0,
                                   OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH - 1), SCREEN_HEIGHT - 1,
                                   gPlayerGlareReds[0], gPlayerGlareGreens[0], gPlayerGlareBlues[0],
                                   gPlayerGlareAlphas[0]);
            if ((gDrawMode == DRAW_PLAY) || (gDrawMode == DRAW_ENDING)) {
                Stereo_Mark(STEREO_HUD);
                Radio_Draw();
                if (gShowHud) {
                    HUD_Draw();
                    CALL_CANCELLABLE_EVENT(DrawEdgeArrowsHUDEvent) {
                        HUD_EdgeArrows_Update();
                    }
                }
                CALL_CANCELLABLE_EVENT(DrawBossHealthHUDEvent) {
                    HUD_DrawBossHealth();
                }
            }
        } else {
            for (i = 0; i < gCamCount; i++) {
                if (gPlayer[i].dmgEffectTimer != 0) {

                    Graphics_FillRectangle(&gMasterDisp, sVsCameraULx[i], sVsCameraULy[i], sVsCameraLRx[i],
                                           sVsCameraLRy[i], gFillScreenRed, gFillScreenGreen, gFillScreenBlue,
                                           gFillScreenAlpha);
                    partialFill = true;
                } else {
                    Graphics_FillRectangle(&gMasterDisp, sVsCameraULx[i], sVsCameraULy[i], sVsCameraLRx[i],
                                           sVsCameraLRy[i], gPlayerGlareReds[i], gPlayerGlareGreens[i],
                                           gPlayerGlareBlues[i], gPlayerGlareAlphas[i]);
                }
            }
        }

        Background_dummy_80040CDC();
        HUD_DrawStatusScreens();
        AllRange_DrawCountdown();
        Stereo_Mark(STEREO_FLAT);

        if ((gGameState == GSTATE_PLAY) && gVersusMode) {
            Versus_Draw();
        }
        if (coopVr) {
            Coop_VrSharedEnd();
        }
        if (VR_Showing() != VR_SHOWS_AROUND) {
            gSPVRScreen(gMasterDisp++, 0);
        }
        // @ar: around a miniature is no picture that could be filled. When the game fades to or from black, the
        // miniature itself comes or goes. Flashes of light (bombs, a boss's explosion or its beam) and the red of a hit
        // don't show
        VR_SetMiniatureShare(((gFillScreenRed | gFillScreenGreen | gFillScreenBlue) == 0)
                                 ? 1.0f - CLAMP(gFillScreenAlpha, 0, 255) / 255.0f
                                 : 1.0f);

        Wipe_Draw(WIPE_CIRCULAR, gCircleWipeFrame);

        // (split screen draws it inside each view, see Coop_DrawView)
        if (!partialFill && !coopSplit) {
            Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), 0,
                                   OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH), SCREEN_HEIGHT, gFillScreenRed,
                                   gFillScreenGreen, gFillScreenBlue, gFillScreenAlpha);
        }
        // Screens without a 3D scene (title, map, menus) still get the colour grading, vignette and grain; then the
        // final post effects (scanlines) over the whole picture
        if (!sPfxSceneMarked) {
            gsSPPostFx(gMasterDisp++, 3);
        }
        sPfxSceneMarked = false;
        gsSPPostFx(gMasterDisp++, 2);
        if (coopVr) {
            Coop_VrMonitorEnd();
        }
        Audio_dummy_80016A50();

        // @port: @event: Call GamePostUpdateEvent
        CALL_EVENT(GamePostUpdateEvent);

        gLastPathTexScroll = gPathTexScroll;
    }
}

#if MODS_FPS_COUNTER == 1
#include "../mods/fpscounter.c"
#endif
#if MODS_RAM_MOD == 1
#include "../mods/object_ram.c"
#endif
#if MODS_SPAWNER == 1
#include "../mods/spawner.c"
#endif

Actor* Game_SpawnActor(ObjectId objId) {
    Actor* actor = &gActors[0];
    s32 i;

    for (i = 0; i < ARRAY_COUNT(gActors); i++, actor++) {
        if (actor->obj.status == OBJ_FREE) {
            Actor_Initialize(actor);
            actor->obj.status = OBJ_INIT;
            actor->obj.id = objId;
            Object_SetInfo(&actor->info, actor->obj.id);
            break;
        }
    }
    if (i == ARRAY_COUNT(gActors)) {
        actor = NULL;
    }
    return actor;
}
