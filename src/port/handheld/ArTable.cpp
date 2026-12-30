#ifdef HANDHELD
#include "ArTable.h"
#include "ArCamera.h"
#include "Handheld.h"

#include <Fast3D/Fast3dWindow.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "port/net/CoopNet.h"
#include "port/net/CoopNetTable.h"
#include "port/notification/notification.h"
#include "port/ui/UIWidgets.h"

extern "C" int32_t VR_ARMode(void);
extern "C" bool VR_InLevel(void);
extern "C" bool VR_MiniatureComes(void);
extern "C" float gLusUiScale; // (libultraship's Gui.cpp)

namespace ArTable {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;
using ArCamera::Is;
using ArCamera::Trouble;

constexpr const char* kSwitch = "gMobile.AR";
constexpr const char* kSize = "gMobile.ARSize";
constexpr const char* kAbove = "gMobile.ARAbove"; // how far above the table the device was when the place was chosen last (meters)
constexpr const char* kAround = "gMobile.ARAround"; // how the markers lay around the miniature then: for each its number, x, y, z and turn
// (1: as in the headset, 1 m wide and 2 m long)
constexpr float kStandardSize = 0.8f, kSmallest = 0.25f, kLargest = 2.0f;
constexpr float kOpenTime = 0.25f; // seconds it takes from the game's picture to the camera's, and the miniature to come or go

// ---- What the fingers and a gamepad do while the place is chosen --------------------------------------------------------

struct Finger {
    SDL_FingerID name;
    float x, y; // in shares of the screen's height
};
std::mutex sFingerLock; // (they come in Android's threads)
std::vector<Finger> sFingers;
bool sTaps = false;    // there's just one, and it hasn't moved
bool sPinched = false; // there were two, and the last one isn't up yet
Clock::time_point sTouched;
float sAspect = 1.6f;
struct Wishes {
    bool take = false;                // a tap, or A
    float larger = 1.0f, turn = 0.0f; // two fingers that move apart, or around each other (radians)
    float lift = 0.0f;                // one finger that moves up (in shares of the screen's height)
} sWishes;           // since the last picture
bool sByPad = false; // what the player has used last

// Choosing: the place is wherever the camera points. Looking: it has been chosen, and nothing in the game is there yet. So the player sees
// for a moment where that is
enum class Placing { No, Choosing, Looking };
std::atomic<Placing> sPlacing{ Placing::No };

// ---- The game's own thread ------------------------------------------------------------------------------------------------

bool sOn = false;             // the player wants it (the menu's switch)
bool sCameraOn = false;       // it's been asked for
Clock::time_point sNeeded{};  // the camera was needed last
bool sAsked = false;          // the switch has just been used: the camera's first picture closes the menu
std::string sWhyNot;          // it couldn't be switched on
bool sNotNow = false;         // no miniature in this level: the player didn't want to choose a place
int32_t sMode = 0;            // what the game would like (VR_ARMode)
bool sMini = false;           // there could be a miniature now
bool sShows = false;          // the game draws it
float sRoom = 0.0f;           // how much of the camera's picture there is, instead of the game's
float sThere = 0.0f;          // and how much of the miniature
float sGameShare = 1.0f;
VR::ShownPart sPart;          // how much of the level it shows
ArCamera::Look sLook;         // what the camera sees
bool sPlaced = false;         // it has got a place
float sTurn = 0.0f;           // how far it's turned there (radians, from how the service turned the place)
float sTwist = 0.0f;          // while a place is chosen: how far it's turned, from away from the player
XrPosef sStand = { { 0.0f, 0.0f, 0.0f, 1.0f }, {} }; // its origin
XrPosef sEye = { { 0.0f, 0.0f, 0.0f, 1.0f }, {} };   // the camera, as seen from there
Clock::time_point sLast{};    // the last picture
Clock::time_point sSeen{};    // the device knew where it and the place are
Clock::time_point sSight{};   // ... and the ship was in the picture
Clock::time_point sSince{};   // both without a break since then
bool sLost = false;           // for so long not that the game waits
Clock::time_point sPut{};     // when it got its place

// How high the table is. The ground plan is there as soon as the device knows its way, and the player can put the miniature down at once: at
// first the height is a guess (as far below the device as last time), and a finger can push it up or down. The depth picture measures it
// roughly. In the end the service knows the table itself, but on one without any pattern that can take half a minute. If the
// miniature has been put down before that, it moves to where the player has seen it on the table.
// Such a surface stays where it was when it was found, while the device's sense of its own height drifts: on a dark table by 9 cm in a minute
// and a half. Then the miniature isn't on the table any more, and slides over it when the device moves. So what counts most is how far away
// the table is right now, as soon as the depth picture is sure about that. It's measured as long as the miniature is there.
// Printed markers on the table tell all of it much better, and not only the height: then the miniature goes by them (sAround)
enum class Known { Nothing, Guess, Rough, Table };
// So far below the device a table can be, in shares of how far it was last time. What's lower is the floor or a chair: the service finds those
// long before a dark table, and doesn't know that it's in front of them. (Whoever wants to play on the floor pushes the plan down to it, and
// the next time that's what is expected)
constexpr float kNearest = 0.35f, kFarthest = 1.5f;
// So far from where it was (meters) the table can be measured. And so close to where the player has pushed the plan, a surface counts
constexpr float kReach = 0.15f, kClose = 0.12f;
Known sKnown = Known::Nothing;
float sHeight = 0.0f;         // (meters, in the service's world)
bool sMeasured = false;       // the depth picture was sure about it, so the service's surface doesn't count any more
bool sByMarkers = false;      // or the markers have told it
bool sPushed = false;         // the player has moved it before the table was known: what's measured roughly doesn't count any more
float sByHand = 0.0f;         // and so far above the table it is since then: that stays, wherever the table is
float sSurface = NAN;         // the service's surface, and what the log knows about the table (heights)
float sTold = 0.0f;
bool sPlan = false;           // the camera points at it: there
XrVector3f sSpot = {};
float sSure = 0.0f;           // the ground plan's colour: is it on the table itself (1)?
Clock::time_point sBegan{};   // the choosing
bool sOnTable = false;        // the place is on the table itself, or it doesn't matter any more
XrVector3f sTapped = {};      // where the device was when the place was chosen, as seen from there
XrVector3f sSlip = {};        // so far the miniature still is from its better place
std::optional<XrVector3f> sBetter; // the better place, and from where the player saw it
XrVector3f sFrom = {};
Clock::time_point sSearched{}; // when it was looked for last
XrVector3f sShift = {};       // so far from its place the miniature stands, because the table is there now
float sShiftTurn = 0.0f;      // (radians)
bool sRising = false;         // it's on its way there
ArCamera::Ask sLastAsk;       // the last question
std::optional<VR::Markers> sAround; // how the markers lie around the miniature
bool sSettled = false;        // they were well known then
Clock::time_point sMarked{};  // it went by them last
std::array<float, VR::kMarkers> sAside = {}; // for so long each of them has been somewhere else than it should be (seconds)

// @table: Where the miniature belongs by the markers, if somebody has put it down before: in a game together whoever did that last, on their own
// device (CoopNetTable.h), and alone this player, the last time. It goes there as soon as this device sees the markers
std::optional<VR::Markers> sCommon;
Net::TablePlace sNewest;          // the newest place in the game together that this copy knows
std::optional<float> sCommonSize; // in a game together it has the same size for everybody
float sOwnSize = 0.0f;            // this player's own setting, to see when they change it
bool sMine = false;               // this player has put it down (and not the markers)
bool sTells = false;              // the others have to be told
Clock::time_point sBelongs{};     // since then it's clear where it belongs
XrPosef sBelongsAt = { { 0.0f, 0.0f, 0.0f, 1.0f }, {} };

float Seconds(Clock::duration time) {
    return std::chrono::duration<float>(time).count();
}

float Above() {
    return std::clamp(CVarGetFloat(kAbove, 0.5f), 0.15f, 1.5f);
}

float Smooth(float share) {
    return share * share * (3.0f - 2.0f * share);
}

float Size() {
    return std::clamp(sCommonSize.value_or(CVarGetFloat(kSize, kStandardSize)), kSmallest, kLargest);
}

// How far something is turned around the vertical
float Yaw(const XrQuaternionf& q) {
    const XrVector3f back = VR::Rotate(q, { 0.0f, 0.0f, 1.0f });
    return atan2f(back.x, back.z);
}

// The miniature points away from whoever holds the device, however far they look down
float Heading() {
    const XrVector3f ahead = VR::Rotate(sLook.eye.orientation, { 0.0f, 0.0f, -1.0f });
    const XrVector3f up = VR::Rotate(sLook.eye.orientation, { 0.0f, 1.0f, 0.0f });
    return atan2f(-(ahead.x + up.x), -(ahead.z + up.z));
}

XrVector3f Plus(const XrVector3f& a, const XrVector3f& b, float times = 1.0f) {
    return { a.x + b.x * times, a.y + b.y * times, a.z + b.z * times };
}

// From the device through the middle of its screen
XrVector3f Middle() {
    return VR::Rotate(sLook.eye.orientation, { (tanf(sLook.fov.angleLeft) + tanf(sLook.fov.angleRight)) * 0.5f,
                                               (tanf(sLook.fov.angleUp) + tanf(sLook.fov.angleDown)) * 0.5f, -1.0f });
}

void StopPlacing() {
    sPlacing = Placing::No;
}

void Save();

// How the markers lie around the miniature, for the next time
void Remember() {
    CVarSetString(kAround, sAround ? VR::ToText(*sAround).c_str() : "");
    Save();
}

// byHand: the player wants to choose another place
void StartPlacing(bool byHand) {
    if (byHand) {
        sCommon.reset();
    } else if (!sCommon && !CoopNet_IsOn()) {
        sCommon = VR::FromText(CVarGetString(kAround, ""));
    }
    sBelongs = {};
    {
        std::lock_guard lock(sFingerLock);
        sWishes = {};
        sFingers.clear();
    }
    sTwist = 0.0f;
    sNotNow = false;
    // (The table that it stands on is still there. Only when the plan is on another one, that has to be found)
    const bool again = sPlaced && sOnTable && sLook.tracked && sLook.placed;
    sKnown = again ? Known::Table : Known::Nothing;
    sHeight = sTold = again ? sStand.position.y : 0.0f;
    sByHand = again ? sByHand : 0.0f;
    sMeasured = again;
    sByMarkers = sPushed = sPlan = false;
    sSure = 0.0f;
    sSurface = NAN;
    sBegan = Clock::now();
    sPlacing = Placing::Choosing;
    Handheld::BlockGame();
    SPDLOG_INFO("[ar] choosing the place{}", again ? " again" : "");
}

void Save() {
    Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
}

const char* HowKnown() {
    return (sKnown == Known::Table) ? (sByMarkers ? "by the markers" : sMeasured ? "measured" : "the service's surface")
           : sPushed                ? "set by the player"
           : (sKnown == Known::Rough) ? "measured roughly"
                                      : "a guess";
}

// It has got its place
void Put() {
    const XrPosef& place = sLook.place;
    const XrVector3f way = VR::Minus(place.position, sLook.eye.position);
    sPlaced = true;
    sTurn = Heading() + sTwist - Yaw(place.orientation);
    sPut = Clock::now();
    sPlacing = (sMode != 0) ? Placing::No : Placing::Looking;
    sOnTable = sKnown == Known::Table;
    sTapped = VR::Rotate(VR::Conjugate(place.orientation), { -way.x, -way.y, -way.z });
    sSlip = sShift = {};
    sShiftTurn = 0.0f;
    sBetter.reset();
    sRising = sSettled = false;
    sAround.reset(); // (StayOnTable sees how they lie around it)
    sMine = true;
    if (!CoopNet_IsOn()) {
        sCommon.reset(); // (this player wants it here, and not where it was the last time)
    }
    CVarSetFloat(kAbove, std::clamp(-way.y, 0.15f, 1.5f));
    SPDLOG_INFO("[ar] it stands {:.2f} m away and {:.3f} m lower than the device, size {:.2f}, {:.1f} s after the beginning. The height is {} "
                "({:.3f} in the service's world, its surface there {}, pushed by {:.1f} cm)", hypotf(way.x, way.z), -way.y, Size(),
                Seconds(sPut - sBegan), HowKnown(), place.position.y, std::isnan(sSurface) ? "unknown" : fmt::format("{:.3f}", sSurface),
                sByHand * 100.0f);
    Save();
}

// It has got the place where it belongs by the markers
void PutBack() {
    sPlaced = sOnTable = sSettled = true;
    sTurn = Yaw(sBelongsAt.orientation) - Yaw(sLook.place.orientation);
    sPut = Clock::now();
    sPlacing = (sMode != 0) ? Placing::No : Placing::Looking;
    sSlip = sShift = {};
    sShiftTurn = 0.0f;
    sBetter.reset();
    sRising = sMine = false;
    sAround = sCommon;
    sByHand = -VR::TableOf(*sAround);
    sAside = {};
    sCommon.reset();
    Remember();
    SPDLOG_INFO("[ar] it stands where it belongs by the printed markers, {:.1f} s after the beginning, size {:.2f}", Seconds(sPut - sBegan), Size());
}

// The table has been found after that: it stands there now
void PutBetter() {
    const XrPosef before = sStand;
    const float above = sFrom.y - sLook.place.position.y;
    sTurn = Yaw(before.orientation) - Yaw(sLook.place.orientation);
    sSlip = VR::Minus(before.position, sLook.place.position);
    sShift = {};
    sOnTable = true;
    SPDLOG_INFO("[ar] the table itself is {:.1f} cm {}, {:.1f} s after the place was chosen (the device was {:.3f} m above it then)",
                fabsf(sSlip.y) * 100.0f, (sSlip.y > 0.0f) ? "lower" : "higher", Seconds(Clock::now() - sPut), above);
    CVarSetFloat(kAbove, std::clamp(above, 0.15f, 1.5f));
    Save();
}

// What the fingers and the gamepad have wished since the last picture. True: this is the place
bool FollowWishes(float passed) {
    const float stickX = Handheld::Stick(SDL_CONTROLLER_AXIS_RIGHTX), stickY = Handheld::Stick(SDL_CONTROLLER_AXIS_RIGHTY);
    const float stickUp = -Handheld::Stick(SDL_CONTROLLER_AXIS_LEFTY);
    Wishes wishes;
    {
        std::lock_guard lock(sFingerLock);
        wishes = std::exchange(sWishes, {});
        sByPad |= (stickX != 0.0f) || (stickY != 0.0f) || (stickUp != 0.0f);
    }
    if (sPlacing != Placing::Choosing) {
        return wishes.take;
    }
    const float larger = wishes.larger * expf(-stickY * passed);
    sTwist += wishes.turn - stickX * passed * 1.5f;
    if (larger != 1.0f) {
        const float size = std::clamp(Size() * larger, kSmallest, kLargest);
        CVarSetFloat(kSize, size);
        sCommonSize = sCommonSize ? std::optional(size) : std::nullopt;
        sOwnSize = size;
    }
    // (across the whole screen half a meter)
    if (const float lift = wishes.lift * 0.5f + stickUp * passed * 0.25f; (lift != 0.0f) && (sKnown != Known::Nothing)) {
        sHeight += lift;
        if (sKnown == Known::Table) {
            sByHand += lift;
        }
        if ((sKnown != Known::Table) || (fabsf(sByHand) > kReach)) { // (so far away: that isn't the surface that they want)
            sKnown = (sKnown == Known::Table) ? Known::Guess : sKnown;
            sPushed = true;
            sMeasured = sByMarkers = false;
            sByHand = 0.0f;
        }
    }
    static const bool sByItself = ArCamera::MadeUp() && (strcmp(getenv("STARSHIP_COOP_TEST_TABLE"), "fly") == 0);
    return wishes.take || (sByItself && (sKnown == Known::Table));
}

// What it wants to know with the next picture. take: the player says that this is the place
ArCamera::Ask Question(bool take) {
    ArCamera::Ask ask;
    const bool choosing = sPlacing == Placing::Choosing;
    ask.measure = choosing;
    ask.level = ask.marks = choosing || (sPlaced && (sShows || Places()));
    if (!sLook.tracked) {
        return ask;
    }
    if (choosing) {
        ask.find = true;
        ask.take = take && sPlan;
        ask.from = sLook.eye.position;
        ask.to = Plus(ask.from, Middle());
        if (ask.take) { // (a finger may have pushed it in the same moment)
            sSpot = Plus(ask.from, Middle(), (sHeight - ask.from.y) / Middle().y);
            ask.to = sSpot;
        }
        ask.lowest = sPushed ? sHeight - kClose : ask.from.y - Above() * kFarthest;
        ask.highest = sPushed ? sHeight + kClose : ask.from.y - Above() * kNearest;
        ask.around = sSpot;
        ask.low = (sKnown == Known::Table) ? sHeight - sByHand - kReach : ask.lowest;
        ask.high = (sKnown == Known::Table) ? sHeight - sByHand + kReach : ask.highest;
    } else if (sPlaced && sOnTable) {
        ask.around = sStand.position;
        ask.low = sStand.position.y - sByHand - kReach;
        ask.high = sStand.position.y - sByHand + kReach;
    } else if (sPlaced && sLook.placed) {
        // Whether it knows the table by now, where the player saw the miniature on it
        const auto now = Clock::now();
        ask.from = Plus(sLook.place.position, VR::Rotate(sLook.place.orientation, sTapped));
        ask.to = sBetter.value_or(sLook.place.position);
        ask.take = sBetter.has_value();
        ask.find = !ask.take && (now - sSearched > milliseconds(400));
        if (ask.find) {
            sSearched = now;
        }
        const float lower = ask.from.y - sLook.place.position.y;
        ask.around = sLook.place.position;
        ask.low = ask.lowest = ask.from.y - lower * 1.4f;
        ask.high = ask.highest = ask.from.y - lower * 0.7f;
    }
    if (choosing && (sBelongs != Clock::time_point{}) && (Clock::now() - sBelongs > milliseconds(600))) {
        ask.take = true; // (the player has seen for a moment where that is)
        ask.to = sBelongsAt.position;
    }
    if (ask.take) {
        ask.lowest = ask.to.y - 0.03f;
        ask.highest = ask.to.y + 0.03f;
    }
    return ask;
}

// While a place is chosen: whether the markers tell where it belongs
void LookWhereItBelongs() {
    XrVector3f at;
    float turn = 0.0f;
    // (They needn't be known well for that: it goes on following them, and stands more exactly soon)
    if (!sCommon || !sLook.marked || (sLook.ago > 0.5f) ||
        !(CoopNet_IsOn() ? VR::WhereItStands(sLook.markers, *sCommon, at, turn) : VR::LieAsBefore(sLook.markers, *sCommon, at, turn))) {
        sBelongs = {};
        return;
    }
    sBelongs = (sBelongs == Clock::time_point{}) ? Clock::now() : sBelongs;
    sBelongsAt = { VR::Turned(turn), at };
}

// How high the table is by the markers, where the player looks at it from there. (Only around them, else it's another one)
std::optional<float> HeightByMarkers(const XrVector3f& eye, const XrVector3f& way, float low, float high) {
    const float height = VR::TableOf(sLook.markers);
    float nearest = 1.0f; // (stays that if none is known)
    if (!sLook.marked || (sLook.ago > 20.0f) || (way.y > -0.05f)) {
        return {};
    }
    const XrVector3f spot = Plus(eye, way, (height - eye.y) / way.y);
    for (const VR::Marker& one : sLook.markers) {
        nearest = one.known ? std::min(nearest, hypotf(one.at.x - spot.x, one.at.z - spot.z)) : nearest;
    }
    return ((height > low) && (height < high) && (nearest < 1.0f)) ? std::optional(height) : std::nullopt;
}

// What the answer means for the height, and where the ground plan is
void FollowTable(float passed) {
    const XrVector3f eye = sLook.eye.position, way = Middle();
    const auto know = [&](Known known, bool measured, float height, bool marked = false) {
        const bool news = (sKnown != known) || (sMeasured != measured) || (sByMarkers != marked) ||
                          ((known == Known::Table) && (fabsf(height - sTold) > 0.1f));
        sKnown = known;
        sMeasured = measured;
        sByMarkers = marked;
        if (news) {
            sTold = height;
            SPDLOG_INFO("[ar] the height, {:.1f} s after the beginning: {}, {:.3f} m below the device ({:.3f} in the service's world)",
                        Seconds(Clock::now() - sBegan), HowKnown(), eye.y - height, height);
        }
    };
    const float above = Above();
    if (sKnown == Known::Nothing) {
        sHeight = eye.y - above;
        know(Known::Guess, false, sHeight);
    }
    if (sLook.surface) {
        sSurface = sLook.at.y;
    }
    const float found = sHeight - sByHand;
    float to = found, time = 0.1f; // (seconds)
    // (they lie on the table for certain. But when the player has pushed the plan somewhere else, they want another one)
    if (const std::optional<float> height = HeightByMarkers(eye, way, sPushed ? sHeight - kClose : eye.y - 2.0f, sPushed ? sHeight + kClose : eye.y - 0.1f)) {
        to = *height;
        know(Known::Table, true, to, true);
    } else if (sLook.exact) {
        to = sLook.level;
        know(Known::Table, true, to);
    } else if (const bool other = fabsf(sLook.at.y - found) > kReach; sLook.surface && (!sMeasured || other)) {
        to = sLook.at.y;
        sByHand = other ? 0.0f : sByHand;
        know(Known::Table, false, to);
    } else if ((sKnown != Known::Table) && !sPushed) {
        const float below = eye.y - sLook.height;
        if (sLook.rough && (below > above * kNearest) && (below < above * kFarthest)) {
            to = sLook.height;
            know(Known::Rough, false, to);
        } else if (sKnown == Known::Guess) {
            // The player may only just be lifting the device to where they'll hold it
            to = eye.y - above;
            time = 0.5f;
        }
    }
    sHeight += (to + sByHand - sHeight) * (1.0f - expf(-passed / time));
    sSure = std::clamp(sSure + ((sKnown == Known::Table) ? passed : -passed) / kOpenTime, 0.0f, 1.0f);
    // (looking along the table, or up, there's no place on it)
    const float far = (sHeight - eye.y) / way.y;
    sPlan = (way.y < -0.12f) && (far > 0.1f) && (far < 4.0f);
    if (sPlan) {
        sSpot = Plus(eye, way, far);
    }
}

// The same for a place that was chosen before the table was known: if that's there now, the miniature moves onto it
void LookForTable() {
    if (sLook.taken) {
        PutBetter();
        sBetter.reset();
    } else if (!sOnTable && !sBetter) {
        sFrom = Plus(sLook.place.position, VR::Rotate(sLook.place.orientation, sTapped));
        const XrVector3f way = VR::Minus(sLook.place.position, sFrom);
        // (They lie on the table, however wrong the guess was. But if the player has pushed the plan somewhere else, they wanted it there)
        const std::optional<float> marked = HeightByMarkers(sFrom, way, sPushed ? sLastAsk.low : sFrom.y - 2.0f, sPushed ? sLastAsk.high : sFrom.y - 0.1f);
        if (marked || sLook.exact) {
            sBetter = Plus(sFrom, way, ((marked ? *marked : sLook.level) - sFrom.y) / way.y);
        } else if (sLook.surface && (Clock::now() - sSearched < milliseconds(300))) {
            sBetter = sLook.at;
        } else if (sLook.marked && (Clock::now() - sPut > std::chrono::seconds(4)) &&
                   std::any_of(sLook.markers.begin(), sLook.markers.end(), [](const VR::Marker& one) { return one.known && one.good; })) {
            SPDLOG_INFO("[ar] it isn't on the table with the markers, and stays where it is");
            sOnTable = true; // (it can go by them there, too)
        }
    }
}

// ---- What lies on the table while the place is chosen ------------------------------------------------------------------------

// Where a point of the miniature's (in meters, from its origin) is on the screen. False: behind the camera
struct Screen {
    ImVec2 corner, size;
    XrVector3f Seen(const XrVector3f& point) const {
        return VR::Rotate(VR::Conjugate(sEye.orientation), VR::Minus(point, sEye.position));
    }
    ImVec2 Place(const XrVector3f& seen) const {
        const float left = tanf(sLook.fov.angleLeft), right = tanf(sLook.fov.angleRight);
        const float up = tanf(sLook.fov.angleUp), down = tanf(sLook.fov.angleDown);
        return { corner.x + size.x * (seen.x / -seen.z - left) / (right - left), corner.y + size.y * (up - seen.y / -seen.z) / (up - down) };
    }
    void Line(ImDrawList* list, const XrVector3f& from, const XrVector3f& to, ImU32 colour, float width) const {
        constexpr float kNear = -0.05f;
        XrVector3f a = Seen(from), b = Seen(to);
        if ((a.z > kNear) && (b.z > kNear)) {
            return;
        }
        const auto cut = [](const XrVector3f& in, const XrVector3f& out) {
            const float share = (kNear - in.z) / (out.z - in.z);
            return XrVector3f{ in.x + (out.x - in.x) * share, in.y + (out.y - in.y) * share, kNear };
        };
        if (a.z > kNear) {
            a = cut(b, a);
        } else if (b.z > kNear) {
            b = cut(a, b);
        }
        list->AddLine(Place(a), Place(b), colour, width);
    }
};

// Where the player's ship is, as seen from the camera
XrVector3f ShipSeen() {
    const float unitsPerMeter = sPart.Now().unitsPerMeter / Size();
    XrVector3f ship;
    VR_MiniatureShip(&ship.x, &ship.y, &ship.z);
    return VR::Rotate(VR::Conjugate(sEye.orientation),
                      VR::Minus({ ship.x / unitsPerMeter, ship.y / unitsPerMeter, ship.z / unitsPerMeter }, sEye.position));
}

// Whether the player can see it, or almost
bool ShipInPicture() {
    const XrVector3f seen = ShipSeen();
    if (seen.z > -0.02f) {
        return false;
    }
    const ImVec2 at = Screen{ ImVec2(-1.0f, -1.0f), ImVec2(2.0f, 2.0f) }.Place(seen);
    return (fabsf(at.x) < 1.3f) && (fabsf(at.y) < 1.3f);
}

// What the others have to know to put theirs at the same place
Net::TablePlace ToTell() {
    Net::TablePlace place;
    place.size = Size();
    for (int i = 0; i < VR::kMarkers; i++) {
        if (const VR::Marker& one = (*sAround)[i]; one.known) {
            place.known |= 1 << i;
            place.markers[i] = { one.at.x, one.at.y, one.at.z, one.turn };
        }
    }
    return place;
}

// A game together: one place and one size for everybody
void StepTogether() {
    if (!CoopNet_IsOn()) {
        if (sNewest.count > 0) { // (it's over)
            sNewest = {};
            sCommon.reset();
            sCommonSize.reset();
            sTells = false;
        }
        return;
    }
    const float size = CVarGetFloat(kSize, kStandardSize);
    if (Net::TablePlace place; Net::CommonTable(place) && place.Newer(sNewest)) {
        sNewest = place;
        if (place.from != CoopNet_OwnPlayer()) {
            sCommon.emplace();
            for (int i = 0; i < VR::kMarkers; i++) {
                const auto& m = place.markers[i];
                (*sCommon)[i] = { (place.known & (1 << i)) != 0, true, { m[0], m[1], m[2] }, m[3] };
            }
            sCommonSize = place.size;
            sTells = false;
        }
    } else if (sPlaced && sAround && sSettled && ((sNewest.count == 0) || (sCommonSize && (size != sOwnSize)))) {
        sCommonSize = (sNewest.count == 0) ? sCommonSize : std::optional(size); // (this player has changed it in the menu)
        sTells = true;
    }
    sOwnSize = size;
    if (sTells && sPlaced && sAround && sSettled) {
        sTells = false;
        sCommonSize = Size();
        Net::TellTable(ToTell(), false);
    }
}

// The miniature goes by the markers, if there are any. False: there are none, or they aren't known well enough
bool StayByMarkers(float passed) {
    if (!sLook.marked) {
        return false;
    }
    const auto now = Clock::now();
    const float itsTurn = Yaw(sLook.place.orientation) + sTurn;
    if (sCommon) { // (somebody else has put it down again: it goes there)
        sAround = sCommon;
        sCommon.reset();
        sByHand = -VR::TableOf(*sAround);
        sBetter.reset();
        sOnTable = sSettled = true;
        sMine = false;
        sAside = {};
        Remember();
        SPDLOG_INFO("[ar] somebody has moved it, and it follows");
    }
    if (!sAround || !sSettled) {
        // They have only just been seen. Until they are well known the service's word counts, which is good for some seconds
        sAround = VR::AroundIt(sLook.markers, Plus(sLook.place.position, sShift), itsTurn + sShiftTurn);
        sSettled = std::any_of(sLook.markers.begin(), sLook.markers.end(), [](const VR::Marker& one) { return one.known && one.good; });
        sAside = {};
        if (sSettled) {
            SPDLOG_INFO("[ar] it goes by the printed markers from now on");
            sByHand = -VR::TableOf(*sAround);
            sTells = sMine;
            Remember();
        }
        return sSettled;
    }
    XrVector3f stands;
    float turned = 0.0f;
    if (!VR::WhereItStands(sLook.markers, *sAround, stands, turned)) {
        return false;
    }
    sMarked = now;
    // (what's told of them hardly trembles. A little slower still, and nobody sees that it's corrected)
    const float part = 1.0f - expf(-passed / 0.3f);
    sShift = Plus(sShift, VR::Minus(VR::Minus(stands, sLook.place.position), sShift), part);
    sShiftTurn += remainderf(turned - itsTurn - sShiftTurn, 2.0f * VR::kPi) * part;
    // Others that have been found since then, and those that somebody has moved: they count from where they are now
    const VR::Markers here = VR::AroundIt(sLook.markers, stands, turned);
    for (int i = 0; i < VR::kMarkers; i++) {
        const VR::Marker &is = here[i], &was = (*sAround)[i];
        const XrVector3f away = VR::Minus(is.at, was.at);
        const bool aside = is.known && is.good && (!was.known || (sqrtf(VR::Dot(away, away)) > 0.03f));
        sAside[i] = aside ? sAside[i] + passed : 0.0f;
        if (sAside[i] > 2.0f) {
            (*sAround)[i] = is;
            if (sMine || !CoopNet_IsOn()) {
                Remember();
            }
            if (sMine && CoopNet_IsOn()) {
                Net::TellTable(ToTell(), true);
            }
        }
    }
    return true;
}

// The miniature stays on the table, wherever that is now. Without markers that's only about its height: slowly, and only when it's worth it
void StayOnTable(float passed) {
    if ((!sOnTable && !sCommon) || StayByMarkers(passed) || !sOnTable || (Clock::now() - sMarked < std::chrono::seconds(15)) || !sLook.exact ||
        (sShows && !ShipInPicture())) {
        return;
    }
    const float off = sLook.level + sByHand - (sLook.place.position.y + sShift.y);
    sRising = fabsf(off) > (sRising ? 0.002f : 0.008f); // (meters)
    if (sRising) {
        const float most = 0.05f * passed; // (at most 5 cm in a second: so nothing jumps, and a mistake doesn't get far)
        sShift.y += std::clamp(off * (1.0f - expf(-passed / 0.6f)), -most, most);
    }
}

// For whoever reads the log afterwards: how large the ship is for the player. (An Arwing is about 150 units wide)
void TellShip() {
    static Clock::time_point sLastTime{};
    if (Clock::now() - sLastTime < std::chrono::seconds(ArCamera::MadeUp() ? 2 : 10)) {
        return;
    }
    sLastTime = Clock::now();
    const XrVector3f seen = ShipSeen();
    const float wide = 150.0f / (sPart.Now().unitsPerMeter / Size()), screen = (tanf(sLook.fov.angleRight) - tanf(sLook.fov.angleLeft)) * -seen.z;
    SPDLOG_INFO("[ar] the device is {:.2f} m above the table and {:.2f} m from the ship, which takes {:.1f}% of the picture's width. It stands "
                "{:.1f} cm above its place, {:.1f} cm beside it and {:.1f} degrees turned, {}", sEye.position.y, sqrtf(VR::Dot(seen, seen)),
                100.0f * wide / std::max(screen, 0.01f), sShift.y * 100.0f, hypotf(sShift.x, sShift.z) * 100.0f, sShiftTurn * 180.0f / VR::kPi,
                (sAround && sLook.marked) ? fmt::format("by the markers, one was seen {:.1f} s ago", sLook.ago)
                : sLook.exact             ? "and the table is measured"
                                          : "and the table isn't measured now");
    if (sLook.marked) {
        SPDLOG_INFO("[table] {}", VR::TellAround(VR::AroundIt(sLook.markers, sStand.position, Yaw(sStand.orientation)), Size()));
    }
}

// The printed markers that it knows, with a frame around each: so the player sees that they help
void DrawMarkers(ImDrawList* list, const ImGuiViewport* screen, float share) {
    const Screen on = { screen->Pos, screen->Size };
    const float turn = Yaw(sStand.orientation), half = 0.062f; // (a little larger than they are)
    for (const VR::Marker& one : sLook.marked ? VR::AroundIt(sLook.markers, sStand.position, turn) : VR::Markers{}) {
        for (int i = 0; one.known && (i < 4); i++) {
            const auto corner = [&](int k) {
                return Plus(one.at, VR::Rotate(VR::Turned(one.turn), { ((k & 3) % 3 == 0) ? -half : half, 0.0f, ((k & 3) < 2) ? -half : half }));
            };
            on.Line(list, corner(i), corner(i + 1), IM_COL32(110, 235, 130, (int)(230 * share)), 2.0f * gLusUiScale);
        }
    }
}

// The ground that it will take. As long as the miniature isn't there itself, with lines every 10 cm (at the headset's size), and a ship
// where the player's will be
void DrawGround(ImDrawList* list, const ImGuiViewport* screen, float share) {
    const VR::Extent extent = sPart.Now();
    const float unitsPerMeter = extent.unitsPerMeter / Size(), step = 0.1f * Size(), thick = 1.3f * gLusUiScale;
    const float side = extent.side / unitsPerMeter, behind = extent.behind / unitsPerMeter, ahead = extent.ahead / unitsPerMeter;
    const Screen on = { screen->Pos, screen->Size };
    // (yellow as long as it isn't on the table itself)
    const auto colour = [&](float alpha) {
        return IM_COL32((int)(255 - 135 * sSure), (int)(200 + 10 * sSure), (int)(90 + 165 * sSure), (int)(255 * alpha * share));
    };
    const XrVector3f corners[] = { { -side, 0.0f, behind }, { side, 0.0f, behind }, { side, 0.0f, -ahead }, { -side, 0.0f, -ahead } };
    for (int i = 0; i < 4; i++) {
        on.Line(list, corners[i], corners[(i + 1) % 4], colour(0.9f), thick * 1.8f);
    }
    if (sThere > 0.0f) {
        return;
    }
    for (float x = 0.0f; x < side - step * 0.3f; x += step) {
        for (float way : { -1.0f, 1.0f }) {
            on.Line(list, { x * way, 0.0f, behind }, { x * way, 0.0f, -ahead }, colour(0.22f), thick);
        }
    }
    for (float z = behind - step; z > -ahead + step * 0.3f; z -= step) {
        on.Line(list, { -side, 0.0f, z }, { side, 0.0f, z }, colour(0.22f), thick);
    }
    const float ship = 0.055f * Size();
    const XrVector3f nose = { 0.0f, 0.0f, -ship * 1.5f }, left = { -ship, 0.0f, ship }, tail = { 0.0f, 0.0f, ship * 0.45f }, right = { ship, 0.0f, ship };
    const XrVector3f seen[] = { on.Seen(nose), on.Seen(left), on.Seen(tail), on.Seen(right) };
    if (std::all_of(std::begin(seen), std::end(seen), [](const XrVector3f& p) { return p.z < -0.05f; })) {
        list->AddTriangleFilled(on.Place(seen[0]), on.Place(seen[1]), on.Place(seen[2]), colour(0.95f));
        list->AddTriangleFilled(on.Place(seen[0]), on.Place(seen[2]), on.Place(seen[3]), colour(0.95f));
    }
}

void DrawWords(ImDrawList* list, const ImGuiViewport* screen, const std::string& words) {
    ImFont* font = ImGui::GetFont();
    const float letters = 19.0f * gLusUiScale, wrap = std::min(screen->Size.x * 0.7f, letters * 30.0f), edge = letters * 0.7f;
    const ImVec2 size = font->CalcTextSizeA(letters, FLT_MAX, wrap, words.c_str());
    // (while the game waits, the buttons for the thumbs are below)
    const float low = Places() ? screen->Size.y * 0.9f - size.y : (screen->Size.y - size.y) * 0.45f;
    const ImVec2 at = { screen->Pos.x + (screen->Size.x - size.x) * 0.5f, screen->Pos.y + low };
    list->AddRectFilled(ImVec2(at.x - edge * 1.4f, at.y - edge), ImVec2(at.x + size.x + edge * 1.4f, at.y + size.y + edge),
                        IM_COL32(0, 0, 0, 165), edge);
    list->AddText(font, letters, at, IM_COL32(255, 255, 255, 240), words.c_str(), nullptr, wrap);
}

std::string WordsNow() {
    if ((sPlacing == Placing::No) && !sLost) {
        return "";
    }
    if (sLost && (Clock::now() - sSight < milliseconds(300))) {
        return CoopNet_IsOn() ? "" : "There it is. The game goes on";
    }
    if (ArCamera::State() != Is::Running) {
        const std::string words = ArCamera::Words();
        return words.empty() ? "The camera starts" : words;
    }
    if (!sLook.tracked && (sLook.trouble == Trouble::Dark)) {
        return "It's too dark here to find the way. The game needs more light";
    }
    if (!sLook.tracked && (sLook.trouble == Trouble::Fast)) {
        return "Move the camera a little slower";
    }
    if (sPlacing == Placing::Looking) {
        return "Here it will stand, in Corneria and in Meteo. Everything else fills the screen";
    }
    if (sLost) {
        return CoopNet_IsOn() ? "The game is out of sight, and goes on. Point the camera at the table"
                              : "The game is out of sight. Point the camera at the table, and it goes on";
    }
    if (sBelongs != Clock::time_point{}) {
        return "There it stands, by the printed markers";
    }
    if (sCommon && CoopNet_IsOn()) {
        return "The game stands on the table already. Point the camera at the printed markers";
    }
    if (!sLook.tracked || !sPlan) {
        return "Point the camera at your table, and move it slowly from side to side";
    }
    std::lock_guard lock(sFingerLock);
    if (sKnown != Known::Table) {
        return sByPad ? "Press A to put the game here. If it slides over the table while you move, push it up or down with the left stick"
                      : "Tap to put the game here. If it slides over the table while you move, push it up or down with one finger";
    }
    const std::string kept = sByMarkers ? " The printed markers keep it in place" : "";
    return (sByPad ? "Press A to put the game here. The right stick turns it and changes its size, the left one moves it up or down."
                   : "Tap to put the game here. Two fingers turn it and change its size, one finger moves it up or down.") + kept;
}

// For the menu, in a game together
std::string WordsTogether() {
    if (!CoopNet_IsOn() || !sOn) {
        return "";
    }
    const int count = sLook.marked ? (int)std::count_if(sLook.markers.begin(), sLook.markers.end(), [](const VR::Marker& one) { return one.known; }) : 0;
    if (count == 0) {
        return "One table: point the camera at the printed markers on it";
    }
    const std::string found = fmt::format("One table: {} {} found", count, (count == 1) ? "marker" : "markers");
    const std::string more = (count == 1) ? ". It stands more exactly when the camera has seen another one, too" : "";
    return (sPlaced && sAround && sSettled) ? found + fmt::format(", the miniature is at the same place for everybody. Its size is {:.2f}", Size()) + more : found;
}

} // namespace

// ---- The game's steps ----------------------------------------------------------------------------------------------------------

void Step() {
    // (it has a memory, so it's asked in each step)
    sMode = VR_ARMode();
    sPart.Step(sMode);
    StepTogether();

    const auto now = Clock::now();
    const bool on = (CVarGetInteger(kSwitch, 0) != 0) || ArCamera::MadeUp();
    static bool sFirst = true;
    const bool byHand = !std::exchange(sFirst, false) || ArCamera::MadeUp(); // (else it's as it was when the app was used last)
    const bool chosen = on && !sOn && byHand;
    sOn = on;
    if (on) {
        sWhyNot.clear();
    }
    if (chosen) {
        sPlaced = false;
        sAsked = true;
        StartPlacing(false);
    } else if (!on) {
        StopPlacing();
        sPlaced = sLost = sNotNow = sAsked = false;
    }
    if (!VR_InLevel()) {
        sNotNow = false;
    }
    // (The others don't wait for this player, so in a game together it begins when the level does, and not only with the flight)
    const bool soon = (sMode != 0) || (CoopNet_IsOn() && VR_MiniatureComes());
    if (sOn && soon && !sPlaced && (sPlacing == Placing::No) && !sNotNow) {
        StartPlacing(false);
    }

    // The camera is on while it's needed, and for some minutes more: then the miniature is still there in the next level
    if ((sPlacing == Placing::Looking) && ((sMode != 0) || (now - sPut > milliseconds(3500)))) {
        StopPlacing();
    }
    if ((sPlacing != Placing::No) || (soon && !sNotNow)) {
        sNeeded = now;
    }
    const bool camera = (sOn && (sNeeded != Clock::time_point{}) && (now - sNeeded < std::chrono::minutes(5))) || sShows || (sRoom > 0.0f);
    if (camera != sCameraOn) {
        sCameraOn = camera;
        ArCamera::Want(camera, chosen);
        sPlaced &= camera;
    }
    if (sOn && (ArCamera::State() == Is::Failed)) {
        const std::string words = ArCamera::Words();
        SPDLOG_WARN("[ar] {}", words);
        sWhyNot = words;
        if (!Handheld::MenuOpen()) { // (it says so, too)
            Notification::Emit({ .message = words, .remainingTime = 12.0f });
        }
        CVarSetInteger(kSwitch, 0);
        Save();
    }
    if (sAsked && (ArCamera::State() == Is::Running)) {
        sAsked = false;
        Handheld::CloseMenu();
    }

    sMini = sOn && (sMode != 0) && !sNotNow && (ArCamera::State() == Is::Running) &&
            (sPlaced || (sPlacing == Placing::Choosing));
    if (sShows && !sMini && (sThere <= 0.0f)) {
        sShows = false;
    } else if (!sShows && sMini && (sRoom >= 1.0f)) {
        sShows = true;
        sThere = 0.0f;
    }
}

bool Shows() {
    return sShows;
}

void SetGameShare(float share) {
    sGameShare = std::clamp(share, 0.0f, 1.0f);
}

void Viewer(float* x, float* y, float* z) {
    const float unitsPerMeter = sPart.Now().unitsPerMeter / Size();
    *x = sEye.position.x * unitsPerMeter;
    *y = sEye.position.y * unitsPerMeter;
    *z = sEye.position.z * unitsPerMeter;
}

bool Places() {
    return sPlacing != Placing::No;
}

bool Lost() {
    return sLost && !CoopNet_IsOn(); // (together with others the game doesn't wait)
}

// ---- The pictures -----------------------------------------------------------------------------------------------------------------

bool Pass(Fast::Fast3dWindow& window) {
    const auto now = Clock::now();
    const float passed = std::clamp(Seconds(now - sLast), 0.0f, 0.1f);
    sLast = now;
    if (!sOn && !sShows && (sRoom <= 0.0f)) {
        return false;
    }
    {
        std::lock_guard lock(sFingerLock);
        sAspect = (float)window.GetWidth() / (float)std::max(1u, window.GetHeight());
    }

    if (sCameraOn) {
        const bool choosing = sPlacing == Placing::Choosing;
        const bool wish = Places() && !Handheld::MenuOpen() && FollowWishes(passed);
        sLastAsk = Question(wish);
        sLook = ArCamera::Next(window.GetWidth(), window.GetHeight(), sLastAsk);
        if (choosing && sLook.taken) {
            (sBelongs != Clock::time_point{}) ? PutBack() : Put();
        } else if (choosing && sLook.tracked) {
            FollowTable(passed);
            LookWhereItBelongs();
        } else if (sPlaced && sLook.placed) {
            LookForTable();
            StayOnTable(passed);
        }
        if (!choosing && wish) {
            StopPlacing(); // (the player has seen where it is)
        }
        if (sLook.gone) {
            sPlaced = false; // (Step asks for a new one)
        }
    } else {
        sLook.tracked = sLook.surface = sLook.exact = sLook.marked = sLook.placed = false;
    }
    sSlip = Plus({}, sSlip, expf(-passed / 0.2f));

    // Where all is. (What isn't known stays as it was)
    const bool choosing = sPlacing == Placing::Choosing;
    const bool belongs = choosing && (sBelongs != Clock::time_point{});
    const bool sees = sLook.tracked && (choosing ? (sPlan || belongs) : sLook.placed);
    if (sees) {
        sStand = belongs    ? sBelongsAt
                 : choosing ? XrPosef{ VR::Turned(Heading() + sTwist), sSpot }
                          : XrPosef{ VR::Turned(Yaw(sLook.place.orientation) + sTurn + sShiftTurn),
                                     Plus(Plus(sLook.place.position, sSlip), sShift) };
        sSeen = now;
    }
    if (sLook.tracked) {
        const XrQuaternionf back = VR::Conjugate(sStand.orientation);
        sEye = { VR::Multiply(back, sLook.eye.orientation), VR::Rotate(back, VR::Minus(sLook.eye.position, sStand.position)) };
    }
    const bool gone = now - sSeen > milliseconds(300);

    // The game waits when the player can't see it: at once if the device has lost its way, and if they only look somewhere else, soon.
    // When all is there again they have a second to get ready
    if (sees && (!sShows || ShipInPicture())) {
        if (now - sSight > milliseconds(300)) {
            sSince = now;
        }
        sSight = now;
        if (sShows && !Places()) {
            TellShip();
        }
    }
    const bool wasLost = sLost;
    sLost = sMini && sPlaced && !Places() &&
            (sLost ? ((now - sSight > milliseconds(300)) || (now - sSince < milliseconds(1000)))
                   : ((now - sSeen > milliseconds(600)) || (now - sSight > milliseconds(1500))));
    if (sLost != wasLost) {
        SPDLOG_INFO("[ar] {}", !sLost ? "all is there again" : gone ? "it doesn't know where the place is" : "the ship isn't in the picture");
    }
    if (sLost && sLook.tracked && (now - sSeen > milliseconds(8000))) {
        SPDLOG_INFO("[ar] it knows its way, but it doesn't find the place again");
        sPlaced = false; // (so Step asks for a new one)
    }

    const bool running = ArCamera::State() == Is::Running;
    const bool room = sShows || (sOn && running && sLook.picture && (Places() || sMini));
    sRoom = std::clamp(sRoom + (room ? passed : -passed) / kOpenTime, 0.0f, 1.0f);
    sThere = std::clamp(sThere + ((sShows && sMini && !gone) ? passed : -passed) / kOpenTime, 0.0f, 1.0f);
    sPart.Pass(passed, sShows && (sThere > passed / kOpenTime));
    return sShows || (sRoom > 0.0f);
}

bool Draw(Fast::Fast3dWindow& window, Gfx* commands, const std::unordered_map<Mtx*, MtxF>& matrices) {
    static Gfx sNothing[1];
    sNothing[0].words.w0 = (uintptr_t)G_ENDDL << 24;
    sNothing[0].words.w1 = 0;
    if (!window.IsFrameReady()) {
        return false;
    }
    auto gui = window.GetGui();
    auto interpreter = window.GetInterpreterWeak().lock();
    gui->StartDraw();
    const auto viewport = interpreter->mGameWindowViewport;
    auto dimensions = interpreter->mCurDimensions;
    dimensions.aspect_ratio = (float)dimensions.width / (float)std::max(1u, dimensions.height); // (the game asks for it in its next step)
    // (so the game draws into a frame of its own, not into the window)
    interpreter->mGameWindowViewport = { 0, 0, 1, 1 };
    if (sShows) {
        Fast::VREyeParams eye = VR::MiniatureView(sEye, sLook.fov, sPart.Now(), Size(), true, 0.0f);
        // What's flat lies on the glass, before all else, and fills it like the game's own picture. (A bit of depth has to be left: the
        // parts of what the displays are made of cover each other)
        constexpr float kGlass = 0.1f, kDepth = 0.0005f; // (meters)
        eye.screenDistance = kGlass + kDepth;
        eye.screenDepth = kDepth;
        eye.screenHalfHeight = (eye.tanUp - eye.tanDown) * 0.5f * kGlass;
        eye.screenHalfWidth = eye.screenHalfHeight * 4.0f / 3.0f;
        for (int i = 0; i < 4; i++) {
            eye.screenView[i][i] = 1.0f;
        }
        eye.screenView[3][0] = (eye.tanRight + eye.tanLeft) * 0.5f * kGlass;
        eye.screenView[3][1] = (eye.tanUp + eye.tanDown) * 0.5f * kGlass;
        if (Places() || Lost()) {
            eye.screenView[3][2] = 1000.0f; // (behind the camera: the pause screen would be in the way)
        }
        interpreter->SetVREye(&eye);
    }
    const float share = sShows ? Smooth(sThere) * sGameShare : 1.0f - Smooth(sRoom);
    interpreter->StartFrame();
    interpreter->Run((share > 0.0f) ? commands : sNothing, matrices);
    const uint32_t picture = (uint32_t)interpreter->mGfxFrameBuffer;
    if (sShows) {
        interpreter->SetVREye(nullptr);
    }
    interpreter->mGameWindowViewport = viewport;
    interpreter->mCurDimensions = dimensions;
    interpreter->mGfxFrameBuffer = 0; // (all of it is in the window already)
    ArCamera::Show(picture, share, interpreter->mGfxCurrentWindowDimensions.width, interpreter->mGfxCurrentWindowDimensions.height);
    gui->EndDraw();
    interpreter->EndFrame();
    return true;
}

// ---- Fingers, a gamepad, and what's on the screen ------------------------------------------------------------------------------

void Watch(const SDL_Event* event) {
    if (!Places() || Handheld::MenuOpen()) {
        return;
    }
    std::lock_guard lock(sFingerLock);
    switch (event->type) {
        case SDL_CONTROLLERBUTTONDOWN:
            sByPad = true;
            sWishes.take |= (event->cbutton.button == SDL_CONTROLLER_BUTTON_A);
            return;
        case SDL_FINGERDOWN:
        case SDL_FINGERMOTION:
        case SDL_FINGERUP:
            break;
        default:
            return;
    }
    const Finger now = { event->tfinger.fingerId, event->tfinger.x * sAspect, event->tfinger.y };
    const auto it = std::find_if(sFingers.begin(), sFingers.end(), [&](const Finger& f) { return f.name == now.name; });
    if (event->type == SDL_FINGERDOWN) {
        sByPad = false;
        if (it == sFingers.end()) {
            sFingers.push_back(now);
        }
        sTaps = sFingers.size() == 1;
        sPinched = !sTaps;
        sTouched = Clock::now();
        return;
    }
    if (it == sFingers.end()) {
        return;
    }
    if (event->type == SDL_FINGERUP) {
        if (sTaps && (Clock::now() - sTouched < milliseconds(600))) {
            sWishes.take = true;
        }
        sTaps = false;
        sFingers.erase(it);
        return;
    }
    if (sFingers.size() == 1) {
        if (sTaps && (hypotf(now.x - it->x, now.y - it->y) < 0.03f)) {
            return;
        }
        sTaps = false; // (it's on its way somewhere)
        sWishes.lift -= sPinched ? 0.0f : now.y - it->y;
        *it = now;
        return;
    }
    if (it - sFingers.begin() < 2) {
        const Finger& other = sFingers[1 - (it - sFingers.begin())];
        const float x = it->x - other.x, y = it->y - other.y, toX = now.x - other.x, toY = now.y - other.y;
        const float before = hypotf(x, y), after = hypotf(toX, toY);
        if ((before > 0.02f) && (after > 0.02f)) {
            sWishes.larger *= after / before;
            // (seen from above, and the screen's y points down)
            sWishes.turn -= remainderf(atan2f(toY, toX) - atan2f(y, x), 2.0f * VR::kPi);
        }
    }
    *it = now;
}

bool Back() {
    if (!Places()) {
        return false;
    }
    sNotNow = !sPlaced && ((sMode != 0) || CoopNet_IsOn());
    StopPlacing();
    return true;
}

void Window::Draw() {
    if (Handheld::MenuOpen() || !(sOn || sShows)) {
        return;
    }
    ImGuiViewport* screen = ImGui::GetMainViewport();
    ImDrawList* list = ImGui::GetForegroundDrawList(screen);
    if (Places() && sLook.tracked && ((sPlacing == Placing::Choosing) ? sPlan : sLook.placed)) {
        DrawGround(list, screen, Smooth(sRoom));
        DrawMarkers(list, screen, Smooth(sRoom));
    }
    if (const std::string words = WordsNow(); !words.empty()) {
        DrawWords(list, screen, words);
    }
}

void DrawMenu() {
    if (!UIWidgets::BeginMenu("AR")) {
        return;
    }
    ImGui::Dummy(ImVec2(400.0f, 0.0f));
    UIWidgets::CVarCheckbox("Play on my table (AR)", kSwitch, {
        .tooltip = "Your camera shows your table, and the game stands on it as a miniature: the flights through Corneria and Meteo. Everything "
                   "else fills the screen as always. If you play together at one table, with printed markers on it, the miniature stands at the "
                   "same place for everybody who has it in AR",
    });
    const bool on = CVarGetInteger(kSwitch, 0) != 0;
    if (UIWidgets::Button("Choose its place", { .tooltip = "Point the camera at the table, and tap where it should stand", .disabled = !on })) {
        StartPlacing(true);
        Handheld::CloseMenu();
    }
    UIWidgets::CVarSliderFloat("Size", kSize, kSmallest, kLargest, kStandardSize, {
        .tooltip = "At 1.0 it's 1 m wide and 2 m long, and the Arwing about 6 cm wide",
        .format = "%.2f",
        .step = 0.05f,
    });
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 400.0f);
    if (const std::string words = WordsTogether(); !words.empty()) {
        ImGui::TextWrapped("%s", words.c_str());
    }
    if (on && (ArCamera::State() == Is::Starting)) {
        const std::string words = ArCamera::Words();
        ImGui::TextWrapped("%s", words.empty() ? "The camera starts" : words.c_str());
    } else if (!on && !sWhyNot.empty()) {
        ImGui::TextWrapped("%s", sWhyNot.c_str());
    }
    ImGui::Separator();
    // (Google wants everybody to know that its service is used)
    ImGui::TextDisabled("This application runs on Google Play Services for AR (ARCore), which is provided by Google and governed by the "
                        "Google Privacy Policy. It follows how this device moves through the room, only while AR is on. The camera's "
                        "picture stays on this device");
    ImGui::PopTextWrapPos();
    if (UIWidgets::Button("Google Privacy Policy")) {
        SDL_OpenURL("https://policies.google.com/privacy");
    }
    ImGui::EndMenu();
}

} // namespace ArTable

#endif
