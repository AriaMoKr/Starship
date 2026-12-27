#pragma once

// @ar: How much data the live view's video may be (VRLive.h). A Wi-Fi's speed changes from one second to the next, above all
// in the 2.4 GHz band, which it shares with many other things. If the video took no notice of that, its pictures would
// come later and later. So the way of each picture is timed (LiveLink::HowFar): when they are late, the next ones are left
// out until the network has caught up, and the video makes do with less data. When all is well it gets more again.

#include "LiveLink.h"

#include <algorithm>

namespace VR {

class LivePace {
  public:
    // Bits a second. At the first one it begins: what a crowded Wi-Fi takes most of the time
    static constexpr int kMost = 14000000, kFirst = 8000000, kLeast = 2500000;

    // Before each picture: whether the network takes another one. now: seconds
    bool May(double now, const LiveLink::Flow& flow) {
        if (now < since) { // (another clock, only in tests)
            *this = LivePace{};
        }
        // How long a picture takes when there's no trouble: the quickest one of the last 10 to 20 seconds
        if (now - since > 10.0) {
            since = now;
            before = lately;
            lately = kNever;
        }
        if (flow.arrived > 0) {
            lately = (std::min)(lately, flow.quickest);
        }
        const float usual = (std::min)((std::min)(before, lately), kSlowest);
        if (flow.whole) {
            // One that's complete in itself is several times as large as the others. Nothing else goes out until it's there
            if (flow.oldest > 600.0f) {
                Less(now, 0.7f);
            }
            return false;
        }
        const float waiting = flow.oldest - usual;
        const bool tooLate = (flow.under > 0) && (waiting > kTooLate);
        if (tooLate || ((flow.arrived > 0) && (flow.longest - usual > kLate))) {
            Less(now, (waiting > 200.0f) ? 0.5f : 0.75f);
        } else if ((now - trouble > 2.0) && (now - more > 0.5)) {
            more = now;
            bits = (std::min)((int)(bits * 1.08f), (now < limitUntil) ? limit : kMost);
        }
        return !tooLate;
    }

    int Bits() const {
        return bits;
    }

  private:
    // Milliseconds. (The slowest that still counts as usual: a network may be slow to answer and take a lot all the same)
    static constexpr float kLate = 60.0f, kTooLate = 85.0f, kSlowest = 150.0f, kNever = 1e6f;

    void Less(double now, float share) {
        trouble = now;
        if (now - less < 0.4) { // (what's under way now was made before the last time)
            return;
        }
        less = now;
        // (it stays a bit below what was too much, for a while)
        limit = (std::max)((int)(bits * 0.9f), kLeast);
        limitUntil = now + 6.0;
        bits = (std::max)((int)(bits * share), kLeast);
    }

    int bits = kFirst, limit = kMost;
    double since = 0.0, trouble = -100.0, less = -100.0, more = -100.0, limitUntil = -100.0;
    float lately = kNever, before = kNever;
};

} // namespace VR
