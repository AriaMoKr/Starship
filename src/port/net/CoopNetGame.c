// @lan: what CoopNet.cpp needs from the game's own side
#include "global.h"

#include "assets/ast_venom_1.h"
#include "assets/ast_zoness.h"
#include "bgm.h"
#include "sf64audio_provisional.h"

#include "CoopNet.h"

extern s32 sRandSeed1, sRandSeed2, sRandSeed3;
extern s32 sSeededRandSeed1, sSeededRandSeed2, sSeededRandSeed3;
extern OSContPad sNextController[4];

s32 CoopNet_Take(u16* buttons, s8* x, s8* y);
void CoopNet_Give(const u16* buttons, const s8* x, const s8* y, bool byPlayer);

_Static_assert(sizeof(gSaveFile.save) == 256, "see kSaveSize in CoopNet.cpp");

void CoopNetGame_ReadSave(u8* save) {
    memcpy(save, &gSaveFile.save, sizeof(gSaveFile.save));
}

// What people say on the radio, as one number: the scripts by which the sound plays it. The game waits for the end of a line, so
// they have to be the same for everybody. A voice pack (in mods/) brings others
u32 CoopNetGame_Voices(void) {
    static const s32 sScripts[] = { NA_BGM_VO, NA_BGM_VO_LYLAT };
    u32 sum = 2166136261u;
    u32 i;
    size_t k;

    for (i = 0; i < ARRAY_COUNT(sScripts); i++) {
        const AudioTableEntry* entry;
        const u8* script;
        size_t size;

        if ((gSequenceTable == NULL) || (sScripts[i] >= gNumSequences)) {
            continue;
        }
        entry = &gSequenceTable->entries[sScripts[i]];
        script = (entry->size > 0) ? ResourceGetDataByCrc(entry->romAddr) : NULL;
        size = (script != NULL) ? MIN(entry->size, ResourceGetSizeByCrc(entry->romAddr)) : 0;
        for (k = 0; k < size; k++) {
            sum = (sum ^ script[k]) * 16777619u;
        }
        sum = (sum ^ (u32) size) * 16777619u;
    }
    return sum;
}

// Some objects change the lists of their hit boxes, which belong to the loaded data: those stay until the program ends, so for
// one step what an earlier flight left there would count. They go back to what's in the ROM
static void CoopNetGame_FreshHitboxes(void) {
    f32* dodora = (f32*) SEGMENTED_TO_VIRTUAL(aZoDodoraHitbox);
    f32* statue = (f32*) SEGMENTED_TO_VIRTUAL(aVe1MonkeyStatueHitbox);
    s32 i;

    for (i = 0; i < 20; i++) { // where its parts are
        dodora[1 + 6 * i] = dodora[3 + 6 * i] = dodora[5 + 6 * i] = 0.0f;
    }
    statue[8] = statue[18] = 0.0f; // how far its arms are turned
}

// The game has just gone back to how it was when it was opened. From here on, everything has to be the same in every copy.
// save: the host's save file. own: this copy's, for what only the sound needs
void CoopNetGame_Begin(const u8* save, const u32* seeds, const u8* own) {
    Save mine;

    // (Save_WriteEeprom only writes what isn't in the file yet, and this tells it what is there)
    Save_ReadData();
    CoopNetGame_FreshHitboxes();
    memcpy(&mine, own, sizeof(mine));
    memcpy(&gSaveFile.save, save, sizeof(gSaveFile.save));
    gSaveFile.save.data.soundMode = mine.data.soundMode;
    gSaveFile.save.data.musicVolume = mine.data.musicVolume;
    gSaveFile.save.data.voiceVolume = mine.data.voiceVolume;
    gSaveFile.save.data.sfxVolume = mine.data.sfxVolume;
    gSaveFile.backup = gSaveFile.save;
    sRandSeed1 = seeds[0];
    sRandSeed2 = seeds[1];
    sRandSeed3 = seeds[2];
    sSeededRandSeed1 = sSeededRandSeed2 = sSeededRandSeed3 = 1;
    memset(sNextController, 0, sizeof(sNextController));
    memset(gControllerHold, 0, sizeof(gControllerHold));
    memset(gControllerPress, 0, sizeof(gControllerPress));
    // To the title screen, without the logo: that one waits for the clock
    gGameState = GSTATE_START;
    gNextGameState = GSTATE_NONE;
    gNextGameStateTimer = 0;
}

// Afterwards every copy is by itself again, and reads its own save file
void CoopNetGame_Reboot(void) {
    gGameState = GSTATE_BOOT;
    gNextGameState = GSTATE_NONE;
    Rand_Init();
}

// The game has to wait for the others: no controller goes on shaking meanwhile
void CoopNetGame_Hold(void) {
    memset(gControllerRumbleFlags, 0, sizeof(gControllerRumbleFlags)); // (the last step may have asked for the next shake)
    Controller_Rumble();
}

// Whose turn it is to be moved
s32 CoopNetGame_InputPlayer(void) {
    const s32 player = (s32) (gInputPress - gControllerPress);

    return ((player >= 0) && (player < 4)) ? player : 0;
}

s32 CoopNet_TakePads(OSContPad* pads) {
    u16 buttons[4] = { 0 };
    s8 x[4] = { 0 };
    s8 y[4] = { 0 };
    const s32 players = CoopNet_Take(buttons, x, y);
    s32 i;

    if (players > 0) {
        memset(pads, 0, 4 * sizeof(OSContPad));
        for (i = 0; i < 4; i++) {
            pads[i].button = buttons[i];
            pads[i].stick_x = x[i];
            pads[i].stick_y = y[i];
        }
    }
    return players;
}

void CoopNet_GivePads(const OSContPad* pads, bool byPlayer) {
    u16 buttons[4];
    s8 x[4];
    s8 y[4];
    s32 i;

    for (i = 0; i < 4; i++) {
        buttons[i] = pads[i].button;
        x[i] = pads[i].stick_x;
        y[i] = pads[i].stick_y;
    }
    CoopNet_Give(buttons, x, y, byPlayer);
}
