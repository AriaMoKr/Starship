#include "sys.h"
#include "port/net/CoopNet.h"
#include "port/handheld/TouchPad.h"

OSContPad gControllerHold[4];
OSContPad gControllerPress[4];
u8 gControllerPlugged[4];
u32 gControllerLock;
u8 gControllerRumbleEnabled[4];
OSContPad sNextController[4];
OSContPad sPrevController[4];
OSContStatus sControllerStatus[4];
OSPfs sControllerMotor[4];

void Controller_AddDeadZone(s32 contrNum) {
    s32 temp_v0 = gControllerHold[contrNum].stick_x;
    s32 temp_a2 = gControllerHold[contrNum].stick_y;
    s32 var_a0;
    s32 var_v0;

    if ((temp_v0 >= -16) && (temp_v0 <= 16)) {
        var_a0 = 0;
    } else if (temp_v0 > 16) {
        var_a0 = temp_v0 - 16;
    } else {
        var_a0 = temp_v0 + 16;
    }

    if ((temp_a2 >= -16) && (temp_a2 <= 16)) {
        var_v0 = 0;
    } else if (temp_a2 > 16) {
        var_v0 = temp_a2 - 16;
    } else {
        var_v0 = temp_a2 + 16;
    }

    if (var_a0 > 60) {
        var_a0 = 60;
    }
    if (var_a0 < -60) {
        var_a0 = -60;
    }
    if (var_v0 > 60) {
        var_v0 = 60;
    }
    if (var_v0 < -60) {
        var_v0 = -60;
    }
    gControllerPress[contrNum].stick_x = var_a0;
    gControllerPress[contrNum].stick_y = var_v0;
}

void Controller_Init(void) {
    u8 sp1F;
    s32 i;

    osContInit(&gSerialEventQueue, &sp1F, sControllerStatus);
    for (i = 0; i < 4; i++) {
        gControllerPlugged[i] = (sp1F >> i) & 1;
        gControllerRumbleEnabled[i] = 0;
    }
}

// LTODO: Fix this
#define osContGetStatus(x) true

bool CoopTest_OverridePad(s32 port, OSContPad* pad);

// @lan: (CoopNetGame.c)
s32 CoopNet_TakePads(OSContPad* pads);
void CoopNet_GivePads(const OSContPad* pads, bool byPlayer);

void Controller_UpdateInput(void) {
    s32 i;
    // @lan: while several copies of the game play together, everybody's buttons come from there, the same in all of them
    const s32 netPlayers = CoopNet_TakePads(sNextController);

    for (i = 0; i < 4; i++) {
        gControllerPlugged[i] = (netPlayers > 0) ? (i < netPlayers) : osContGetStatus(i);
        // @coop: automated tests can fly the ships (only with STARSHIP_COOP_BOT set, see CoopTest.c)
        if ((netPlayers == 0) && CoopTest_OverridePad(i, &sNextController[i])) {
            gControllerPlugged[i] = 1;
        }
        if ((gControllerPlugged[i] == 1) && (sNextController[i].err_no == 0)) {
            sPrevController[i] = gControllerHold[i];
            gControllerHold[i] = sNextController[i];
            gControllerPress[i].button =
                (gControllerHold[i].button ^ sPrevController[i].button) & gControllerHold[i].button;
            Controller_AddDeadZone(i);
        } else {
            gControllerHold[i].button = gControllerHold[i].stick_x = gControllerHold[i].stick_y =
                gControllerHold[i].err_no = gControllerPress[i].button = gControllerPress[i].stick_x =
                    gControllerPress[i].stick_y = gControllerPress[i].err_no = 0;
        }
    }
}

void Controller_ReadData(void) {
    s32 i;

    if (gControllerLock != 0) {
        gControllerLock--;
        for (i = 0; i < 4; i++) {
            sNextController[i].button = sNextController[i].stick_x = sNextController[i].stick_y =
                sNextController[i].err_no = 0;
        }
    } else {
        osContStartReadData(&gSerialEventQueue);
        osContGetReadData(sNextController);
#ifdef HANDHELD
        TouchPad_Read(&sNextController[0]); // @mobile: the buttons on the screen
#endif
    }
    // @lan: what this copy's own player presses goes out to the others now, one step before it's used. (Test pilots think
    // for all players in every copy, so that they stay the same everywhere; only the own one's buttons count)
    if (CoopNet_IsOn()) {
        bool pilots = false;

        for (i = 0; i < 4; i++) {
            pilots |= CoopTest_OverridePad(i, &sNextController[i]);
        }
        CoopNet_GivePads(sNextController, pilots);
    }
}

bool Save_ReadData(void) {
    return Save_ReadEeprom(&gSaveIOBuffer) == 0;
}

bool Save_WriteData(void) {
    if (CoopNet_KeepsSave()) {
        return true; // @lan: this is somebody else's save file
    }
    return Save_WriteEeprom(&gSaveIOBuffer) == 0;
}

void Controller_Rumble(void) {
    // @lan: in a game together this copy's player has the first controller here, whichever player it is
    const s32 own = CoopNet_OwnPlayer();
    s32 i;

    if (own > 0) {
        gControllerRumbleFlags[0] = gControllerRumbleFlags[own];
        gControllerRumbleFlags[own] = 0;
    }
    for (i = 0; i < 4; i++) {
        if ((gControllerPlugged[i] != 0) && (sControllerStatus[i].err_no == 0)) {
            if (sControllerStatus[i].status & 1) {
                if (gControllerRumbleEnabled[i] == 0) {
                    if (osMotorInit(&gSerialEventQueue, &sControllerMotor[i], i)) {
                        gControllerRumbleEnabled[i] = 0;
                    } else {
                        gControllerRumbleEnabled[i] = 1;
                    }
                }
                if (gControllerRumbleEnabled[i] == 1) {
                    if (gControllerRumbleFlags[i] != 0) {
                        if (osMotorStart(&sControllerMotor[i])) {
                            gControllerRumbleEnabled[i] = 0;
                        }
                    } else {
                        if (osMotorStop(&sControllerMotor[i])) {
                            gControllerRumbleEnabled[i] = 0;
                        }
                    }
                }
            } else {
                gControllerRumbleEnabled[i] = 0;
            }
        }
    }
    for (i = 0; i < 4; i++) {
        gControllerRumbleFlags[i] = 0;
    }
}
