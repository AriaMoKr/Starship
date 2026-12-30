#pragma once

// @ar: The miniature, wherever it is shown: in the player's room by the headset (VRRoom.h), or on a table that a tablet's camera
// sees (port/handheld/ArTable.cpp). How large it is, how much of the level it shows and where it ends, and what an eye or a camera
// sees of it. And the maths for that, which VRManager.cpp uses, too.

#ifdef ENABLE_VR
#include <openxr/openxr.h>
#else
// (what this needs of OpenXR's types, where there's no headset)
struct XrVector3f {
    float x, y, z;
};
struct XrQuaternionf {
    float x, y, z, w;
};
struct XrPosef {
    XrQuaternionf orientation;
    XrVector3f position;
};
struct XrFovf {
    float angleLeft, angleRight, angleUp, angleDown;
};
#endif

#include <Fast3D/interpreter.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

// Where the player's ship is in the miniature: game units, from its origin
extern "C" void VR_MiniatureShip(float* x, float* y, float* z);

namespace VR {

constexpr float kPi = 3.14159265358979f;

// ---- Maths (row-vector convention, matching the Fast3D interpreter) ----------------------------------------------------

inline void QuatToRows(const XrQuaternionf& q, float r[3][3]) {
    // Column-vector rotation matrix R; stored so that r[i][j] = R_ij
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    r[0][0] = 1 - 2 * (y * y + z * z);
    r[0][1] = 2 * (x * y - z * w);
    r[0][2] = 2 * (x * z + y * w);
    r[1][0] = 2 * (x * y + z * w);
    r[1][1] = 1 - 2 * (x * x + z * z);
    r[1][2] = 2 * (y * z - x * w);
    r[2][0] = 2 * (x * z - y * w);
    r[2][1] = 2 * (y * z + x * w);
    r[2][2] = 1 - 2 * (x * x + y * y);
}

// View matrix for a pose, as a row-vector matrix: v_eye = v_world * M, with translation scaled by `scale`
inline void PoseToViewMatrix(const XrPosef& pose, float scale, float m[4][4]) {
    float r[3][3];
    QuatToRows(pose.orientation, r);
    const float p[3] = { pose.position.x * scale, pose.position.y * scale, pose.position.z * scale };
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            m[i][j] = r[i][j];
        }
        m[i][3] = 0.0f;
    }
    for (int j = 0; j < 3; j++) {
        m[3][j] = -(p[0] * r[0][j] + p[1] * r[1][j] + p[2] * r[2][j]);
    }
    m[3][3] = 1.0f;
}

inline XrVector3f Rotate(const XrQuaternionf& q, const XrVector3f& v) {
    float r[3][3];
    QuatToRows(q, r);
    return { r[0][0] * v.x + r[0][1] * v.y + r[0][2] * v.z, r[1][0] * v.x + r[1][1] * v.y + r[1][2] * v.z,
             r[2][0] * v.x + r[2][1] * v.y + r[2][2] * v.z };
}

inline XrQuaternionf Conjugate(const XrQuaternionf& q) {
    return { -q.x, -q.y, -q.z, q.w };
}

inline XrQuaternionf Multiply(const XrQuaternionf& a, const XrQuaternionf& b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}

inline XrVector3f Minus(const XrVector3f& a, const XrVector3f& b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

inline float Dot(const XrVector3f& a, const XrVector3f& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline XrQuaternionf Turned(float radians) {
    return { 0.0f, sinf(radians * 0.5f), 0.0f, cosf(radians * 0.5f) };
}

// ---- The miniature -----------------------------------------------------------------------------------------------------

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

// Seconds it takes to show more of the level, or less
constexpr float kExtentTime = 2.0f;

// How much of the level the miniature shows: when the level opens up, that changes, but slowly
class ShownPart {
  public:
    // In each of the game's steps. mode: what the game would like (VR_ARMode)
    void Step(int32_t mode) {
        const Extent* const extent = (mode == 3) ? &kInSpace : (mode == 2) ? &kInTheOpen : &kOnRails;
        if ((mode != 0) && (extent != becomes)) {
            was = Now();
            becomes = extent;
            extended = 0.0f;
        }
    }
    // With each picture. seen: it was in one before, else it can change at once
    void Pass(float seconds, bool seen) {
        extended = seen ? (std::min)(extended + seconds / kExtentTime, 1.0f) : 1.0f;
    }
    Extent Now() const {
        const float share = extended * extended * (3.0f - 2.0f * extended);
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

  private:
    Extent was = kOnRails; // how much of the level it showed before, and what it shows now or soon
    const Extent* becomes = &kOnRails;
    float extended = 1.0f; // how far it's on the way there (1)
};

// A camera can stand in the middle of the miniature. Then cliffs and buildings come right by its lens, and there'd be
// nothing else to see for seconds. So what's between it and the ship ends at a slope, which takes the place of the upper
// edge (nothing that's close to it reaches up there): the slope begins on the ground where the picture does, and leaves
// the picture just before the ship. What's farther away than that is as high as it is. From beside the miniature only
// what comes closer than a hand's width or two is cut off
inline void KeepLensFree(const XrPosef& lens, const XrFovf& fov, const Extent& extent, float unitsPerMeter, float edge[4]) {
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

// What an eye or a camera sees of the miniature. eye: where it is, as seen from the miniature's origin and turned as that is (in
// meters). size: how large the miniature is made (1: as above). outside: it can be in the middle of it. lean: how far the near
// end leans over to the front (radians). Where 2D content goes (screenView and the rest) is up to the caller
inline Fast::VREyeParams MiniatureView(const XrPosef& eye, const XrFovf& fov, const Extent& extent, float size, bool outside,
                                       float lean) {
    Fast::VREyeParams params = {};
    params.show = Fast::VRShow::Miniature;
    const float unitsPerMeter = extent.unitsPerMeter / size;
    PoseToViewMatrix(eye, unitsPerMeter, params.anchorView);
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
        KeepLensFree(eye, fov, extent, unitsPerMeter, params.edges[5]);
    }
    // How far away its farthest corner is, and a bit more for what flies beyond the edges
    const XrVector3f at = { eye.position.x * unitsPerMeter, eye.position.y * unitsPerMeter,
                            eye.position.z * unitsPerMeter };
    const float x = fabsf(at.x) + extent.side;
    const float y = (std::max)(at.y + extent.below, extent.above - at.y);
    const float z = (std::max)(at.z + extent.ahead, extent.behind - at.z);
    params.farthest = sqrtf(x * x + y * y + z * z) * 1.25f;
    params.view[0][0] = params.view[1][1] = params.view[2][2] = params.view[3][3] = 1.0f; // (until the game tells it)
    params.tanLeft = tanf(fov.angleLeft);
    params.tanRight = tanf(fov.angleRight);
    params.tanUp = tanf(fov.angleUp);
    params.tanDown = tanf(fov.angleDown);
    return params;
}

} // namespace VR
