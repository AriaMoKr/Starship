#pragma once

// @ar: AR, in the app for the headset itself: the player sees their own room, and the game is in it: behind a window that
// hangs there (menus, map, cutscenes and most levels), or as a miniature that stands there (a flight through a level that
// is made for it, see VR_ARMode in fox_vrstate.c). Both keep their places in the room; while the game is paused or the
// headset's menu is open, the grips move them. In the photo pause the player can hide the miniature for a while, to see
// what's behind it: a tablet with the live view (VRLive.h), which goes on showing it. VRManager.cpp includes this.

#include "VRPassthrough.h"
#include "VRMiniature.h"

#include <nlohmann/json.hpp>

// What the game would like now: 0 the window, 1 the miniature, 2 one that shows more of the level, 3 one in space
extern "C" int32_t VR_ARMode(void);
// The game is paused, or stands still for pictures
extern "C" int32_t VR_Paused(void);
extern "C" bool VR_PhotoPause(void);
extern "C" bool VR_InLevel(void);

namespace VR {
namespace {

using Fast::VRShow;

constexpr const char* kCvarRoom = "gVR.AR";

// Where the window or the miniature is: meters from where the player's eyes were when they last recentered (to the right,
// up, towards them), turned to the left by so many degrees, and how large it is (1: as below)
struct Place {
    float x, y, z, turn, size;
};
struct PlaceSetting {
    const char* names[5];
    Place standard;
    float reach; // how much farther than the hands it moves
};
constexpr PlaceSetting kWindowPlace = {
    { "gVR.ARWindowX", "gVR.ARWindowY", "gVR.ARWindowZ", "gVR.ARWindowTurn", "gVR.ARWindowSize" },
    { 0.0f, 0.0f, -2.0f, 0.0f, 1.0f },
    2.5f,
};
constexpr PlaceSetting kMiniaturePlace = {
    { "gVR.ARX", "gVR.ARY", "gVR.ARZ", "gVR.ARTurn", "gVR.ARSize" },
    { 0.0f, -0.5f, -0.8f, 0.0f, 1.0f },
    1.0f,
};
constexpr float kSmallest = 0.3f, kLargest = 3.0f;

// The window, in meters
constexpr float kWindowWidth = 2.1f;
constexpr float kWindowHeight = kWindowWidth * 3.0f / 4.0f;

// The panel at its far end with the shields, the score and the radio: how high its middle is above the ground, how far
// away it is, and half its height (meters)
constexpr float kPanelUp = 0.68f, kPanelAhead = 1.84f, kPanelHalfHeight = 0.66f;

// Seconds the window takes to open or close, and the miniature to come or go
constexpr float kOpenTime = 0.25f;

XrVector3f Between(const XrPosef& a, const XrPosef& b) {
    return { (a.position.x + b.position.x) * 0.5f, (a.position.y + b.position.y) * 0.5f,
             (a.position.z + b.position.z) * 0.5f };
}

class Room {
  public:
    // The extensions it wants, of those the headset has
    void AddExtensions(const std::vector<XrExtensionProperties>& offered, std::vector<const char*>& enabled) {
        offersRoom = HasExtension(offered, Passthrough::kExtension);
        tellsWhenReady = offersRoom && HasExtension(offered, Passthrough::kResumedExtension);
        if (offersRoom) {
            enabled.push_back(Passthrough::kExtension);
        }
        if (tellsWhenReady) {
            enabled.push_back(Passthrough::kResumedExtension);
        }
    }
    // Meta's headsets have functions to show the room (VRPassthrough.h). Others, like the Steam Frame, show it wherever the
    // app's picture lets it through, when xrEndFrame asks for that. (Tools that bring Quest games to the Frame imitate
    // Meta's functions there. Its own way is the safer one)
    void Start(XrInstance instance, XrSystemId system, XrSession session, bool steamFrame) {
        blends = steamFrame && OffersBlending(instance, system);
        if (!blends && !(offersRoom && room.Create(instance, system, session, tellsWhenReady, [](bool error, const char* text) {
                VrLog(error, "AR: %s", text);
            }))) {
            blends = OffersBlending(instance, system);
        }
        VR_LOG_INFO("AR: %s", blends             ? "this headset can show the player's room, by blending"
                              : room.Available() ? "this headset can show the player's room"
                                                 : "not on this headset");
    }
    void Stop() {
        room.Destroy();
        *this = Room{};
    }
    void HandleEvent(const XrEventDataBuffer& event) {
        room.HandleEvent(event);
    }

    bool Available() const {
        return blends || room.Available();
    }
    // How the game is shown. It only changes between two of the game's steps (Step): a step's pictures are made for one way
    VRShow Showing() const {
        return show;
    }

    // One of the game's steps is over
    void Step() {
        const int32_t mode = VR_ARMode();
        const VRShow wanted = Wanted(mode);
        part.Step(mode);
        // (The headset may show nothing now)
        const bool away = std::chrono::steady_clock::now() - lastPicture > std::chrono::milliseconds(200);
        // The game stays around the player until the headset's cameras are on: else they'd be in the dark for a moment
        starting = (show == VRShow::Around) && (wanted != VRShow::Around) && !away && !Ready();
        if ((wanted == show) || starting) {
            leaving = false;
            return;
        }
        // Between the window and the miniature the first goes before the other comes
        leaving = (wanted != VRShow::Around) && (show != VRShow::Around) && !away;
        if (!leaving || (open <= 0.0f)) {
            show = wanted;
            leaving = false;
            open = 0.0f;
            VR_LOG_INFO("AR: %s", (show == VRShow::Around)      ? "off"
                                  : (show == VRShow::Miniature) ? "the miniature"
                                                                : "the window");
        }
    }

    // A picture for the headset is about to be made, for eyes that are there
    void Picture(const XrVector3f& eyes) {
        head = eyes;
        const auto now = std::chrono::steady_clock::now();
        const float passed = (std::min)(std::chrono::duration<float>(now - lastPicture).count(), 0.1f);
        lastPicture = now;
        room.Show((show != VRShow::Around) || starting);
        if (leaving) {
            open = (std::max)(open - passed / kOpenTime, 0.0f);
        } else if (Ready()) {
            open = (std::min)(open + passed / kOpenTime, 1.0f);
        }
        seen = (std::clamp)(seen + (hidden ? -passed : passed) / kOpenTime, 0.0f, 1.0f);
        part.Pass(passed, (show == VRShow::Miniature) && (open > passed / kOpenTime)); // (else nobody has seen it yet)
    }

    // Whether the miniature is hidden from the player, who sees it on a tablet then
    void Hide(bool on) {
        if ((on != hidden) && (!on || (show == VRShow::Miniature))) {
            hidden = on;
            VR_LOG_INFO("AR: the miniature is %s", on ? "hidden from the player" : "there again");
        }
    }
    bool Hidden() const {
        return hidden;
    }

    // While the game is paused or the menu is open the grips move the window or the miniature: with one hand it's held,
    // with both it's also made larger or smaller. (A grip that was squeezed before, to boost or brake, has to let go first.
    // And while it's hidden, the hands are for the tablet)
    void Move(XrSpace localSpace, XrTime time, const std::array<XrSpace, 2>& spaces, const float grips[2], bool allowed) {
        if ((show == VRShow::Around) || leaving || hidden) {
            allowed = false;
        }
        std::array<bool, 2> holds = {};
        std::array<XrPosef, 2> now = {};
        for (int i = 0; i < 2; i++) {
            XrSpaceLocation at = { XR_TYPE_SPACE_LOCATION };
            constexpr XrSpaceLocationFlags kKnown =
                XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            letGo[i] = allowed && (letGo[i] || (grips[i] < 0.3f));
            holds[i] = letGo[i] && (grips[i] > (held[i] ? 0.3f : 0.6f)) && (spaces[i] != XR_NULL_HANDLE) &&
                       XR_SUCCEEDED(xrLocateSpace(spaces[i], localSpace, time, &at)) &&
                       ((at.locationFlags & kKnown) == kKnown);
            now[i] = at.pose;
        }
        const PlaceSetting& setting = Setting();
        if (holds != held) {
            if ((held[0] || held[1]) && !holds[0] && !holds[1]) {
                CVarSave(); // (now: on the headset "with the next frame" only comes while the menu is open)
            }
            held = holds;
            hands = now;
            from = Read(setting);
        }
        if (!held[0] && !held[1]) {
            return;
        }
        Place to = from;
        XrVector3f middle, middleNow;
        float turned = 0.0f, larger = 1.0f;
        if (held[0] && held[1]) {
            const XrVector3f a = Minus(hands[1].position, hands[0].position), b = Minus(now[1].position, now[0].position);
            const float before = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
            larger = sqrtf(b.x * b.x + b.y * b.y + b.z * b.z) / (std::max)(before, 0.05f);
            larger = (std::clamp)(larger, kSmallest / from.size, kLargest / from.size);
            turned = atan2f(-b.z, b.x) - atan2f(-a.z, a.x);
            middle = Between(hands[0], hands[1]);
            middleNow = Between(now[0], now[1]);
        } else {
            const int i = held[0] ? 0 : 1;
            // (only the part of the hand's turn that is around the vertical)
            const XrQuaternionf turn = Multiply(now[i].orientation, Conjugate(hands[i].orientation));
            turned = 2.0f * atan2f(turn.y, turn.w);
            middle = hands[i].position;
            middleNow = now[i].position;
        }
        XrVector3f arm = Minus({ from.x, from.y, from.z }, middle);
        if (show == VRShow::Miniature) {
            arm = Rotate(Turned(turned), { arm.x * larger, arm.y * larger, arm.z * larger });
            to.turn = from.turn + turned * 180.0f / kPi;
        }
        to.x = middleNow.x + arm.x + (middleNow.x - middle.x) * (setting.reach - 1.0f);
        to.y = middleNow.y + arm.y + (middleNow.y - middle.y) * (setting.reach - 1.0f);
        to.z = middleNow.z + arm.z + (middleNow.z - middle.z) * (setting.reach - 1.0f);
        to.size = from.size * larger;
        if (show == VRShow::Window) {
            to.turn = atan2f(-to.x, -to.z) * 180.0f / kPi; // it always faces the player's seat
        }
        Write(setting, to);
    }

    // What an eye sees. Or, outside, a camera somewhere in the room (VROutside.h): it's only about the miniature then
    Fast::VREyeParams Eye(const XrView& view, bool outside = false) const {
        const Place place = Read(Setting());
        const XrQuaternionf back = Conjugate(Turned(place.turn * kPi / 180.0f));
        // The eye as seen from the window or the miniature
        const XrPosef eye = { Multiply(back, view.pose.orientation),
                              Rotate(back, Minus(view.pose.position, { place.x, place.y, place.z })) };
        Fast::VREyeParams params = {};
        params.show = show;
        if (show == VRShow::Window) {
            // From the player's seat it looks exactly like a monitor
            const XrVector3f seat = Rotate(back, { -place.x, -place.y, -place.z });
            const float away = (std::max)(seat.z, 0.3f);
            params.windowEye[0] = (eye.position.x - seat.x) / (kWindowWidth * place.size * 0.5f);
            params.windowEye[1] = (eye.position.y - seat.y) / (kWindowHeight * place.size * 0.5f);
            params.windowEye[2] = (std::max)(eye.position.z / away, 0.05f);
            params.windowDepth = 400.0f; // (the game tells it for each scene, gSPVRWindowDepth)
            return params;
        }
        const Extent extent = part.Now();
        const float lean = outside ? 0.0f : Lean(extent, extent.unitsPerMeter / place.size);
        params = MiniatureView(eye, view.fov, extent, place.size, outside, lean);
        const XrPosef panel = { eye.orientation,
                                Minus(eye.position, { 0.0f, kPanelUp * place.size, -kPanelAhead * place.size }) };
        PoseToViewMatrix(panel, 1.0f, params.screenView);
        if (outside) {
            params.screenView[3][2] = 1000.0f; // (behind the camera: the panel only faces the player)
        }
        params.screenHalfHeight = kPanelHalfHeight * place.size;
        params.screenHalfWidth = params.screenHalfHeight * 4.0f / 3.0f;
        params.screenDepth = 0.02f;
        return params;
    }

    // Where something in the room is, in the miniature (game units, from its origin)
    XrVector3f InMiniature(const XrVector3f& there) const {
        const Place place = Read(kMiniaturePlace);
        const XrVector3f at = Rotate(Conjugate(Turned(place.turn * kPi / 180.0f)),
                                     Minus(there, { place.x, place.y, place.z }));
        const float unitsPerMeter = part.Now().unitsPerMeter / place.size;
        return { at.x * unitsPerMeter, at.y * unitsPerMeter, at.z * unitsPerMeter };
    }
    // Where the player's ship is, seen as part of the miniature: in the space that everything is drawn in
    XrVector3f Ship() const {
        const Place place = Read(kMiniaturePlace);
        const float unitsPerMeter = part.Now().unitsPerMeter / place.size;
        XrVector3f ship;
        VR_MiniatureShip(&ship.x, &ship.y, &ship.z);
        const XrVector3f at = Rotate(Turned(place.turn * kPi / 180.0f),
                                     { ship.x / unitsPerMeter, ship.y / unitsPerMeter, ship.z / unitsPerMeter });
        return { place.x + at.x, place.y + at.y, place.z + at.z };
    }
    // And the player's eyes
    XrVector3f Viewer() const {
        return InMiniature(head);
    }
    // Where it stands in the room, for the pictures from outside
    nlohmann::json Facts() const {
        const Place place = Read(kMiniaturePlace);
        return { { "place", { place.x, place.y, place.z } }, { "turn", place.turn }, { "size", place.size },
                 { "unitsPerMeter", part.Now().unitsPerMeter / place.size } };
    }

    // How much of the miniature is there (its pictures are faded with it)
    float Share() const {
        return Eased() * (std::clamp)(gameShare, 0.0f, 1.0f);
    }
    // And for the player's own eyes
    float PlayersShare() const {
        return (show == VRShow::Miniature) ? Share() * Smooth(seen) : Share();
    }
    void SetGameShare(float share) {
        gameShare = share;
    }

    // The room, to be handed in before anything else (nullptr: it isn't shown)
    const XrCompositionLayerBaseHeader* Layer() const {
        return ((show != VRShow::Around) || starting) ? room.Layer() : nullptr;
    }
    // For xrEndFrame. With ALPHA_BLEND there has to be a picture of the whole view, too, and the room shows where it's empty
    XrEnvironmentBlendMode BlendMode() const {
        return (blends && (show != VRShow::Around)) ? XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND
                                                    : XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    }
    // The window's place and size, and which rows of its picture show (it opens from the middle). False: it's closed
    bool Window(XrCompositionLayerQuad& quad, int32_t height) const {
        const Place place = Read(kWindowPlace);
        const int32_t rows = (int32_t)std::lround(Eased() * height * 0.5f) * 2;
        if (rows <= 0) {
            return false;
        }
        quad.pose = { Turned(place.turn * kPi / 180.0f), { place.x, place.y, place.z } };
        quad.size = { kWindowWidth * place.size, kWindowHeight * place.size * rows / height };
        quad.subImage.imageRect.offset.y += (height - rows) / 2;
        quad.subImage.imageRect.extent.height = rows;
        return true;
    }

    // Where the miniature stands, for a table with several players (VRTable.h)
    struct Stand {
        XrVector3f at;
        float turn, size; // (radians)
    };
    Stand Miniature() const {
        const Place place = Read(kMiniaturePlace);
        return { { place.x, place.y, place.z }, place.turn * kPi / 180.0f, place.size };
    }
    static void PutMiniature(const Stand& stand) {
        Write(kMiniaturePlace, { stand.at.x, stand.at.y, stand.at.z, stand.turn * 180.0f / kPi,
                                 (std::clamp)(stand.size, kSmallest, kLargest) });
    }
    bool MiniatureHeld() const {
        return (show == VRShow::Miniature) && (held[0] || held[1]);
    }

    // Puts both back where they were at the start
    static void PutBack() {
        Write(kWindowPlace, kWindowPlace.standard);
        Write(kMiniaturePlace, kMiniaturePlace.standard);
    }

  private:
    static bool OffersBlending(XrInstance instance, XrSystemId system) {
        std::array<XrEnvironmentBlendMode, 8> modes = {};
        uint32_t count = 0;
        return XR_SUCCEEDED(xrEnumerateEnvironmentBlendModes(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
                                                             (uint32_t)modes.size(), &count, modes.data())) &&
               std::count(modes.begin(), modes.begin() + count, XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND) > 0;
    }
    // The player sees the room
    bool Ready() const {
        return blends || room.Ready();
    }
    VRShow Wanted(int32_t mode) const {
        // STARSHIP_COOP_TEST_AR=1 (see CoopTest.c): AR is on. =window: and never the miniature
        static const char* sTest = getenv("STARSHIP_COOP_TEST_AR");
        if (!Available() || (!CVarGetInteger(kCvarRoom, 0) && (sTest == nullptr))) {
            return VRShow::Around;
        }
        const bool window = (sTest != nullptr) && (strcmp(sTest, "window") == 0);
        return ((mode != 0) && !window) ? VRShow::Miniature : VRShow::Window;
    }
    const PlaceSetting& Setting() const {
        return (show == VRShow::Miniature) ? kMiniaturePlace : kWindowPlace;
    }
    static Place Read(const PlaceSetting& s) {
        return { CVarGetFloat(s.names[0], s.standard.x), CVarGetFloat(s.names[1], s.standard.y),
                 CVarGetFloat(s.names[2], s.standard.z), CVarGetFloat(s.names[3], s.standard.turn),
                 (std::clamp)(CVarGetFloat(s.names[4], s.standard.size), kSmallest, kLargest) };
    }
    static void Write(const PlaceSetting& s, const Place& place) {
        const float values[5] = { (std::clamp)(place.x, -5.0f, 5.0f), (std::clamp)(place.y, -3.0f, 3.0f),
                                  (std::clamp)(place.z, -5.0f, 5.0f), remainderf(place.turn, 360.0f), place.size };
        for (int i = 0; i < 5; i++) {
            CVarSetFloat(s.names[i], values[i]);
        }
    }
    static float Smooth(float share) {
        return share * share * (3.0f - 2.0f * share);
    }
    float Eased() const {
        return Smooth(open);
    }
    // The miniature's near end leans over to the front (radians) when the player's face would be too close to it, or in
    // it. So what comes at the face fades away before, and lower down, where the ship is, everything can still be seen
    float Lean(const Extent& extent, float unitsPerMeter) const {
        const XrVector3f eyes = Viewer();
        const float past = eyes.z - extent.behind, clear = extent.face * unitsPerMeter;
        if ((extent.face <= 0.0f) || (past >= clear) || (eyes.y <= 0.0f)) {
            return 0.0f;
        }
        const float away = (std::max)(sqrtf(past * past + eyes.y * eyes.y), clear);
        return (std::clamp)(atan2f(eyes.y, past) - acosf(clear / away), 0.0f, kPi / 3.0f);
    }

    bool offersRoom = false;
    bool tellsWhenReady = false;
    bool blends = false; // the headset shows the room by BlendMode(), not by Layer()
    Passthrough room;
    VRShow show = VRShow::Around;
    bool starting = false; // the room is about to come into view
    bool leaving = false;
    bool hidden = false;    // the player doesn't want to see the miniature just now
    float seen = 1.0f;      // how much of it they see
    float open = 0.0f;      // how far the window is open, or how much of the miniature is there
    float gameShare = 1.0f; // the miniature: how much of it the game's own fades leave
    ShownPart part;         // how much of the level the miniature shows
    XrVector3f head = {};   // the middle between the player's eyes
    std::chrono::steady_clock::time_point lastPicture = {};
    // Moving: which hands may take it, which ones hold it, where they and it were when they took it
    std::array<bool, 2> letGo = {};
    std::array<bool, 2> held = {};
    std::array<XrPosef, 2> hands = {};
    Place from = {};
};

Room sRoom;

} // namespace
} // namespace VR
