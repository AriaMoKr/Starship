// @table: In a game together several players can have the game in front of them as a miniature (AR): with a headset, or in the camera's
// picture of a phone or tablet. If they sit at the same table, and printed markers lie on it, then the miniature stands at the same
// place for all of them. Whoever has put it down last tells the others how the markers lie around it, and each device sees by itself
// where they are.
// This has nothing to do with the game that all copies work out: each of them only draws it in its own way.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace Net {

struct TablePlace {
    static constexpr int kMarkers = 4;

    uint32_t count = 0; // the higher one is newer. 0: nobody has put it down yet
    uint8_t from = 0;   // which copy has told it
    float size = 1.0f;  // the miniature's (1: it's 1 m wide and 2 m long)
    uint8_t known = 0;  // a bit for each marker that is known
    std::array<std::array<float, 4>, kMarkers> markers = {}; // as seen from the miniature: x, y, z (meters), and how far it's turned (radians)

    // Does it say more than the other one? (Two who put it down at the same moment: one of them counts for everybody)
    bool Newer(const TablePlace& than) const {
        if (count != than.count) {
            return count > than.count;
        }
        return (count > 0) && ((from < than.from) || ((from == than.from) && (known != than.known) && ((known & than.known) == than.known)));
    }

    // (with the Writer and the Reader of Lockstep.h)
    template <class Writer> void Write(Writer& out) const {
        const auto number = [&](float value) {
            // (tenths of a millimeter, or ten-thousandths of a radian: more isn't known)
            out.N32(static_cast<uint32_t>(static_cast<int32_t>(std::lround(value * 10000.0f))));
        };
        out.N32(count);
        out.N8(from);
        number(size);
        out.N8(known);
        for (const auto& marker : markers) {
            for (const float value : marker) {
                number(value);
            }
        }
    }

    // False: it makes no sense
    template <class Reader> bool Read(Reader& in) {
        bool sound = true;
        const auto number = [&](float most) {
            const float value = static_cast<float>(static_cast<int32_t>(in.N32())) / 10000.0f;
            sound &= std::fabs(value) <= most;
            return value;
        };
        count = in.N32();
        from = static_cast<uint8_t>(in.N8());
        size = number(10.0f);
        known = static_cast<uint8_t>(in.N8());
        for (auto& marker : markers) {
            for (float& value : marker) {
                value = number(20.0f);
            }
        }
        return in.Good() && sound && (from < 4) && (size >= 0.1f) && (known < (1 << kMarkers));
    }
};

// This copy's player has put the miniature down, or moved it. more: it's still there, but another marker is known by now
void TellTable(const TablePlace& place, bool more);
// Where it stands for all of them. False: nobody has told it, or there's no game together
bool CommonTable(TablePlace& place);
// Whether another copy's player has the miniature in front of them, too
bool OthersSeeMiniature();

} // namespace Net
