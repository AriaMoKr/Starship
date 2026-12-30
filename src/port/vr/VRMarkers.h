#pragma once

// @table: The printed markers on the player's table (android/make_markers.py). The device sees them: the headset with the cameras
// that show the room, a phone or tablet with its own. Its sense of its own place drifts, but a marker that it sees tells it to a few
// millimeters where that is. So a miniature that goes by them stays where it is. And how the markers lie around it is all that
// another device needs to know, to show its own miniature at the very same place on the same table.

#include "VRMiniature.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

namespace VR {

constexpr int kMarkers = 4;

struct Marker {
    bool known = false;
    bool good = false;   // it has been seen from several places, so that's exact
    XrVector3f at = {};  // its middle (meters)
    float turn = 0.0f;   // and how far it's turned around the vertical (radians)
};
// Where they are: in the room, or as seen from the miniature
using Markers = std::array<Marker, kMarkers>;

// How they lie around a miniature that stands there
inline Markers AroundIt(const Markers& room, const XrVector3f& stands, float turn) {
    Markers around = room;
    for (Marker& one : around) {
        one.at = Rotate(Turned(-turn), Minus(one.at, stands));
        one.turn = remainderf(one.turn - turn, 2.0f * kPi);
    }
    return around;
}

// How high the table is that they lie on (0: none is known)
inline float TableOf(const Markers& markers) {
    float height = 0.0f;
    int count = 0;
    for (const Marker& one : markers) {
        height += one.known ? one.at.y : 0.0f;
        count += one.known;
    }
    return height / (std::max)(count, 1); // (in brackets: windows.h has a max of its own)
}

// How they lie around it, as text for the settings, and back: for each its number, x, y, z and turn
inline std::string ToText(const Markers& around) {
    std::string all;
    for (int i = 0; i < kMarkers; i++) {
        const Marker& one = around[i];
        if (one.known) {
            char text[80];
            snprintf(text, sizeof(text), "%d %.4f %.4f %.4f %.4f ", i, one.at.x, one.at.y, one.at.z, one.turn);
            all += text;
        }
    }
    return all;
}
inline std::optional<Markers> FromText(const char* text) {
    Markers around;
    bool any = false;
    for (int i = 0, read = 0; i < kMarkers; i++, text += read) {
        Marker one = { true, true };
        int number = 0;
        if ((sscanf(text, "%d %f %f %f %f %n", &number, &one.at.x, &one.at.y, &one.at.z, &one.turn, &read) < 5) || (number < 0) ||
            (number >= kMarkers)) {
            break;
        }
        around[number] = one;
        any = true;
    }
    return any ? std::optional(around) : std::nullopt;
}

// For the log: how the markers lie around the miniature that's shown. If several devices show it, all of them should say the same
inline std::string TellAround(const Markers& around, float size) {
    char text[80];
    snprintf(text, sizeof(text), "around the miniature (size %.3f)", size);
    std::string all = text;
    for (int i = 0; i < kMarkers; i++) {
        const Marker& one = around[i];
        if (one.known) {
            snprintf(text, sizeof(text), "; %d: %.1f %.1f %.1f cm, %.1f deg", i + 1, one.at.x * 100.0f, one.at.y * 100.0f, one.at.z * 100.0f,
                     one.turn * 180.0f / kPi);
            all += text;
        }
    }
    return all;
}

// The other way: where the miniature stands, as far as those say that are known in both. False: there are none.
// off: how far the worst of them is from where it should be then (meters). If one of at least three has been moved, it doesn't count
inline bool WhereItStands(const Markers& room, const Markers& around, XrVector3f& stands, float& turn, float* off = nullptr) {
    constexpr float kHalf = 0.05f; // (each of them stands for its four corners: so far it tells how it's turned, too)
    std::array<bool, kMarkers> counts;
    int count = 0;
    for (int i = 0; i < kMarkers; i++) {
        counts[i] = room[i].known && around[i].known;
        count += counts[i];
    }
    for (; count > 0; count--) {
        XrVector3f from = {}, to = {};
        for (int i = 0; i < kMarkers; i++) {
            if (counts[i]) {
                from = { from.x + around[i].at.x / count, from.y + around[i].at.y / count, from.z + around[i].at.z / count };
                to = { to.x + room[i].at.x / count, to.y + room[i].at.y / count, to.z + room[i].at.z / count };
            }
        }
        float along = 0.0f, across = 0.0f;
        for (int i = 0; i < kMarkers; i++) {
            if (!counts[i]) {
                continue;
            }
            const XrVector3f a = Minus(around[i].at, from), b = Minus(room[i].at, to);
            const float turned = room[i].turn - around[i].turn;
            along += b.x * a.x + b.z * a.z + 2.0f * kHalf * kHalf * cosf(turned);
            across += b.x * a.z - b.z * a.x + 2.0f * kHalf * kHalf * sinf(turned);
        }
        turn = atan2f(across, along);
        const XrVector3f middle = Rotate(Turned(turn), from);
        stands = Minus(to, middle);

        int worst = -1;
        float most = 0.0f;
        for (int i = 0; i < kMarkers; i++) {
            if (counts[i]) {
                const XrVector3f at = Rotate(Turned(turn), around[i].at);
                const XrVector3f d = Minus(room[i].at, { stands.x + at.x, stands.y + at.y, stands.z + at.z });
                const float away = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
                if ((worst < 0) || (away > most)) {
                    worst = i;
                    most = away;
                }
            }
        }
        if (off != nullptr) {
            *off = most;
        }
        if ((count < 3) || (most < 0.03f)) {
            return true;
        }
        counts[worst] = false;
    }
    return false;
}

// Whether they lie on the table as they did the last time, as far as they are known now. (At least two of them have to fit together, if there
// were so many: somebody may have put them down in another way since then.) stands, turn: where the miniature belongs then
inline bool LieAsBefore(const Markers& room, const Markers& before, XrVector3f& stands, float& turn) {
    int both = 0, were = 0;
    for (int i = 0; i < kMarkers; i++) {
        both += room[i].known && before[i].known;
        were += before[i].known;
    }
    float off = 0.0f;
    return (both >= (std::min)(were, 2)) && WhereItStands(room, before, stands, turn, &off) && (off < 0.04f);
}

} // namespace VR
