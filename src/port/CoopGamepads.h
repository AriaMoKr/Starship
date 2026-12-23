#pragma once

// @coop: which player each connected gamepad drives. Kept free of SDL and the engine so it can be unit tested
// (tests/coop_gamepads_test.cpp).

#include <algorithm>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

struct CoopPad {
    int32_t id;      // SDL instance id
    int playerIndex; // the controller's number (XInput slot / Steam Input pad), -1 if it has none
};

// The memory carried between calls during a co-op level: pad and controller number -> player (-1: an extra pad), and
// the player count it was made for
struct CoopPadMemory {
    std::map<int32_t, int> idToPlayer;
    std::map<int, int> numberToPlayer;
    int players = -1;
    bool p1Covered = false;
};

// Returns (pad id, player 0-3) for every pad, sorted by pad id.
//  - Co-op off: every pad drives Player 1.
//  - The controller with the lowest number is Player 1, the next Player 2, and so on (numbers are trusted once at least
//    two pads report one; otherwise the pads are split by connection order).
//  - sticky (during a co-op level): players keep their controllers, even if a new controller has a lower number or
//    takes over theirs. An unplugged controller's player stays free for it, so nobody shifts up, and a controller that
//    comes back with the same number gets its old player back. A new controller gets the first player who has none.
//  - A controller listed twice (the same number, see Coop_AssignGamepads) drives one player with both.
//  - More controllers than players: the extras drive Player 1.
//  - p1Covered (@vrcoop: Player 1 flies on the VR motion controllers and needs no gamepad): a single controller is
//    Player 2's, and one that joins during a level drives Player 1 only when nobody else needs it.
inline std::vector<std::pair<int32_t, int>> CoopPlanGamepads(std::vector<CoopPad> pads, bool coop, int players,
                                                            bool sticky, CoopPadMemory& memory,
                                                            bool p1Covered = false) {
    std::sort(pads.begin(), pads.end(), [](const CoopPad& a, const CoopPad& b) { return a.id < b.id; });

    if (!coop || !sticky || (players != memory.players) || (p1Covered != memory.p1Covered)) {
        memory.idToPlayer.clear();
        memory.numberToPlayer.clear();
        memory.players = players;
        memory.p1Covered = p1Covered;
    }

    std::map<int32_t, int> plan; // pad id -> player, -1 for an extra pad
    if (!coop) {
        for (auto& pad : pads) {
            plan[pad.id] = 0;
        }
    } else if (sticky && !memory.idToPlayer.empty()) {
        // Later in a co-op level: whoever has a controller keeps it
        auto connected = [&plan](int player) {
            return std::any_of(plan.begin(), plan.end(), [player](auto& p) { return p.second == player; });
        };
        auto remembered = [&memory](int player) {
            return std::any_of(memory.idToPlayer.begin(), memory.idToPlayer.end(),
                               [player](auto& p) { return p.second == player; });
        };
        for (auto& pad : pads) {
            if (auto it = memory.idToPlayer.find(pad.id); it != memory.idToPlayer.end()) {
                plan[pad.id] = it->second;
            }
        }
        // Then the controllers that came back
        for (auto& pad : pads) {
            auto it = memory.numberToPlayer.find(pad.playerIndex);
            if ((plan.count(pad.id) == 0) && (pad.playerIndex >= 0) && (it != memory.numberToPlayer.end()) &&
                (it->second >= 0) && !connected(it->second)) {
                plan[pad.id] = it->second;
            }
        }
        // Then the new ones: the first player who never had a controller; failing that, one whose controller is gone
        for (auto& pad : pads) {
            if (plan.count(pad.id) != 0) {
                continue;
            }
            // (the other copy of a controller that's listed twice has its player already)
            auto copy = std::find_if(pads.begin(), pads.end(), [&](const CoopPad& other) {
                return (pad.playerIndex >= 0) && (other.playerIndex == pad.playerIndex) && (plan.count(other.id) != 0);
            });
            if (copy != pads.end()) {
                plan[pad.id] = plan[copy->id];
                continue;
            }
            const int first = p1Covered ? 1 : 0;
            int slot = -1;
            for (int p = first; (p < players) && (slot < 0); p++) {
                slot = (!connected(p) && !remembered(p)) ? p : -1;
            }
            for (int p = first; (p < players) && (slot < 0); p++) {
                slot = !connected(p) ? p : -1;
            }
            plan[pad.id] = slot;
        }
    } else {
        // In the menus, and at the start of a level
        std::vector<int> numbers; // distinct controller numbers, lowest first
        for (auto& pad : pads) {
            if ((pad.playerIndex >= 0) &&
                (std::find(numbers.begin(), numbers.end(), pad.playerIndex) == numbers.end())) {
                numbers.push_back(pad.playerIndex);
            }
        }
        std::sort(numbers.begin(), numbers.end());
        const bool single = (numbers.size() == 1) || (pads.size() == 1); // one controller, maybe listed twice

        for (size_t k = 0; k < pads.size(); k++) {
            int player = (int) k; // no usable controller numbers: split the pads by connection order
            if (p1Covered && single) {
                player = 1;
            } else if (numbers.size() >= 2) {
                // A pad without a number goes to Player 1
                player = (pads[k].playerIndex >= 0) ? (int) (std::find(numbers.begin(), numbers.end(), pads[k].playerIndex) -
                                                             numbers.begin())
                                                    : 0;
            }
            plan[pads[k].id] = (player < players) ? player : -1;
        }
    }

    std::vector<std::pair<int32_t, int>> owner;
    for (auto& pad : pads) {
        int player = plan[pad.id];
        if (coop && sticky) {
            memory.idToPlayer[pad.id] = player;
            if (pad.playerIndex >= 0) {
                memory.numberToPlayer[pad.playerIndex] = player;
            }
        }
        owner.push_back({ pad.id, (player < 0) ? 0 : player }); // more controllers than players: the extras drive Player 1
    }
    return owner;
}
