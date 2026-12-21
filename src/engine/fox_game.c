#include "prevent_bss_reordering.h"
#include "global.h"
#include "sf64dma.h"
#include "assets/ast_logo.h"
#include "mods.h"
#include "port/interpolation/FrameInterpolation.h"
#include "port/hooks/list/EngineEvent.h"
#include "port/mods/PortEnhancements.h"
#include <stdlib.h>
#include "port/vr/vr.h"
#include "vr_menu.h"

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

void Game_Draw(s32 playerNum) {
    FrameInterpolation_StartRecord();
    switch (gDrawMode) {
        case DRAW_NONE:
            break;
        case DRAW_TITLE:
            Background_DrawStarfield();
            OvlMenu_CallFunction(OVLCALL_TITLE_DRAW, NULL);
            break;
        case DRAW_OPTION:
            Background_DrawStarfield();
            OvlMenu_CallFunction(OVLCALL_OPTION_DRAW, NULL);
            break;
        case DRAW_MAP:
            Background_DrawStarfield();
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
            Background_DrawStarfield();
            gPlayerNum = playerNum;
            Ending_Draw();
            break;
    }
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
void HUD_CoopPlayer2_Draw(void);

static s32 sCoopFb[2] = { -1, -1 };

static bool Coop_SplitActive(void) {
    return gCoopMode && (gCamCount == 2) && (gGameState == GSTATE_PLAY) && (gDrawMode == DRAW_PLAY);
}

// toScreen (VR co-op's Player 1): straight into the frame being rendered, laid out like a one-player frame, instead of
// into the view's own off-screen frame
static void Coop_DrawView(s32 view, bool toScreen) {
    // While Player 2 is waiting to (re)spawn, their half shows Player 1's view
    s32 camPlayer = ((view == 1) && gCoopP2Hidden) ? 0 : view;
    // Drawing a busy scene can leave matrices on the stacks. Unwind after each view so two views never use more
    // stack than one; otherwise the stack runs off its end and corrupts memory.
    Matrix* savedGfxMatrix = gGfxMatrix;
    Matrix* savedCalcMatrix = gCalcMatrix;

    if (toScreen) {
        // already drawing into it
    } else if ((view == 0) && (CVarGetInteger("gCoopDebugDirect", 0) == 1)) {
        // TEMP debug: gCoopDebugDirect draws view 0 straight to the screen instead of into its off-screen frame
        gsSPResetFB(gMasterDisp++);
    } else {
        gsSPSetFB(gMasterDisp++, sCoopFb[view]);
    }
    gCoopForce43 = !toScreen;

    Game_InitMasterDL(&gMasterDisp);
    Lib_InitPerspective(&gMasterDisp);
    Game_InitFullViewport();
    gSPViewport(gMasterDisp++, gViewport++);

    gPlayerNum = camPlayer;
    Display_Update();

    // Across the whole view, as in one-player play: wider than 4:3 in the wide layouts and in VR
    Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), 0,
                           OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH - 1), SCREEN_HEIGHT - 1,
                           gPlayerGlareReds[camPlayer], gPlayerGlareGreens[camPlayer], gPlayerGlareBlues[camPlayer],
                           gPlayerGlareAlphas[camPlayer]);

    if (gShowHud) {
        if (view == 0) {
            gPlayerNum = 0;
            HUD_Draw();
            // VR: as in one-player VR, Hide HUD (gVRHideHud) and the open VR options menu hide the edge arrows too
            if (!(vr_is_active() && (VrMenu_IsOpen() || (CVarGetInteger("gVRHideHud", 0) != 0)))) {
                CALL_CANCELLABLE_EVENT(DrawEdgeArrowsHUDEvent) {
                    HUD_EdgeArrows_Update();
                }
            }
        } else if (!gCoopP2Hidden) {
            HUD_CoopPlayer2_Draw();
        }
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
}

extern void gfx_set_framebuffer_wide(int fb, bool wide);
extern void gfx_resize_framebuffer(int fb, uint32_t native_width, uint32_t native_height);
extern int FrameInterpolation_GetPathDepth(void);
extern void FrameInterpolation_SetPathDepth(int depth);

// @coop: gCoopLayout values
#define COOP_LAYOUT_SIDE_BY_SIDE 0 // two 4:3 views side by side, letterboxed
#define COOP_LAYOUT_OVER_UNDER 1   // Player 1 on top, Player 2 below, each the full window width
#define COOP_LAYOUT_OVER_UNDER_169 2 // Player 1 on top, Player 2 below, each 16:9, pillarboxed
#define COOP_LAYOUT_TWO_WINDOWS 3    // Player 1 in this window, Player 2 in a window of its own, both 16:9

extern int gCoopSecondWindowFb; // read by the renderer: the frame the Player 2 window shows (-1 hidden, -2 black)

// Size of a 16:9 view as large as fits the whole window, in the game's square 320x240 units
static void Coop_GetFull169ViewSize(f32 aspect, f32* viewW, f32* viewH) {
    *viewH = SCREEN_HEIGHT;
    *viewW = *viewH * (16.0f / 9.0f);
    if (*viewW > SCREEN_HEIGHT * aspect) {
        *viewW = SCREEN_HEIGHT * aspect;
        *viewH = *viewW * (9.0f / 16.0f);
    }
}

static s32 sCoopFbLayout[2] = { -1, -1 };
static f32 sCoopFbWindowAspect = 0.0f;

// Size of one 16:9 view in the game's square 320x240 units: as big as fits two stacked in the window
static void Coop_Get169ViewSize(f32 aspect, f32* viewW, f32* viewH) {
    *viewH = SCREEN_HEIGHT / 2.0f;
    *viewW = *viewH * (16.0f / 9.0f);
    if (*viewW > SCREEN_HEIGHT * aspect) {
        *viewW = SCREEN_HEIGHT * aspect;
        *viewH = *viewW * (9.0f / 16.0f);
    }
}

static void Coop_DrawSplitScreen(void) {
    f32 aspect;
    f32 viewW;
    f32 viewH;
    s32 view;
    s32 layout = CVarGetInteger("gCoopLayout", COOP_LAYOUT_SIDE_BY_SIDE);
    bool debugDirect = (layout == COOP_LAYOUT_SIDE_BY_SIDE) && (CVarGetInteger("gCoopDebugDirect", 0) == 1);

    if ((layout != COOP_LAYOUT_OVER_UNDER) && (layout != COOP_LAYOUT_OVER_UNDER_169) &&
        (layout != COOP_LAYOUT_TWO_WINDOWS)) {
        layout = COOP_LAYOUT_SIDE_BY_SIDE;
    }

    aspect = GameEngine_GetAspectRatio();

    // Make (or resize, after a layout change) the two off-screen frames, sized to exactly the pixels each view covers
    // so it is copied 1:1 and stays sharp. The frames follow the window when it is resized.
    if ((sCoopFb[0] < 0) || (sCoopFbLayout[0] != layout) ||
        ((layout != COOP_LAYOUT_OVER_UNDER) && (fabsf(sCoopFbWindowAspect - aspect) > 0.01f))) {
        u32 nativeW;
        u32 nativeH;

        sCoopFbWindowAspect = aspect;
        if (layout == COOP_LAYOUT_OVER_UNDER) {
            // Full width, half height
            nativeW = SCREEN_WIDTH;
            nativeH = SCREEN_HEIGHT * 2;
        } else if ((layout == COOP_LAYOUT_OVER_UNDER_169) || (layout == COOP_LAYOUT_TWO_WINDOWS)) {
            f32 v169W;
            f32 v169H;

            if (layout == COOP_LAYOUT_TWO_WINDOWS) {
                Coop_GetFull169ViewSize(aspect, &v169W, &v169H);
            } else {
                Coop_Get169ViewSize(aspect, &v169W, &v169H);
            }
            // The window is SCREEN_HEIGHT * aspect units wide; a view covers v169W of them, and v169H of 240
            nativeW = (u32) (SCREEN_WIDTH * (SCREEN_HEIGHT * aspect) / v169W);
            nativeH = (u32) (SCREEN_HEIGHT * SCREEN_HEIGHT / v169H);
        } else {
            f32 sideW = (aspect <= 8.0f / 3.0f) ? (120.0f * aspect) : 320.0f;
            f32 sideH = (aspect <= 8.0f / 3.0f) ? (90.0f * aspect) : 240.0f;
            // A view covers this fraction of the window's width and height:
            f32 fracW = (sideW * (4.0f / 3.0f) / aspect) / SCREEN_WIDTH;
            f32 fracH = sideH / SCREEN_HEIGHT;

            nativeW = (u32) (SCREEN_WIDTH / fracW);
            nativeH = (u32) (SCREEN_HEIGHT / fracH);
        }
        for (view = 0; view < 2; view++) {
            if (sCoopFb[view] < 0) {
                sCoopFb[view] = gfx_create_framebuffer(SCREEN_WIDTH, SCREEN_HEIGHT, nativeW, nativeH, true);
            } else {
                gfx_resize_framebuffer(sCoopFb[view], nativeW, nativeH); // they are never freed, so use them again
            }
            gfx_set_framebuffer_wide(sCoopFb[view], layout != COOP_LAYOUT_SIDE_BY_SIDE);
            sCoopFbLayout[view] = layout;
        }
    }

    // While drawing a view the game sees that view's shape: 4:3, or a strip twice as wide as the window
    if (layout == COOP_LAYOUT_OVER_UNDER) {
        gCoopViewAspect = aspect * 2.0f;
    } else if ((layout == COOP_LAYOUT_OVER_UNDER_169) || (layout == COOP_LAYOUT_TWO_WINDOWS)) {
        gCoopViewAspect = 16.0f / 9.0f;
    } else {
        gCoopViewAspect = 0.0f;
    }
    // Frame smoothing: both views go in one recording, each in its own group, so every matrix is only ever matched
    // with the same view's matrix from the previous frame
    FrameInterpolation_StartRecord();
    for (view = 0; view < 2; view++) {
        s32 depth = FrameInterpolation_GetPathDepth();

        FrameInterpolation_RecordOpenChild("CoopView", view);
        gCoopKeepRadarMarks = (view == 0); // Player 2's radar needs the same marks
        Coop_DrawView(view, false);
        // Back to where this view started, whatever the game's drawing opened or closed inside it
        FrameInterpolation_SetPathDepth(depth);
    }
    FrameInterpolation_StopRecord();
    gCoopViewAspect = 0.0f;
    gCoopKeepRadarMarks = false;
    // Both radars are drawn: clear the marks now (even if Player 2's radar wasn't shown)
    for (view = 0; view < ARRAY_COUNT(gRadarMarks); view++) {
        gRadarMarks[view].enabled = false;
    }

    gsSPResetFB(gMasterDisp++);

    Game_InitFullViewport();
    gSPViewport(gMasterDisp++, gViewport++);
    gDPPipeSync(gMasterDisp++);
    gDPSetScissor(gMasterDisp++, G_SC_NON_INTERLACE, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    if (!debugDirect) {
        Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), 0,
                               OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH), SCREEN_HEIGHT, 0, 0, 0, 255);
    }

    gDPPipeSync(gMasterDisp++);
    gDPSetCycleType(gMasterDisp++, G_CYC_1CYCLE);
    // No dithering or noise when copying the finished views to the screen; it washes the picture out
    gDPSetColorDither(gMasterDisp++, G_CD_DISABLE);
    gDPSetAlphaDither(gMasterDisp++, G_AD_DISABLE);
    gDPSetRenderMode(gMasterDisp++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    // Colour straight from the view's frame, alpha forced to fully opaque
    gDPSetCombineLERP(gMasterDisp++, 0, 0, 0, TEXEL0, 0, 0, 0, 1, 0, 0, 0, TEXEL0, 0, 0, 0, 1);
    gDPSetTextureFilter(gMasterDisp++, G_TF_BILERP);

    // The Player 2 window shows Player 2's frame (the renderer picks it up at the end of the frame)
    gCoopSecondWindowFb = (layout == COOP_LAYOUT_TWO_WINDOWS) ? sCoopFb[1] : -1;

    if (layout == COOP_LAYOUT_TWO_WINDOWS) {
        f32 v169W;
        f32 v169H;
        s32 x0;
        s32 x1;
        s32 y0;
        s32 y1;

        // Player 1's view only, 16:9, as large as the window allows
        Coop_GetFull169ViewSize(aspect, &v169W, &v169H);
        x0 = (s32) ((SCREEN_WIDTH / 2.0f - v169W / 2.0f) * 4.0f);
        x1 = (s32) ((SCREEN_WIDTH / 2.0f + v169W / 2.0f) * 4.0f);
        y0 = (s32) ((SCREEN_HEIGHT / 2.0f - v169H / 2.0f) * 4.0f);
        y1 = (s32) ((SCREEN_HEIGHT / 2.0f + v169H / 2.0f) * 4.0f);
        gDPSetTextureImageFB(gMasterDisp++, G_IM_FMT_RGBA, G_IM_SIZ_16b, SCREEN_WIDTH, sCoopFb[0]);
        gDPImageRectangle(gMasterDisp++, x0, y0, 0, 0, x1, y1, SCREEN_WIDTH, SCREEN_HEIGHT, G_TX_RENDERTILE,
                          SCREEN_WIDTH, SCREEN_HEIGHT);
    } else if (layout == COOP_LAYOUT_OVER_UNDER_169) {
        f32 v169W;
        f32 v169H;
        s32 x0;
        s32 x1;

        Coop_Get169ViewSize(aspect, &v169W, &v169H);
        x0 = (s32) ((SCREEN_WIDTH / 2.0f - v169W / 2.0f) * 4.0f);
        x1 = (s32) ((SCREEN_WIDTH / 2.0f + v169W / 2.0f) * 4.0f);
        for (view = 0; view < 2; view++) {
            s32 y0 = (s32) (((view == 0) ? (SCREEN_HEIGHT / 2.0f - v169H) : (SCREEN_HEIGHT / 2.0f)) * 4.0f);
            s32 y1 = (s32) (((view == 0) ? (SCREEN_HEIGHT / 2.0f) : (SCREEN_HEIGHT / 2.0f + v169H)) * 4.0f);

            gDPSetTextureImageFB(gMasterDisp++, G_IM_FMT_RGBA, G_IM_SIZ_16b, SCREEN_WIDTH, sCoopFb[view]);
            gDPImageRectangle(gMasterDisp++, x0, y0, 0, 0, x1, y1, SCREEN_WIDTH, SCREEN_HEIGHT, G_TX_RENDERTILE,
                              SCREEN_WIDTH, SCREEN_HEIGHT);
        }
        // Thin divider between the two views
        Graphics_FillRectangle(&gMasterDisp, x0 / 4, SCREEN_HEIGHT / 2 - 1, x1 / 4, SCREEN_HEIGHT / 2 + 1, 0, 0, 0,
                               255);
    } else if (layout == COOP_LAYOUT_OVER_UNDER) {
        s32 x0 = OTRGetRectDimensionFromLeftEdge(0) * 4;
        s32 x1 = OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH) * 4;

        for (view = 0; view < 2; view++) {
            s32 y0 = (view == 0) ? 0 : (SCREEN_HEIGHT / 2) * 4;
            s32 y1 = (view == 0) ? (SCREEN_HEIGHT / 2) * 4 : SCREEN_HEIGHT * 4;

            gDPSetTextureImageFB(gMasterDisp++, G_IM_FMT_RGBA, G_IM_SIZ_16b, SCREEN_WIDTH, sCoopFb[view]);
            gDPImageRectangle(gMasterDisp++, x0, y0, 0, 0, x1, y1, SCREEN_WIDTH, SCREEN_HEIGHT, G_TX_RENDERTILE,
                              SCREEN_WIDTH, SCREEN_HEIGHT);
        }
        // Thin divider between the two views
        Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), SCREEN_HEIGHT / 2 - 1,
                               OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH), SCREEN_HEIGHT / 2 + 1, 0, 0, 0, 255);
    } else {
        s32 y0;
        s32 y1;

        // Two 4:3 views side by side, as large as the window allows, centered and letterboxed.
        // viewW is in the game's 4:3 x space (widened to the window), viewH in its 240-high y space.
        if (aspect <= 8.0f / 3.0f) {
            viewW = 120.0f * aspect;
            viewH = 90.0f * aspect;
        } else {
            viewW = 320.0f;
            viewH = 240.0f;
        }
        y0 = (s32) ((120.0f - viewH / 2.0f) * 4.0f);
        y1 = (s32) ((120.0f + viewH / 2.0f) * 4.0f);

        for (view = debugDirect ? 1 : 0; view < 2; view++) {
            s32 x0 = (s32) (((view == 0) ? (160.0f - viewW) : 160.0f) * 4.0f);
            s32 x1 = (s32) (((view == 0) ? 160.0f : (160.0f + viewW)) * 4.0f);

            gDPSetTextureImageFB(gMasterDisp++, G_IM_FMT_RGBA, G_IM_SIZ_16b, SCREEN_WIDTH, sCoopFb[view]);
            gDPImageRectangle(gMasterDisp++, x0, y0, 0, 0, x1, y1, SCREEN_WIDTH, SCREEN_HEIGHT, G_TX_RENDERTILE,
                              SCREEN_WIDTH, SCREEN_HEIGHT);
        }
        // Thin divider between the two views
        Graphics_FillRectangle(&gMasterDisp, 159, y0 / 4, 161, y1 / 4, 0, 0, 0, 255);
    }
}

// @vrcoop: VR co-op. Player 1 flies in the headset: their view is drawn straight into the frame the headset's eye
// passes render, just like a one-player VR frame (stereo, the HUD plane, the sky dome, the VR menus). Player 2 plays on
// the desktop window: their view is a flat 16:9 frame, built into a list of its own with the game's VR touches held off
// (vr_set_game_suppressed). The renderer runs that list once per game frame after the eye passes and shows the frame in
// the desktop window (GameEngine::RunCommands). The screen layout setting isn't used.
#define COOP_LAYOUT_VR 100 // sCoopFbLayout: Player 2's frame is sized for the desktop window
Gfx* gCoopVrP2Commands = NULL; // read by the renderer: Player 2's list for this frame, or NULL
int gCoopVrP2Fb = -1;          // read by the renderer: the off-screen frame that list draws into
// Player 2's lists, one per frame like the game's own pools. As big as the main list, which holds both views (and
// more) in the flat layouts.
static Gfx sCoopVrP2Disp[2][ARRAY_COUNT(((GfxPool*) NULL)->masterDL)];
static Gfx* sCoopVrP2Start = NULL;
static Gfx* sCoopVrP2Tail = NULL; // where Player 2's list goes on at the end of the frame; NULL while none is open

void HUD_DisplayCountdown(f32 xPos, f32 yPos, s32* countdown, f32 scale);

static void Coop_DrawVrSplit(void) {
    f32 aspect;
    bool p1Radio;
    bool p1Boss;
    Gfx* savedMasterDisp;
    s32 depth;
    s32 i;

    // Player 2's frame: 16:9, as large as fits the desktop window (whose shape the game sees with VR held off)
    vr_set_game_suppressed(true);
    aspect = GameEngine_GetAspectRatio();
    vr_set_game_suppressed(false);
    if ((sCoopFb[1] < 0) || (sCoopFbLayout[1] != COOP_LAYOUT_VR) || (fabsf(sCoopFbWindowAspect - aspect) > 0.01f)) {
        f32 v169W;
        f32 v169H;
        u32 nativeW;
        u32 nativeH;

        Coop_GetFull169ViewSize(aspect, &v169W, &v169H);
        nativeW = (u32) (SCREEN_WIDTH * (SCREEN_HEIGHT * aspect) / v169W);
        nativeH = (u32) (SCREEN_HEIGHT * SCREEN_HEIGHT / v169H);
        if (sCoopFb[1] < 0) {
            sCoopFb[1] = gfx_create_framebuffer(SCREEN_WIDTH, SCREEN_HEIGHT, nativeW, nativeH, true);
        } else {
            gfx_resize_framebuffer(sCoopFb[1], nativeW, nativeH);
        }
        gfx_set_framebuffer_wide(sCoopFb[1], true);
        sCoopFbLayout[1] = COOP_LAYOUT_VR;
        sCoopFbLayout[0] = -1; // the flat layouts size both frames again when they're back
        sCoopFbWindowAspect = aspect;
    }

    // The shared radio and boss health: as in one-player VR, Player 1 doesn't see the radio while the VR options menu
    // is open, nor the boss health while that menu is open or Hide HUD is on
    p1Radio = !VrMenu_IsOpen();
    p1Boss = !VrMenu_IsOpen() && (CVarGetInteger("gVRHideHud", 0) == 0);

    // Frame smoothing: both views in one recording, each in its own group, as in the flat layouts
    FrameInterpolation_StartRecord();

    // Player 1, straight into the headset's frame
    depth = FrameInterpolation_GetPathDepth();
    FrameInterpolation_RecordOpenChild("CoopView", 0);
    gCoopKeepRadarMarks = true; // Player 2's radar needs the same marks
    Coop_DrawView(0, true);
    FrameInterpolation_SetPathDepth(depth);

    // Player 2, into their own list, with the game's VR touches held off
    savedMasterDisp = gMasterDisp;
    sCoopVrP2Start = gMasterDisp = sCoopVrP2Disp[gSysFrameCount % 2];
    vr_set_game_suppressed(true);
    gCoopViewAspect = 16.0f / 9.0f;
    depth = FrameInterpolation_GetPathDepth();
    FrameInterpolation_RecordOpenChild("CoopView", 1);
    gCoopKeepRadarMarks = false;
    Coop_DrawView(1, false);
    FrameInterpolation_SetPathDepth(depth);
    sCoopVrP2Tail = gMasterDisp;
    gMasterDisp = savedMasterDisp;
    vr_set_game_suppressed(false);

    FrameInterpolation_StopRecord();

    // The shared radio and boss health, outside the recording as in the flat layouts. Player 1's are drawn for real
    // (they move on); Player 2's frame then shows them as they stand, laid out for that frame. While Player 1 doesn't
    // see them, Player 2's are the ones drawn for real, so they still move on.
    if (p1Radio) {
        Radio_Draw();
    }
    if (p1Boss) {
        CALL_CANCELLABLE_EVENT(DrawBossHealthHUDEvent) {
            HUD_DrawBossHealth();
        }
    }
    gMasterDisp = sCoopVrP2Tail;
    vr_set_game_suppressed(true);
    gCoopForce43 = true;
    if (p1Radio) {
        Radio_DrawAgain();
    } else {
        Radio_Draw();
    }
    CALL_CANCELLABLE_EVENT(DrawBossHealthHUDEvent) {
        if (p1Boss) {
            HUD_DrawBossHealthAgain();
        } else {
            HUD_DrawBossHealth();
        }
    }
    gCoopForce43 = false;
    gCoopViewAspect = 0.0f;
    vr_set_game_suppressed(false);
    // The list stays open: Coop_FinishVrP2List adds the overlays drawn at the end of the frame
    sCoopVrP2Tail = gMasterDisp;
    gMasterDisp = savedMasterDisp;

    // Both radars are drawn: clear the marks now (even if Player 2's radar wasn't shown)
    gCoopKeepRadarMarks = false;
    for (i = 0; i < ARRAY_COUNT(gRadarMarks); i++) {
        gRadarMarks[i].enabled = false;
    }
}

// @vrcoop: the end of the frame draws a few overlays over the whole screen (the all-range countdown, the circular wipe,
// the fade). They go in Player 2's frame too, then their list is closed and handed to the renderer.
static void Coop_FinishVrP2List(void) {
    Gfx* savedMasterDisp = gMasterDisp;

    gMasterDisp = sCoopVrP2Tail;
    vr_set_game_suppressed(true);
    gCoopViewAspect = 16.0f / 9.0f;
    gCoopForce43 = true;
    if (gShowAllRangeCountdown && (gPlayState != PLAY_PAUSE)) {
        // The countdown as it stands: AllRange_DrawCountdown has already moved it on this frame
        s32 countdown[3] = { gAllRangeCountdown[0], gAllRangeCountdown[1], gAllRangeCountdown[2] };

        HUD_DisplayCountdown(176.0f, 22.0f, countdown, gAllRangeCountdownScale);
    }
    Wipe_Draw(WIPE_CIRCULAR, gCircleWipeFrame);
    Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), 0,
                           OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH), SCREEN_HEIGHT, gFillScreenRed,
                           gFillScreenGreen, gFillScreenBlue, gFillScreenAlpha);
    gsSPResetFB(gMasterDisp++);
    gSPEndDisplayList(gMasterDisp++);
    gCoopForce43 = false;
    gCoopViewAspect = 0.0f;
    vr_set_game_suppressed(false);
    gMasterDisp = savedMasterDisp;

    gCoopVrP2Commands = sCoopVrP2Start;
    gCoopVrP2Fb = sCoopFb[1];
    sCoopVrP2Tail = NULL;
}

void Game_Update(void) {
    s32 i;
    u8 partialFill;
    u8 soundMode;
    bool coopSplit = false;
    bool coopVr = false;

    // @coop: gamepad 1 drives Player 1 and gamepad 2 drives Player 2 while split-screen co-op is switched on
    Coop_AssignGamepads(CVarGetInteger("gCoopSplitscreen", 0) == 1);

    // @coop: test mode, only when the STARSHIP_COOP_AUTOTEST environment variable is set: skip the menus and go
    // straight into Corneria, so the split screen can be checked without anyone at the controls
    {
        static bool sCoopAutotestDone = false;
        if (!sCoopAutotestDone && (gGameState == GSTATE_TITLE) && (getenv("STARSHIP_COOP_AUTOTEST") != NULL)) {
            sCoopAutotestDone = true;
            Memory_FreeAll();
            Play_ClearObjectData();
            // STARSHIP_COOP_AUTOTEST=katina tests an all-range level instead
            gCurrentLevel = (getenv("STARSHIP_COOP_AUTOTEST")[0] == 'k') ? LEVEL_KATINA : LEVEL_CORNERIA;
            gGameState = GSTATE_PLAY;
            gNextGameStateTimer = 2;
            gPlayState = PLAY_STANDBY;
            gDrawMode = DRAW_NONE;
            gHitCount = 0;
            Play_Setup();
        }
    }

    // @port: @event: Call GamePreUpdateEvent
    CALL_EVENT(GamePreUpdateEvent);

    Game_SetGameState();

    // @coop: split-screen only lasts while a level is being played
    if (gCoopMode && (gGameState != GSTATE_PLAY)) {
        gCoopMode = false;
        gCoopP2Hidden = true;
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
        // @vrcoop: in VR, Player 1 flies in the headset and Player 2's view is the desktop window
        coopVr = coopSplit && vr_is_active();
        gCoopVrP2Commands = NULL;
        sCoopVrP2Tail = NULL;
        // @coop: the Player 2 window stays open (black) between levels while that layout is chosen; it closes when
        // another layout is picked or split screen is turned off. Coop_DrawSplitScreen points it at Player 2's view.
        // There is no Player 2 window in VR.
        gCoopSecondWindowFb = (!vr_is_active() && (CVarGetInteger("gCoopSplitscreen", 0) == 1) &&
                               (CVarGetInteger("gCoopLayout", 0) == COOP_LAYOUT_TWO_WINDOWS))
                                  ? -2
                                  : -1;
        // Frame smoothing stays on in co-op (each view is recorded in its own group)
        gCoopNoInterpolation = false;

        if (coopVr) {
            Coop_DrawVrSplit();
        } else if (coopSplit) {
            // @coop: each player's view is drawn as a whole 4:3 game frame, then shown side by side
            Coop_DrawSplitScreen();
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

        partialFill = false;

        if (coopVr) {
            // @vrcoop: the radio and boss health were drawn in each player's own frame
        } else if (coopSplit) {
            // @coop: the radio and boss health are shared, drawn once across the middle of the screen.
            // Each player's own HUD was drawn inside their view.
            Radio_Draw();
            CALL_CANCELLABLE_EVENT(DrawBossHealthHUDEvent) {
                HUD_DrawBossHealth();
            }
        } else if ((gCamCount == 1) || gCoopMode) {
            Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), 0,
                                   OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH - 1), SCREEN_HEIGHT - 1,
                                   gPlayerGlareReds[0], gPlayerGlareGreens[0], gPlayerGlareBlues[0],
                                   gPlayerGlareAlphas[0]);
            if ((gDrawMode == DRAW_PLAY) || (gDrawMode == DRAW_ENDING)) {
                // VR: Hide HUD (gVRHideHud) and the open VR options menu strip the 2D chrome (edge
                // arrows, boss health; HUD_Draw gates its own overlay). The radio dialogue box is
                // content rather than chrome, so it only yields to the menu panel itself.
                s32 vrMenuOpen = vr_is_active() && VrMenu_IsOpen();
                s32 vrHudHidden = vr_is_active() && (VrMenu_IsOpen() || (CVarGetInteger("gVRHideHud", 0) != 0));
                if (!vrMenuOpen) {
                    Radio_Draw();
                }
                if (gShowHud) {
                    HUD_Draw();
                    if (!vrHudHidden) {
                        CALL_CANCELLABLE_EVENT(DrawEdgeArrowsHUDEvent) {
                            HUD_EdgeArrows_Update();
                        }
                    }
                }
                if (!vrHudHidden) {
                    CALL_CANCELLABLE_EVENT(DrawBossHealthHUDEvent) {
                        HUD_DrawBossHealth();
                    }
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

        if ((gGameState == GSTATE_PLAY) && gVersusMode) {
            Versus_Draw();
        }

        Wipe_Draw(WIPE_CIRCULAR, gCircleWipeFrame);

        if (!partialFill) {
            Graphics_FillRectangle(&gMasterDisp, OTRGetRectDimensionFromLeftEdge(0), 0,
                                   OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH), SCREEN_HEIGHT, gFillScreenRed,
                                   gFillScreenGreen, gFillScreenBlue, gFillScreenAlpha);
        }
        if (sCoopVrP2Tail != NULL) {
            Coop_FinishVrP2List(); // @vrcoop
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
