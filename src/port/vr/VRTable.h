#pragma once

// @table: One table, and several players around it: in a game together the miniature stands at the same place for everybody who has
// it in front of them (CoopNetTable.h). The headset finds the printed markers on the table with its own cameras (VREyes.h). Whoever
// puts the miniature down, here by letting go of it, tells the others how the markers lie around it. And if somebody else has done that,
// it goes to that place here. VRManager.cpp includes this.

#include "VREyes.h"
#include "VRMarkers.h"
#include "VROutside.h"
#include "VRRoom.h"

#include "port/net/CoopNet.h"
#include "port/net/CoopNetTable.h"

namespace VR {
namespace {

class CommonTable {
  public:
    // How often the headset's cameras should look for the markers. (Until they are known well, and now and then after that: somebody
    // may move one.) quiet: the player doesn't have to be asked for that now
    Eyes::Wish WantsEyes(const Eyes& eyes, bool inRoom, bool worn, bool focused, bool& quiet) {
        quiet = !Net::OthersSeeMiniature() && (newest.count == 0);
        return wish = Wants(eyes, inRoom, worn && focused);
    }
    // In each of the game's steps
    void Step(Room& room, const Eyes& eyes, const Outside& outside) {
        if (!CoopNet_IsOn()) {
            if (around || (newest.count > 0)) {
                if (ownSize) {
                    Room::Stand stand = room.Miniature();
                    stand.size = *ownSize;
                    room.PutMiniature(stand);
                    VR_LOG_INFO("Table: the game together is over, and the miniature has its own size again (%.2f)", stand.size);
                }
                *this = CommonTable();
            }
            return;
        }
        if (Net::TablePlace place; Net::CommonTable(place) && place.Newer(newest)) {
            newest = place;
            if (place.from != CoopNet_OwnPlayer()) {
                around.emplace();
                for (int i = 0; i < kMarkers; i++) {
                    const auto& m = place.markers[i];
                    (*around)[i] = { (place.known & (1 << i)) != 0, true, { m[0], m[1], m[2] }, m[3] };
                }
                size = place.size;
                mine = moved = false;
                ownSize = ownSize.value_or(room.Miniature().size);
                Remember(room);
                VR_LOG_INFO("Table: the miniature stands where copy %d has put it down", place.from);
            }
        }
        // The markers, in the space that the miniature stands in. (That one moves when the player recenters)
        Markers here = eyes.Known();
        bool good = false;
        for (Marker& one : here) {
            const XrPosef at = outside.InLocal({ Turned(one.turn), one.at });
            const XrVector3f right = Rotate(at.orientation, { 1.0f, 0.0f, 0.0f });
            one.at = at.position;
            one.turn = atan2f(-right.z, right.x);
            good |= one.known && one.good;
        }
        const auto now = std::chrono::steady_clock::now();
        const Room::Stand stand = room.Miniature();
        if (room.MiniatureHeld()) {
            held = true;
            return;
        }
        // (with a hand, or with the menu)
        moved |= std::exchange(held, false) || (put && Differ(stand, *put, 0.003f));
        if (!moved && !around && (newest.count == 0) && (Count(here) > 0)) {
            // It goes to where it stood on this table the last time, however the player sits now. (Unless they have moved it since then. If
            // only one marker is known so far, they have a moment to see another one: that tells whether all still lie as they did)
            goodSince = (!good || (goodSince == std::chrono::steady_clock::time_point{})) ? now : goodSince;
            const auto before = MovedSince(stand) ? std::nullopt : FromText(CVarGetString(kAround, ""));
            Room::Stand to;
            if (before && LieAsBefore(here, *before, to.at, to.turn)) {
                around = before;
                size = stand.size;
                mine = true;
                Net::TellTable(ToTell(), false);
                VR_LOG_INFO("Table: the miniature goes to where it stood the last time, by %d markers", Count(here));
            } else if (before && (Count(here) < 2) && (now - goodSince < std::chrono::seconds(4))) {
                return;
            }
        }
        if (good && (moved || (!around && (newest.count == 0)))) {
            // The markers lie on the table. If it's so close to that, it's meant to stand on it: no hand puts it down exactly
            // there, and when they recentered, they may have sat a little higher than now
            XrVector3f at = stand.at;
            const float table = TableOf(here);
            if (fabsf(at.y - table) < (moved ? 0.03f : 0.12f)) {
                at.y = table;
            }
            around = AroundIt(here, at, stand.turn);
            if (fabsf(stand.size - size) > 0.003f) {
                ownSize.reset(); // (this player has changed it, so it stays)
            }
            size = stand.size;
            mine = true;
            moved = false;
            Remember(room);
            Net::TellTable(ToTell(), false);
            VR_LOG_INFO("Table: the others know now where the miniature stands (%d markers)", Count(*around));
        }
        if (!around || moved) { // (moved before the markers are known well: it stays there until they are)
            return;
        }
        Stay(room, stand, here);
        if ((room.Showing() == Fast::VRShow::Miniature) && (now - toldAt > std::chrono::seconds(10))) {
            toldAt = now;
            const Room::Stand is = room.Miniature();
            VR_LOG_INFO("[table] %s", TellAround(AroundIt(here, is.at, is.turn), is.size).c_str());
        }
    }

    // For the menu
    std::string Text(const Eyes& eyes, bool inRoom) const {
        if (!CoopNet_IsOn() || !inRoom) {
            return "";
        }
        const Markers known = eyes.Known();
        const int count = Count(known);
        const std::string found = "One table: " + std::to_string(count) + ((count == 1) ? " marker found" : " markers found");
        return (eyes.Now() == Eyes::State::Denied) ? "One table: the game may not use the headset's cameras, so it can't see the markers"
               : (count == 0)                      ? "One table: look at the printed markers on it"
               : around                            ? found + ", the miniature is at the same place for everybody"
                                                   : found;
    }

  private:
    // How they lay around it the last time, and where it stood then as the settings have it: from where the player last recentered
    static constexpr const char* kAround = "gVR.ARAround";
    static constexpr const char* kStood = "gVR.ARStood";

    void Remember(const Room& room) {
        CVarSetString(kAround, ToText(*around).c_str());
        Note(room.Miniature());
        CVarSave();
    }
    void Note(const Room::Stand& stand) {
        stood = stand;
        char text[80];
        snprintf(text, sizeof(text), "%.3f %.3f %.3f %.3f", stand.at.x, stand.at.y, stand.at.z, stand.turn);
        CVarSetString(kStood, text);
    }
    // Whether the player has moved it with a hand since then, when they played alone
    static bool MovedSince(const Room::Stand& now) {
        Room::Stand then = now;
        const char* text = CVarGetString(kStood, "");
        return (sscanf(text, "%f %f %f %f", &then.at.x, &then.at.y, &then.at.z, &then.turn) == 4) && Differ(now, then, 0.05f);
    }

    Eyes::Wish Wants(const Eyes& eyes, bool inRoom, bool active) {
        const auto now = std::chrono::steady_clock::now();
        if (!CoopNet_IsOn() || !inRoom) {
            useful = now;
            return Eyes::Wish::Nothing;
        }
        if (!active) { // (they may just be asked whether they allow it: that's only done once)
            return (wish == Eyes::Wish::Nothing) ? wish : Eyes::Wish::Permission;
        }
        if (eyes.News() != news) {
            news = eyes.News();
            newsAt = now;
        }
        const Markers known = eyes.Known();
        const bool all = std::all_of(known.begin(), known.end(), [](const Marker& one) { return !one.known || one.good; });
        const bool some = std::any_of(known.begin(), known.end(), [](const Marker& one) { return one.known; });
        // No markers, and nobody else has the miniature on the table: they are friends somewhere else, so the cameras can go off
        if (some || Net::OthersSeeMiniature()) {
            useful = now;
        } else if (now - useful > std::chrono::seconds(40)) {
            return Eyes::Wish::Permission;
        }
        // (one that's far away may never be known well)
        const bool busy = !some || (now - newsAt < std::chrono::seconds(all ? 5 : 30));
        return busy ? Eyes::Wish::Often : Eyes::Wish::Seldom;
    }

    static bool Differ(const Room::Stand& a, const Room::Stand& b, float by) {
        const XrVector3f d = Minus(a.at, b.at);
        return (sqrtf(Dot(d, d)) > by) || (fabsf(remainderf(a.turn - b.turn, 2.0f * kPi)) > 2.0f * by) || (fabsf(a.size - b.size) > by);
    }
    static int Count(const Markers& markers) {
        return (int)std::count_if(markers.begin(), markers.end(), [](const Marker& one) { return one.known; });
    }
    Net::TablePlace ToTell() const {
        Net::TablePlace place;
        place.size = size;
        for (int i = 0; i < kMarkers; i++) {
            const Marker& one = (*around)[i];
            if (one.known) {
                place.known |= 1 << i;
                place.markers[i] = { one.at.x, one.at.y, one.at.z, one.turn };
            }
        }
        return place;
    }

    // It stands there, by the markers: gently, when they are found more exactly or somebody has moved them
    void Stay(Room& room, const Room::Stand& stand, const Markers& here) {
        Room::Stand to = { {}, 0.0f, size };
        if (!WhereItStands(here, *around, to.at, to.turn)) {
            return;
        }
        if (Differ(to, stand, 0.001f)) {
            // (from far away at once: nobody wants to see it fly through the room)
            const XrVector3f d = Minus(to.at, stand.at);
            const float part = (sqrtf(Dot(d, d)) > 0.5f) ? 1.0f : 0.15f;
            room.PutMiniature({ { stand.at.x + d.x * part, stand.at.y + d.y * part, stand.at.z + d.z * part },
                                stand.turn + remainderf(to.turn - stand.turn, 2.0f * kPi) * part,
                                stand.size + (to.size - stand.size) * part });
        }
        put = room.Miniature();
        if (!stood || Differ(*put, *stood, 0.02f)) {
            Note(*put);
        }
        // Markers that have been found since then, and those that somebody has moved, count from where they are now
        const Markers now = AroundIt(here, to.at, to.turn);
        bool more = false;
        for (int i = 0; i < kMarkers; i++) {
            const XrVector3f off = Minus(now[i].at, (*around)[i].at);
            const bool aside = now[i].known && now[i].good && (!(*around)[i].known || (sqrtf(Dot(off, off)) > 0.03f));
            asides[i] = aside ? asides[i] + 1 : 0;
            if (asides[i] > 60) { // (two seconds)
                (*around)[i] = now[i];
                more = true;
            }
        }
        if (more) {
            Remember(room);
        }
        if (more && mine) {
            Net::TellTable(ToTell(), true);
        }
    }

    std::optional<Markers> around;  // how they lie around it
    std::optional<Room::Stand> put; // where this has put it last
    std::optional<Room::Stand> stood; // and what's noted of that
    float size = 1.0f;
    std::optional<float> ownSize; // this player's own, if they've got somebody else's for this game together
    bool mine = false; // this player has put it down
    bool held = false, moved = false;
    Net::TablePlace newest;
    std::array<int, kMarkers> asides = {}; // for so many steps each of them has been somewhere else than it should be
    Eyes::Wish wish = Eyes::Wish::Nothing;
    int news = 0;
    std::chrono::steady_clock::time_point newsAt = {}, toldAt = {};
    std::chrono::steady_clock::time_point useful = {}; // looking for the markers was good for something then
    std::chrono::steady_clock::time_point goodSince = {}; // the first of them is known well
};

CommonTable sTable;

} // namespace
} // namespace VR
