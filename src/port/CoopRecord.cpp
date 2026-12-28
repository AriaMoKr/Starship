// @vrcoop: records a test flight: everything the game works with, after every step, value by value. Two flights can be
// compared then (tests/coop_repeat_test.py does it), and they have to be the same from the first step to the last.
// Online co-op depends on it: every PC runs the whole game by itself and only gets the other players' button presses.
//   STARSHIP_COOP_RECORD=<file>         records the level that STARSHIP_COOP_AUTOTEST starts (see CoopTest.c). It
//                                       starts the same way every time, and the game quits when the level is left
//   STARSHIP_COOP_RECORD_STEPS=<n>      ... or after this many steps (30 a second)
//   STARSHIP_COOP_RECORD_OTHER_SOUND=1  the sound runs as it could on another PC, see CoopRecord_Step
//   STARSHIP_COOP_SAME_MATH=1           sine and the like are calculated as in a game together, the same on every system
//   STARSHIP_COOP_FAST=1                the game runs as fast as it can, see CoopRecord_IsFast
//
// The file starts with text: a title, then a line for each value with its type and its name ("f actor 12 pos.x"), then
// an empty line. For each step follow the number of values that changed (32 bits) and, for each of these, its place in
// the list (16 bits) and what it is now (32 bits). All values start at 0. The end is marked by FFFFFFFF and the reason
// (32 bits: 1 the level was left, 0 enough steps). Left out is what can't be the same on two PCs, or doesn't matter:
// addresses, and what only the picture or the sound needs.
#include <libultraship.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

#include "port/net/CoopMath.h"
#include "port/net/CoopNet.h"

extern "C" {
#include "sys.h"
#include "sf64audio_provisional.h"
#include "sf64context.h"
#include "sf64level.h"
#include "sf64object.h"
#include "sf64player.h"
#include "variables.h"

extern s32 sRandSeed1, sRandSeed2, sRandSeed3;
extern s32 sSeededRandSeed1, sSeededRandSeed2, sSeededRandSeed3;
extern u16 samples_high, samples_low;
extern int gWarpzoneCsFrameCount, gA6GorgonCsFrameCount;
}

namespace {

enum class Kind : uint8_t { U8, S8, U16, S16, U32, S32, F32, Work };

struct Value {
    std::string name;
    uintptr_t offset;
    Kind kind;
};

// Something with values of its own: the game itself, a player, an actor, a shot... While it isn't in use, what is left
// in its memory doesn't matter, and its values count as 0.
struct Thing {
    std::string name;
    std::vector<Value> values;
    std::function<const void*()> find; // where it is in memory, nullptr while it isn't in use
    size_t first;                      // its first value's place in the list of all values
    bool inUse;
};

constexpr uint32_t END = 0xFFFFFFFF;

FILE* sFile = nullptr;
std::vector<Thing> sThings;
std::vector<uint32_t> sLast; // what each value was after the step before
std::vector<uint8_t> sBuffer;
int sSteps = 0;
int sMostSteps = 0;
bool sOtherSound = false;
LevelId sLevel;

// Adds a variable or a field to the list, lists and positions number by number
template <typename T> void Add(std::vector<Value>& to, const std::string& name, uintptr_t offset) {
    if constexpr (std::is_array_v<T>) {
        using Element = std::remove_extent_t<T>;
        for (size_t i = 0; i < std::extent_v<T>; i++) {
            Add<Element>(to, name + "[" + std::to_string(i) + "]", offset + i * sizeof(Element));
        }
    } else if constexpr (std::is_same_v<T, Vec3f>) {
        Add<f32>(to, name + ".x", offset + offsetof(Vec3f, x));
        Add<f32>(to, name + ".y", offset + offsetof(Vec3f, y));
        Add<f32>(to, name + ".z", offset + offsetof(Vec3f, z));
    } else if constexpr (std::is_same_v<T, OSContPad>) {
        Add<decltype(OSContPad::button)>(to, name + ".button", offset + offsetof(OSContPad, button));
        Add<decltype(OSContPad::stick_x)>(to, name + ".stick_x", offset + offsetof(OSContPad, stick_x));
        Add<decltype(OSContPad::stick_y)>(to, name + ".stick_y", offset + offsetof(OSContPad, stick_y));
    } else if constexpr (std::is_same_v<T, uintptr_t>) {
        to.push_back({ name, offset, Kind::Work });
    } else {
        static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>, "not a number: add its fields one by one");
        static_assert(sizeof(T) <= 4, "too big for the file");
        constexpr bool isSigned = std::is_signed_v<T> || std::is_enum_v<T>;
        Kind kind = isSigned ? Kind::S32 : Kind::U32;
        if constexpr (std::is_floating_point_v<T>) {
            kind = Kind::F32;
        } else if constexpr (sizeof(T) == 1) {
            kind = isSigned ? Kind::S8 : Kind::U8;
        } else if constexpr (sizeof(T) == 2) {
            kind = isSigned ? Kind::S16 : Kind::U16;
        }
        to.push_back({ name, offset, kind });
    }
}

template <typename T> T Get(const uint8_t* at) {
    T value;
    memcpy(&value, at, sizeof(value));
    return value;
}

uint32_t Read(const uint8_t* at, Kind kind) {
    switch (kind) {
        case Kind::U8:
            return *at;
        case Kind::S8:
            return static_cast<uint32_t>(static_cast<int32_t>(Get<int8_t>(at)));
        case Kind::U16:
            return Get<uint16_t>(at);
        case Kind::S16:
            return static_cast<uint32_t>(static_cast<int32_t>(Get<int16_t>(at)));
        case Kind::Work: {
            // an actor's work value: a number, but some actors keep an address in it
            const auto work = Get<uintptr_t>(at);
            const auto number = static_cast<uint32_t>(work);
            const bool isNumber = (work == number) || (work == static_cast<uintptr_t>(static_cast<int32_t>(number)));
            return isNumber ? number : 0xADD2E55;
        }
        case Kind::F32: {
            // (@lan: what isn't a number has another sign on an ARM processor than on a PC. The game doesn't see any difference)
            const auto bits = Get<uint32_t>(at);
            return ((bits & 0x7FFFFFFFu) > 0x7F800000u) ? 0x7FC00000u : bits;
        }
        default:
            return Get<uint32_t>(at);
    }
}

const char* TypeName(Kind kind) {
    switch (kind) {
        case Kind::F32:
            return "f";
        case Kind::U8:
        case Kind::U16:
        case Kind::U32:
            return "u";
        default:
            return "i";
    }
}

void AddThing(const std::string& name, const std::vector<Value>& values, std::function<const void*()> find) {
    sThings.push_back({ name, values, std::move(find), sLast.size(), false });
    sLast.resize(sLast.size() + values.size(), 0);
}

// The level is loaded: before, the players and objects are what the level before left behind
bool IsLoaded() {
    return (gGameState == GSTATE_PLAY) && (gPlayState > PLAY_INIT);
}

#define FIELD(type, field) Add<decltype(type::field)>(values, #field, offsetof(type, field))
#define GAME(variable) Add<decltype(variable)>(values, #variable, reinterpret_cast<uintptr_t>(&variable))

template <typename T> void AddObject(std::vector<Value>& values) {
    Add<decltype(Object::status)>(values, "status", offsetof(T, obj) + offsetof(Object, status));
    Add<decltype(Object::id)>(values, "id", offsetof(T, obj) + offsetof(Object, id));
    Add<decltype(Object::pos)>(values, "pos", offsetof(T, obj) + offsetof(Object, pos));
    Add<decltype(Object::rot)>(values, "rot", offsetof(T, obj) + offsetof(Object, rot));
}

template <typename T> void AddInfo(std::vector<Value>& values) {
#define INFO(field) \
    Add<decltype(ObjectInfo::field)>(values, "info." #field, offsetof(T, info) + offsetof(ObjectInfo, field))
    INFO(drawType);
    INFO(cullDistance);
    INFO(unk_14);
    INFO(unk_16);
    INFO(damage);
    INFO(unk_19);
    INFO(targetOffset);
    INFO(bonus);
#undef INFO
}

template <typename T, size_t N>
void AddObjects(const char* name, const std::vector<Value>& values, const T (&list)[N]) {
    for (size_t i = 0; i < N; i++) {
        AddThing(std::string(name) + " " + std::to_string(i), values, [&object = list[i]]() -> const void* {
            return (IsLoaded() && (object.obj.status != OBJ_FREE)) ? &object : nullptr;
        });
    }
}

void AddGame() {
    std::vector<Value> values;
    // The random numbers come first: a difference usually shows there right away
    GAME(sRandSeed1);
    GAME(sRandSeed2);
    GAME(sRandSeed3);
    GAME(sSeededRandSeed1);
    GAME(sSeededRandSeed2);
    GAME(sSeededRandSeed3);
    GAME(gControllerHold);
    GAME(gControllerPress);
    // Where the game is
    GAME(gGameState);
    GAME(gNextGameState);
    GAME(gLastGameState);
    GAME(gNextGameStateTimer);
    GAME(gPlayState);
    GAME(gCurrentLevel);
    GAME(gNextLevel);
    GAME(gLevelMode);
    GAME(gLevelPhase);
    GAME(gNextLevelPhase);
    GAME(gVIsPerFrame);
    GAME(gGameFrameCount);
    GAME(gCsFrameCount);
    GAME(gPauseEnabled);
    GAME(gChangeTo360);
    GAME(gLoadLevelObjects);
    GAME(gObjectLoadIndex);
    GAME(gObjectLoadAheadIndex);
    GAME(gSavedObjectLoadIndex);
    GAME(gLevelStartStatusScreenTimer);
    GAME(gLevelClearScreenTimer);
    GAME(gShowLevelClearStatusScreen);
    GAME(gScreenFlashTimer);
    GAME(gFadeoutType);
    GAME(gCircleWipeFrame);
    GAME(gFillScreenAlpha);
    GAME(gFillScreenAlphaTarget);
    GAME(gFillScreenAlphaStep);
    // The way through the level
    GAME(gPathProgress);
    GAME(gSavedPathProgress);
    GAME(gPathVelX);
    GAME(gPathVelY);
    GAME(gPathVelZ);
    GAME(gPathTexScroll);
    GAME(gLastPathTexScroll);
    GAME(gPathGroundScroll);
    GAME(gLastPathChange);
    GAME(gArwingSpeed);
    GAME(gRingPassCount);
    GAME(gGroundType);
    GAME(gGroundHeight);
    GAME(gGroundSurface);
    GAME(gSavedGroundSurface);
    GAME(gUseDynaFloor);
    GAME(gDynaFloorTimer);
    GAME(gWaterLevel);
    GAME(gCameraShake);
    GAME(gCameraShakeY);
    GAME(gPlayCamEye);
    GAME(gPlayCamAt);
    GAME(gCsCamEyeX);
    GAME(gCsCamEyeY);
    GAME(gCsCamEyeZ);
    GAME(gCsCamAtX);
    GAME(gCsCamAtY);
    GAME(gCsCamAtZ);
    GAME(gCsTeamTargetsX);
    GAME(gCsTeamTargetsY);
    GAME(gCsTeamTargetsZ);
    // Score, health and equipment
    GAME(gHitCount);
    GAME(gSavedHitCount);
    GAME(gDisplayedHitCount);
    GAME(gTotalHits);
    GAME(gLifeCount);
    GAME(gBombCount);
    GAME(gLaserStrength);
    GAME(gGoldRingCount);
    GAME(gSavedGoldRingCount);
    GAME(gCoopGoldRings);
    GAME(gHasShield);
    GAME(gShieldTimer);
    GAME(gShieldAlpha);
    GAME(gChargeTimers);
    GAME(gRightWingHealth);
    GAME(gLeftWingHealth);
    GAME(gRightWingFlashTimer);
    GAME(gLeftWingFlashTimer);
    GAME(gRightWingDebrisTimer);
    GAME(gLeftWingDebrisTimer);
    GAME(gLoopBoostTimers);
    GAME(gLoopDownTimers);
    GAME(gUturnBrakeTimers);
    GAME(gUturnDownTimers);
    GAME(gMuzzleFlashScale);
    GAME(gPlayerForms);
    GAME(gPlayerInactive);
    GAME(gDropHitCountItem);
    // Co-op
    GAME(gCoopMode);
    GAME(gCamCount);
    GAME(gCoopHidden);
    GAME(gCoopRetryToMap);
    GAME(gCoopDmgFlash);
    GAME(gCoopFillAlpha);
    // The others
    GAME(gTeamShields);
    GAME(gSavedTeamShields);
    GAME(gPrevPlanetTeamShields);
    GAME(gPrevPlanetSavedTeamShields);
    GAME(gTeamDamage);
    GAME(gTeamHelpTimer);
    GAME(gTeamLowHealthMsgTimer);
    GAME(gTeamEventActorIndex);
    GAME(gPrevEventActorIndex);
    GAME(gFormationLeaderIndex);
    GAME(gFormationInitPos);
    GAME(gFormationInitRot);
    GAME(gStarWolfTeamAlive);
    GAME(gSavedStarWolfTeamAlive);
    GAME(gStarWolfMsgTimer);
    GAME(sStarWolfKillTimer);
    GAME(gEnemyShotSpeed);
    GAME(gRadarMissileAlarmTimer);
    // The radio (but not the speaker's mouth: it follows the real sound, and is only drawn)
    GAME(gRadioState);
    GAME(gRadioStateTimer);
    GAME(gRadioMsgId);
    GAME(gRadioMsgPri);
    GAME(gRadioMsgListIndex);
    GAME(gRadioMsgCharIndex);
    GAME(gMsgCharIsPrinting);
    GAME(gHideRadio);
    GAME(gCallTimer);
    GAME(gCallVoiceParam);
    // Bosses, and what single levels keep
    GAME(gBossActive);
    GAME(gBossFrameCount);
    GAME(gBossHealthBar);
    GAME(gBossDeathCamAtX);
    GAME(gBossDeathCamAtY);
    GAME(gBossDeathCamAtZ);
    GAME(gAllRangeCheckpoint);
    GAME(gAllRangeCountdown);
    GAME(gAllRangeCountdownScale);
    GAME(gAllRangeEventTimer);
    GAME(gAllRangeFrameCount);
    GAME(gAllRangeSpawnEvent);
    GAME(gAllRangeSuppliesSent);
    GAME(gAllRangeSupplyTimer);
    GAME(gAllRangeWingRepairTimer);
    GAME(gShowAllRangeCountdown);
    GAME(gTraining360MsgIndex);
    GAME(gTraining360MsgTimer);
    GAME(gCOComplete2CamRotY);
    GAME(gMeMoraStatus);
    GAME(gMeMoraXpos);
    GAME(gMeMoraYpos);
    GAME(gMeMoraZpos);
    GAME(gMeMoraXrot);
    GAME(gMeMoraYrot);
    GAME(gMeMoraZrot);
    GAME(gStarWarpDistortion);
    GAME(gWarpzoneCsFrameCount);
    GAME(gA6GorgonCsFrameCount);
    GAME(gSoShieldsEmpty);
    GAME(gZoDodoraWaypointCount);
    GAME(gMissedZoSearchlight);
    GAME(gSavedZoSearchlightStatus);
    GAME(gTiStartLandmaster);
    GAME(gBolseDynamicGround);
    GAME(gKaAllyKillCount);
    GAME(gKaKilledAlly);
    GAME(gGreatFoxIntact);
    GAME(gStartAndrossFightTimer);
    GAME(gAndrossUnkAlpha);
    GAME(gVenomHardClear);
    GAME(gLeveLClearStatus);
    GAME(gMissionNumber);
    GAME(gMissionStatus);
    GAME(gMissionPlanet);
    GAME(gMissionMedal);
    GAME(gMissionHitCount);
    GAME(gMissionTeamStatus);

    // Their "offsets" are addresses. They're counted from the first one, so that this thing is never found at 0.
    const uintptr_t base = values[0].offset;
    for (Value& value : values) {
        value.offset -= base;
    }
    AddThing("", values, [base] { return reinterpret_cast<const void*>(base); });
}

void AddPlayers() {
    std::vector<Value> values;
    FIELD(Player, state);
    FIELD(Player, pos);
    FIELD(Player, trueZpos);
    FIELD(Player, vel);
    FIELD(Player, rot);
    FIELD(Player, shields);
    FIELD(Player, damage);
    FIELD(Player, heal);
    FIELD(Player, unk_000);
    FIELD(Player, unk_004);
    FIELD(Player, unk_008);
    FIELD(Player, unk_00C);
    FIELD(Player, unk_010);
    FIELD(Player, unk_014);
    FIELD(Player, unk_018);
    FIELD(Player, unk_01C);
    FIELD(Player, unk_028);
    FIELD(Player, unk_02C);
    FIELD(Player, unk_030);
    FIELD(Player, camRoll);
    FIELD(Player, cam.eye);
    FIELD(Player, cam.at);
    FIELD(Player, camYaw);
    FIELD(Player, camPitch);
    FIELD(Player, xRock);
    FIELD(Player, groundPos);
    FIELD(Player, groundRotY);
    FIELD(Player, yBob);
    FIELD(Player, xShake);
    FIELD(Player, bobPhase);
    FIELD(Player, camDist);
    FIELD(Player, basePos);
    FIELD(Player, pathWidth);
    FIELD(Player, pathHeight);
    FIELD(Player, pathFloor);
    FIELD(Player, unk_0A8);
    FIELD(Player, xPath);
    FIELD(Player, yPath);
    FIELD(Player, pathStep);
    FIELD(Player, xPathTarget);
    FIELD(Player, yPathTarget);
    FIELD(Player, warpCamSpeed);
    FIELD(Player, baseSpeed);
    FIELD(Player, gravity);
    FIELD(Player, knockback);
    FIELD(Player, rockAngle);
    FIELD(Player, rockPhase);
    FIELD(Player, bankAngle);
    FIELD(Player, xRot_0FC);
    FIELD(Player, zRot_0FC);
    FIELD(Player, rot_104);
    FIELD(Player, boostSpeed);
    FIELD(Player, yRot_114);
    FIELD(Player, pathChangeYaw);
    FIELD(Player, yRotVel_11C);
    FIELD(Player, xRot_120);
    FIELD(Player, pathChangePitch);
    FIELD(Player, zRotBank);
    FIELD(Player, zRotBarrelRoll);
    FIELD(Player, damageShake);
    FIELD(Player, zPathVel);
    FIELD(Player, zPath);
    FIELD(Player, unk_148);
    FIELD(Player, unk_14C);
    FIELD(Player, unk_150);
    FIELD(Player, unk_154);
    FIELD(Player, unk_158);
    FIELD(Player, unk_15C);
    FIELD(Player, unk_164);
    FIELD(Player, unk_168);
    FIELD(Player, unk_16C);
    FIELD(Player, unk_170);
    FIELD(Player, unk_174);
    FIELD(Player, unk_178);
    FIELD(Player, unk_17C);
    FIELD(Player, unk_180);
    FIELD(Player, unk_184);
    FIELD(Player, unk_188);
    FIELD(Player, unk_18C);
    FIELD(Player, unk_190);
    FIELD(Player, unk_194);
    FIELD(Player, savedAlternateView);
    FIELD(Player, unk_19C);
    FIELD(Player, unk_1A0);
    FIELD(Player, dmgType);
    FIELD(Player, turretState);
    FIELD(Player, turretActor);
    FIELD(Player, turretRecoil);
    FIELD(Player, turretLockOnCount);
    FIELD(Player, num);
    FIELD(Player, form);
    FIELD(Player, csState);
    FIELD(Player, grounded);
    FIELD(Player, meTargetIndex);
    FIELD(Player, rollState);
    FIELD(Player, rollInputTimerL);
    FIELD(Player, rollInputTimerR);
    FIELD(Player, rollTimer);
    FIELD(Player, rollRate);
    FIELD(Player, baseRollRate);
    FIELD(Player, hitTimer);
    FIELD(Player, csTimer);
    FIELD(Player, csEventTimer);
    FIELD(Player, dmgEffect);
    FIELD(Player, wingPosition);
    FIELD(Player, unk_208);
    FIELD(Player, unk_20C);
    FIELD(Player, pathChangeTimer);
    FIELD(Player, timer_214);
    FIELD(Player, timer_218);
    FIELD(Player, hitDirection);
    FIELD(Player, radioDamageTimer);
    FIELD(Player, dmgEffectTimer);
    FIELD(Player, flags_228);
    FIELD(Player, whooshTimer);
    FIELD(Player, unk_230);
    FIELD(Player, draw);
    FIELD(Player, alternateView);
    FIELD(Player, shadowing);
    FIELD(Player, hideShadow);
    FIELD(Player, shotTimer);
    FIELD(Player, shadowRotX);
    FIELD(Player, shadowRotZ);
    FIELD(Player, unk_250);
    FIELD(Player, meteoWarpSpinSpeed);
    FIELD(Player, contrailScale);
    FIELD(Player, unk_270);
    FIELD(Player, timer_278);
    FIELD(Player, meteoWarpTimer);
    FIELD(Player, barrelRollAlpha);
    FIELD(Player, unk_284);
    FIELD(Player, attacker);
    FIELD(Player, boostCooldown);
    FIELD(Player, boostActive);
    FIELD(Player, boostMeter);
    FIELD(Player, unk_2C0);
    FIELD(Player, deflectCount);
    FIELD(Player, hit1);
    FIELD(Player, hit2);
    FIELD(Player, hit3);
    FIELD(Player, hit4);
    FIELD(Player, jointTable);
    FIELD(Player, sfxSource);
    FIELD(Player, sfxVel);
    FIELD(Player, mercyTimer);
    FIELD(Player, arwing.rightWingState);
    FIELD(Player, arwing.leftWingState);
    FIELD(Player, arwing.upperRightFlapYrot);
    FIELD(Player, arwing.bottomRightFlapYrot);
    FIELD(Player, arwing.upperLeftFlapYrot);
    FIELD(Player, arwing.bottomLeftFlapYrot);
    FIELD(Player, arwing.laserGunsYpos);
    FIELD(Player, arwing.laserGunsXpos);
    FIELD(Player, arwing.wingsXrot);
    FIELD(Player, arwing.wingsYrot);
    FIELD(Player, arwing.wingsZrot);
    FIELD(Player, arwing.unk_28);
    FIELD(Player, arwing.drawFace);
    FIELD(Player, arwing.teamFaceXrot);
    FIELD(Player, arwing.teamFaceYrot);
    FIELD(Player, arwing.cockpitGlassXrot);
    FIELD(Player, aerobaticPitch);
    FIELD(Player, somersault);
    for (int i = 0; i < 4; i++) {
        AddThing("player " + std::to_string(i + 1), values, [i]() -> const void* {
            return (IsLoaded() && (gPlayer != nullptr) && (i < gCamCount)) ? &gPlayer[i] : nullptr;
        });
    }
}

void AddActors() {
    std::vector<Value> values;
    AddObject<Actor>(values);
    FIELD(Actor, state);
    FIELD(Actor, health);
    FIELD(Actor, vel);
    AddInfo<Actor>(values);
    FIELD(Actor, itemDrop);
    FIELD(Actor, work_046);
    FIELD(Actor, work_048);
    FIELD(Actor, work_04A);
    FIELD(Actor, work_04C);
    FIELD(Actor, counter_04E);
    FIELD(Actor, iwork);
    FIELD(Actor, eventType);
    FIELD(Actor, animFrame);
    FIELD(Actor, timer_0BC);
    FIELD(Actor, timer_0BE);
    FIELD(Actor, timer_0C0);
    FIELD(Actor, timer_0C2);
    FIELD(Actor, timer_0C4);
    FIELD(Actor, timer_0C6);
    FIELD(Actor, unk_0C8);
    FIELD(Actor, drawShadow);
    FIELD(Actor, lockOnTimers);
    FIELD(Actor, dmgType);
    FIELD(Actor, dmgPart);
    FIELD(Actor, dmgSource);
    FIELD(Actor, damage);
    FIELD(Actor, hitPos);
    FIELD(Actor, aiType);
    FIELD(Actor, aiIndex);
    FIELD(Actor, rot_0F4);
    FIELD(Actor, sfxSource);
    FIELD(Actor, gravity);
    FIELD(Actor, scale);
    FIELD(Actor, fwork);
    FIELD(Actor, vwork);
    AddObjects("actor", values, gActors);
}

void AddBosses() {
    std::vector<Value> values;
    AddObject<Boss>(values);
    FIELD(Boss, state);
    FIELD(Boss, health);
    FIELD(Boss, vel);
    AddInfo<Boss>(values);
    FIELD(Boss, work_044);
    FIELD(Boss, work_046);
    FIELD(Boss, work_048);
    FIELD(Boss, work_04A);
    FIELD(Boss, animFrame);
    FIELD(Boss, timer_050);
    FIELD(Boss, timer_052);
    FIELD(Boss, timer_054);
    FIELD(Boss, timer_056);
    FIELD(Boss, timer_058);
    FIELD(Boss, timer_05A);
    FIELD(Boss, timer_05C);
    FIELD(Boss, drawShadow);
    FIELD(Boss, dmgType);
    FIELD(Boss, damage);
    FIELD(Boss, dmgPart);
    FIELD(Boss, yOffset);
    FIELD(Boss, rot_078);
    FIELD(Boss, gravity);
    FIELD(Boss, swork);
    FIELD(Boss, fwork);
    FIELD(Boss, vwork);
    FIELD(Boss, scale);
    FIELD(Boss, sfxSource);
    AddObjects("boss", values, gBosses);
}

void AddShots() {
    std::vector<Value> values;
    AddObject<PlayerShot>(values);
    FIELD(PlayerShot, vel);
    FIELD(PlayerShot, vec_2C);
    FIELD(PlayerShot, sfxSource);
    FIELD(PlayerShot, scale);
    FIELD(PlayerShot, unk_48);
    FIELD(PlayerShot, unk_4C);
    FIELD(PlayerShot, unk_50);
    FIELD(PlayerShot, unk_54);
    FIELD(PlayerShot, unk_58);
    FIELD(PlayerShot, unk_5C);
    FIELD(PlayerShot, unk_60);
    FIELD(PlayerShot, timer);
    FIELD(PlayerShot, sourceId);
    FIELD(PlayerShot, bonus);
    AddObjects("shot", values, gPlayerShots);
}

void AddEffects() {
    std::vector<Value> values;
    AddObject<Effect>(values);
    FIELD(Effect, state);
    FIELD(Effect, vel);
    AddInfo<Effect>(values);
    FIELD(Effect, unk_44);
    FIELD(Effect, unk_46);
    FIELD(Effect, unk_48);
    FIELD(Effect, unk_4A);
    FIELD(Effect, unk_4C);
    FIELD(Effect, timer_50);
    FIELD(Effect, unk_60);
    FIELD(Effect, scale1);
    FIELD(Effect, scale2);
    FIELD(Effect, unk_78);
    FIELD(Effect, unk_7A);
    FIELD(Effect, sfxSource);
    AddObjects("effect", values, gEffects);
}

void AddItems() {
    std::vector<Value> values;
    AddObject<Item>(values);
    FIELD(Item, state);
    AddInfo<Item>(values);
    FIELD(Item, unk_44);
    FIELD(Item, timer_48);
    FIELD(Item, timer_4A);
    FIELD(Item, collected);
    FIELD(Item, playerNum);
    FIELD(Item, unk_50);
    FIELD(Item, unk_54);
    FIELD(Item, unk_58);
    FIELD(Item, sfxSource);
    FIELD(Item, width);
    AddObjects("item", values, gItems);
}

void AddScenery() {
    std::vector<Value> values;
    AddObject<Scenery>(values);
    FIELD(Scenery, state);
    AddInfo<Scenery>(values);
    FIELD(Scenery, unk_44);
    FIELD(Scenery, timer_4C);
    FIELD(Scenery, dmgType);
    FIELD(Scenery, dmgPart);
    FIELD(Scenery, effectVel);
    FIELD(Scenery, vel);
    FIELD(Scenery, sfxSource);
    AddObjects("scenery", values, gScenery);

    values.clear();
    AddObject<Sprite>(values);
    AddInfo<Sprite>(values);
    FIELD(Sprite, sceneryId);
    FIELD(Sprite, destroy);
    FIELD(Sprite, toLeft);
    AddObjects("sprite", values, gSprites);

    // All-range levels have a list of their own, which the level allocates (200, see Play_InitLevel)
    values.clear();
    AddObject<Scenery360>(values);
    AddInfo<Scenery360>(values);
    FIELD(Scenery360, pathIndex);
    FIELD(Scenery360, sfxSource);
    FIELD(Scenery360, unk_54);
    for (int i = 0; i < 200; i++) {
        AddThing("scenery360 " + std::to_string(i), values, [i]() -> const void* {
            const bool isThere = IsLoaded() && (gLevelMode == LEVELMODE_ALL_RANGE) && (gScenery360 != nullptr);
            return (isThere && (gScenery360[i].obj.status != OBJ_FREE)) ? &gScenery360[i] : nullptr;
        });
    }
}

void AddMarks() {
    std::vector<Value> values;
    FIELD(TexturedLine, mode);
    FIELD(TexturedLine, timer);
    FIELD(TexturedLine, posAA);
    FIELD(TexturedLine, posBB);
    FIELD(TexturedLine, xRot);
    FIELD(TexturedLine, yRot);
    FIELD(TexturedLine, zScale);
    FIELD(TexturedLine, xyScale);
    for (size_t i = 0; i < ARRAY_COUNT(gTexturedLines); i++) {
        AddThing("line " + std::to_string(i), values, [i]() -> const void* {
            return (IsLoaded() && (gTexturedLines[i].mode != 0)) ? &gTexturedLines[i] : nullptr;
        });
    }

    values.clear();
    FIELD(RadarMark, enabled);
    FIELD(RadarMark, type);
    FIELD(RadarMark, pos);
    FIELD(RadarMark, yRot);
    for (size_t i = 0; i < ARRAY_COUNT(gRadarMarks); i++) {
        AddThing("radar mark " + std::to_string(i), values,
                 [i]() -> const void* { return (IsLoaded() && gRadarMarks[i].enabled) ? &gRadarMarks[i] : nullptr; });
    }

    values.clear();
    FIELD(BonusText, hits);
    FIELD(BonusText, timer);
    FIELD(BonusText, pos);
    FIELD(BonusText, rise);
    for (size_t i = 0; i < ARRAY_COUNT(gBonusText); i++) {
        AddThing("bonus text " + std::to_string(i), values, [i]() -> const void* {
            return (IsLoaded() && (gBonusText[i].timer != 0)) ? &gBonusText[i] : nullptr;
        });
    }
}

template <typename T> void Put(T value) {
    const size_t at = sBuffer.size();
    sBuffer.resize(at + sizeof(value));
    memcpy(&sBuffer[at], &value, sizeof(value));
}

[[noreturn]] void Quit(int code, const std::string& why) {
    CoopNet_Close(); // (@lan: the other copy may still need something)
    SPDLOG_INFO("[cooprecord] {}", why);
    if (FILE* log = fopen("cooptest.log", "a")) {
        fprintf(log, "recording: %s\n", why.c_str());
        fclose(log);
    }
    fflush(nullptr);
    _Exit(code);
}

// Instead of the message box that waits for someone to close it. Only what still works after a crash
void OnCrash(char* report, size_t* size) {
    if (FILE* log = fopen("cooptest.log", "a")) {
        fputs("crash: ", log);
        fwrite(report, 1, *size, log);
        fputs("\n", log);
        fclose(log);
    }
    _Exit(4);
}

void MakeList() {
    if (!sThings.empty()) {
        return;
    }
    AddGame();
    AddPlayers();
    AddActors();
    AddBosses();
    AddShots();
    AddEffects();
    AddItems();
    AddScenery();
    AddMarks();
}

void Write() {
    if (fwrite(sBuffer.data(), 1, sBuffer.size(), sFile) != sBuffer.size()) {
        Quit(3, "can't write the file (is the disk full?)");
    }
    sBuffer.clear();
}

} // namespace

// Called when STARSHIP_COOP_AUTOTEST has set up its level. Returns true if the flight is recorded: the test pilots have
// to start afresh then.
extern "C" bool CoopRecord_Start(void) {
    const char* path = getenv("STARSHIP_COOP_RECORD");
    const char* steps = getenv("STARSHIP_COOP_RECORD_STEPS");

    if ((path == nullptr) || (path[0] == '\0') || (sFile != nullptr)) {
        return false;
    }
    sFile = fopen(path, "wb");
    if (sFile == nullptr) {
        Quit(3, std::string("can't write to ") + path);
    }
    sMostSteps = (steps != nullptr) ? atoi(steps) : 0;
    sOtherSound = getenv("STARSHIP_COOP_RECORD_OTHER_SOUND") != nullptr;
    sLevel = gCurrentLevel;
    if (getenv("STARSHIP_COOP_SAME_MATH") != nullptr) {
        gCoopSameMath = true;
    }
    CrashHandlerRegisterCallback(OnCrash);

    MakeList();
    if (sLast.size() > 0x10000) {
        Quit(3, "more values than the file can number: " + std::to_string(sLast.size()));
    }
    std::string text = "Star Fox 64 co-op flight 1\n";
    for (const Thing& thing : sThings) {
        const std::string owner = thing.name.empty() ? "" : thing.name + " ";
        for (const Value& value : thing.values) {
            text += std::string(TypeName(value.kind)) + " " + owner + value.name + "\n";
        }
    }
    text += "\n";
    sBuffer.assign(text.begin(), text.end());
    Write();

    // The random numbers start from the clock otherwise (Rand_Init)
    sRandSeed1 = 12345;
    sRandSeed2 = 23456;
    sRandSeed3 = 3456;
    return true;
}

// Called at the start of every game update: records how the one before left the game
extern "C" void CoopRecord_Step(void) {
    if (sFile == nullptr) {
        return;
    }

    // Two PCs never play the sound in exactly the same way: one sound card takes a little more sound a step than the
    // other (Engine.cpp, HandleAudioThread), and the clock that the voices run by can be anywhere in its tick when a
    // line begins. The second of two flights is as different in both as it can be, because the game mustn't notice.
    if (sOtherSound) {
        samples_low = samples_high;
    }
    if (gRadioState == 0) {
        gSeqPlayers[SEQ_PLAYER_VOICE].tempoAcc = sOtherSound ? gMaxTempo - 1 : 0;
    }

    uint32_t changes = 0;
    Put(changes);
    for (Thing& thing : sThings) {
        const auto* at = static_cast<const uint8_t*>(thing.find());
        if ((at == nullptr) && !thing.inUse) {
            continue; // and it wasn't in use before: all zeros already
        }
        thing.inUse = (at != nullptr);
        size_t number = thing.first;
        for (const Value& value : thing.values) {
            const uint32_t now = (at != nullptr) ? Read(at + value.offset, value.kind) : 0;
            if (now != sLast[number]) {
                sLast[number] = now;
                Put(static_cast<uint16_t>(number));
                Put(now);
                changes++;
            }
            number++;
        }
    }
    memcpy(sBuffer.data(), &changes, sizeof(changes));
    sSteps++;

    const bool isLeft = (gGameState != GSTATE_PLAY) || (gCurrentLevel != sLevel); // Area 6 leads straight to Venom
    if (isLeft || ((sMostSteps > 0) && (sSteps >= sMostSteps))) {
        Put(END);
        Put(static_cast<uint32_t>(isLeft ? 1 : 0));
        Write();
        if (fclose(sFile) != 0) {
            Quit(3, "can't write the file (is the disk full?)");
        }
        Quit(0, std::to_string(sSteps) + " steps, " + (isLeft ? "the level was left" : "as many as asked for"));
    }
    Write();
}

// @lan: everything the game works with, as one number. Copies of the game that play together compare it once a second
// (CoopNet.cpp)
extern "C" uint32_t CoopRecord_Fingerprint(void) {
    MakeList();
    uint64_t print = 14695981039346656037u;
    auto add = [&](uint32_t value) {
        print = (print ^ value) * 1099511628211u;
        print ^= print >> 29;
    };
    for (const Thing& thing : sThings) {
        const auto* at = static_cast<const uint8_t*>(thing.find());
        add((at != nullptr) ? 1 : 0);
        if (at != nullptr) {
            for (const Value& value : thing.values) {
                add(Read(at + value.offset, value.kind));
            }
        }
    }
    return static_cast<uint32_t>(print ^ (print >> 32));
}

// Test flights with STARSHIP_COOP_FAST=1 don't wait for the clock: every picture is drawn, but none waits for its turn
// (Engine.cpp, ProcessGfxCommands). For the full speed, vsync has to be off too (the setting gVsyncEnabled).
extern "C" bool CoopRecord_IsFast(void) {
    static const bool sIsFast = getenv("STARSHIP_COOP_FAST") != nullptr;
    return sIsFast;
}
