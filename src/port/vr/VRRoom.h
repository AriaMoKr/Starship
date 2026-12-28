#pragma once

// @ar: AR, in the app for the headset itself: the player sees their own room, and the game is in it: behind a window that
// hangs there (menus, map, cutscenes and most levels), or as a miniature that stands there (a flight through a level that
// is made for it, see VR_ARMode in fox_vrstate.c). Both keep their places in the room; while the game is paused or the
// headset's menu is open, the grips move them. In the photo pause the player can hide the miniature for a while, to see
// what's behind it: a tablet with the live view (VRLive.h), which goes on showing it. VRManager.cpp includes this.

#include "VRPassthrough.h"

#include <nlohmann/json.hpp>

// What the game would like now: 0 the window, 1 the miniature, 2 one that shows more of the level, 3 one in space
extern "C" int32_t VR_ARMode(void);
// The game is paused, or stands still for pictures
extern "C" int32_t VR_Paused(void);
extern "C" bool VR_PhotoPause(void);
extern "C" bool VR_InLevel(void);
// Where the player's ship is in the miniature: game units, from its origin
extern "C" void VR_MiniatureShip(float* x, float* y, float* z);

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

// The miniature: game units per meter, and where it ends, as seen from its origin (the ground under the ship): to both
// sides, behind, ahead, above and below, and how wide its soft edges are there. And how close things may come to the
// player's face, in meters (0: as they like)
struct Extent {
    float unitsPerMeter;
    float side, sideSoft;
    float behind, behindSoft;
    float ahead, aheadSoft;
    float above, aboveSoft;
    float below, belowSoft;
    float face;
};
// On rails it's 1 m wide and 2 m long, and an Arwing about 6 cm wide. (The ships fly up to 1100 to both sides, and what the
// level brings appears from 5000 ahead on)
constexpr Extent kOnRails = { 2500.0f, 1250.0f, 200.0f, 450.0f, 150.0f, 4700.0f, 1200.0f, 1900.0f, 400.0f,
                              // (the ground lies at -18 to 6: explosions shake it)
                              45.0f, 15.0f, 0.0f };
// Where the ship flies in every direction it shows more of the level: it's 1.6 m wide, and everything is a third smaller
constexpr Extent kInTheOpen = { 3750.0f, 3000.0f, 450.0f, 675.0f, 225.0f, 7050.0f, 1800.0f, 2850.0f, 600.0f,
                                45.0f, 15.0f, 0.0f };
// In space it's as large as that. There the ship flies almost twice as high and low as over land, and what the level
// brings appears from 7000 ahead on, at every height: also at that of the player's eyes
constexpr Extent kInSpace = { 3750.0f, 3000.0f, 450.0f, 675.0f, 225.0f, 7050.0f, 1800.0f, 3600.0f, 600.0f,
                              1000.0f, 500.0f, 0.15f };
// The panel at its far end with the shields, the score and the radio: how high its middle is above the ground, how far
// away it is, and half its height (meters)
constexpr float kPanelUp = 0.68f, kPanelAhead = 1.84f, kPanelHalfHeight = 0.66f;

// Seconds the window takes to open or close, and the miniature to come or go; and to show more of the level, or less
constexpr float kOpenTime = 0.25f;
constexpr float kExtentTime = 2.0f;

XrQuaternionf Multiply(const XrQuaternionf& a, const XrQuaternionf& b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}

XrVector3f Minus(const XrVector3f& a, const XrVector3f& b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

float Dot(const XrVector3f& a, const XrVector3f& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

XrVector3f Between(const XrPosef& a, const XrPosef& b) {
    return { (a.position.x + b.position.x) * 0.5f, (a.position.y + b.position.y) * 0.5f,
             (a.position.z + b.position.z) * 0.5f };
}

XrQuaternionf Turned(float radians) {
    return { 0.0f, sinf(radians * 0.5f), 0.0f, cosf(radians * 0.5f) };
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
        const Extent* const extent = (mode == 3) ? &kInSpace : (mode == 2) ? &kInTheOpen : &kOnRails;
        if ((mode != 0) && (extent != becomes)) {
            was = ExtentNow();
            becomes = extent;
            extended = 0.0f;
        }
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
        if ((show != VRShow::Miniature) || (open <= passed / kOpenTime)) {
            extended = 1.0f; // (nobody sees it yet)
        } else {
            extended = (std::min)(extended + passed / kExtentTime, 1.0f);
        }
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
        const Extent extent = ExtentNow();
        const float unitsPerMeter = extent.unitsPerMeter / place.size;
        PoseToViewMatrix(eye, unitsPerMeter, params.anchorView);
        const float lean = outside ? 0.0f : Lean(extent, unitsPerMeter);
        const float leanY = sinf(lean) / extent.behindSoft, leanZ = cosf(lean) / extent.behindSoft;
        const float edges[6][4] = {
            { 1.0f / extent.sideSoft, 0.0f, 0.0f, extent.side / extent.sideSoft },
            { -1.0f / extent.sideSoft, 0.0f, 0.0f, extent.side / extent.sideSoft },
            { 0.0f, -leanY, -leanZ, extent.behind * leanZ },
            { 0.0f, 0.0f, 1.0f / extent.aheadSoft, extent.ahead / extent.aheadSoft },
            { 0.0f, 1.0f / extent.belowSoft, 0.0f, extent.below / extent.belowSoft },
            { 0.0f, -1.0f / extent.aboveSoft, 0.0f, extent.above / extent.aboveSoft },
        };
        memcpy(params.edges, edges, sizeof(edges));
        if (outside) {
            KeepLensFree(eye, view.fov, extent, unitsPerMeter, params.edges[5]);
        }
        // How far away its farthest corner is, and a bit more for what flies beyond the edges
        const XrVector3f at = { eye.position.x * unitsPerMeter, eye.position.y * unitsPerMeter,
                                eye.position.z * unitsPerMeter };
        const float x = fabsf(at.x) + extent.side;
        const float y = (std::max)(at.y + extent.below, extent.above - at.y);
        const float z = (std::max)(at.z + extent.ahead, extent.behind - at.z);
        params.farthest = sqrtf(x * x + y * y + z * z) * 1.25f;
        params.view[0][0] = params.view[1][1] = params.view[2][2] = params.view[3][3] = 1.0f; // (until the game tells it)
        params.tanLeft = tanf(view.fov.angleLeft);
        params.tanRight = tanf(view.fov.angleRight);
        params.tanUp = tanf(view.fov.angleUp);
        params.tanDown = tanf(view.fov.angleDown);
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

    // A camera can stand in the middle of the miniature. Then cliffs and buildings come right by its lens, and there'd be
    // nothing else to see for seconds. So what's between it and the ship ends at a slope, which takes the place of the upper
    // edge (nothing that's close to it reaches up there): the slope begins on the ground where the picture does, and leaves
    // the picture just before the ship. What's farther away than that is as high as it is. From beside the miniature only
    // what comes closer than a hand's width or two is cut off
    void KeepLensFree(const XrPosef& lens, const XrFovf& fov, const Extent& extent, float unitsPerMeter,
                      float edge[4]) const {
        constexpr float kClosest = 0.2f, kSoft = 0.025f, kShip = 0.05f; // (meters)
        const XrVector3f &at = lens.position, ahead = Rotate(lens.orientation, { 0.0f, 0.0f, -1.0f });
        const float inside = (std::min)({ extent.side / unitsPerMeter - fabsf(at.x), extent.behind / unitsPerMeter - at.z,
                                          extent.ahead / unitsPerMeter + at.z, extent.above / unitsPerMeter - at.y });
        if (inside < -kClosest) {
            return; // (nothing comes so close)
        }
        XrVector3f ship;
        VR_MiniatureShip(&ship.x, &ship.y, &ship.z);
        ship = Minus({ ship.x / unitsPerMeter, ship.y / unitsPerMeter, ship.z / unitsPerMeter }, at);
        const bool sees = Dot(ahead, ship) > kShip;
        XrVector3f across = ahead; // (the slope's own direction: away from the lens)
        float away = kClosest;
        if (extent.below < 500.0f) { // (in space there's no ground that would have to stay)
            const float level = sqrtf(ahead.x * ahead.x + ahead.z * ahead.z);
            if ((level < 0.3f) || (at.y < 0.03f)) {
                return; // (it looks down from above, where nothing gets in its way; or it lies on the table)
            }
            const XrVector3f heading = { ahead.x / level, 0.0f, ahead.z / level };
            const float down = atan2f(-ahead.y, level), lowest = down - fov.angleDown, highest = fov.angleUp - down;
            // Along the ground, from below the lens
            const float end = (std::min)(kClosest + 2.0f * (std::max)(inside, 0.0f),
                                         sees ? Dot(heading, ship) - kShip : 0.35f);
            const float begin = (std::min)(at.y / tanf((std::clamp)(lowest, 0.1f, 1.5f)) - kSoft * 1.4f, end - 0.05f);
            const float high = (std::max)(at.y + end * tanf((std::clamp)(highest, -1.2f, 1.2f)), 0.05f);
            const float steep = atan2f(high, end - begin);
            across = { sinf(steep) * heading.x, -cosf(steep), sinf(steep) * heading.z };
            away = sinf(steep) * begin + cosf(steep) * at.y;
        }
        if (sees) {
            away = (std::min)(away, Dot(across, ship) - kShip);
        }
        if (away < 0.02f) {
            return;
        }
        edge[0] = across.x / (kSoft * unitsPerMeter);
        edge[1] = across.y / (kSoft * unitsPerMeter);
        edge[2] = across.z / (kSoft * unitsPerMeter);
        edge[3] = -(Dot(across, at) + away) / kSoft;
    }

    // Where something in the room is, in the miniature (game units, from its origin)
    XrVector3f InMiniature(const XrVector3f& there) const {
        const Place place = Read(kMiniaturePlace);
        const XrVector3f at = Rotate(Conjugate(Turned(place.turn * kPi / 180.0f)),
                                     Minus(there, { place.x, place.y, place.z }));
        const float unitsPerMeter = ExtentNow().unitsPerMeter / place.size;
        return { at.x * unitsPerMeter, at.y * unitsPerMeter, at.z * unitsPerMeter };
    }
    // Where the player's ship is, seen as part of the miniature: in the space that everything is drawn in
    XrVector3f Ship() const {
        const Place place = Read(kMiniaturePlace);
        const float unitsPerMeter = ExtentNow().unitsPerMeter / place.size;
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
                 { "unitsPerMeter", ExtentNow().unitsPerMeter / place.size } };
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
        // (@lan: the miniature is seen from another place than the game's camera, and some of what the game does depends on
        // what the camera shows. In a game together that has to be the same in every copy)
        const bool window = ((sTest != nullptr) && (strcmp(sTest, "window") == 0)) || CoopNet_IsOn();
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
    // How much of the level the miniature shows now
    Extent ExtentNow() const {
        const float share = Smooth(extended);
        const auto between = [share](float a, float b) { return a + (b - a) * share; };
        const Extent &a = was, &b = *becomes;
        return { between(a.unitsPerMeter, b.unitsPerMeter),
                 between(a.side, b.side), between(a.sideSoft, b.sideSoft),
                 between(a.behind, b.behind), between(a.behindSoft, b.behindSoft),
                 between(a.ahead, b.ahead), between(a.aheadSoft, b.aheadSoft),
                 between(a.above, b.above), between(a.aboveSoft, b.aboveSoft),
                 between(a.below, b.below), between(a.belowSoft, b.belowSoft),
                 between(a.face, b.face) };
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
    Extent was = kOnRails; // how much of the level the miniature showed before, and what it shows now or soon
    const Extent* becomes = &kOnRails;
    float extended = 1.0f; // how far it's on the way there (1)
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
