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

// The memory carried between calls: controller number -> player, and the player count it was made for
struct CoopPadMemory {
    std::map<int, int> numberToPlayer;
    int players = -1;
};

// Returns (pad id, player 0-3) for every pad, sorted by pad id.
//  - Co-op off: every pad drives Player 1.
//  - The controller with the lowest number is Player 1, the next Player 2, and so on (numbers are trusted once at least
//    two pads report one; otherwise the pads are split by connection order).
//  - sticky (during a co-op level): players keep their controllers. An unplugged controller's player stays free for
//    it, so nobody shifts up, and a controller that comes back with the same number gets its old player back.
//  - More controllers than players: the extras drive Player 1.
inline std::vector<std::pair<int32_t, int>> CoopPlanGamepads(std::vector<CoopPad> pads, bool coop, int players,
                                                            bool sticky, CoopPadMemory& memory) {
    std::vector<int> numbers; // distinct controller numbers, lowest first
    for (auto& pad : pads) {
        if ((pad.playerIndex >= 0) && (std::find(numbers.begin(), numbers.end(), pad.playerIndex) == numbers.end())) {
            numbers.push_back(pad.playerIndex);
        }
    }
    std::sort(numbers.begin(), numbers.end());
    std::sort(pads.begin(), pads.end(), [](const CoopPad& a, const CoopPad& b) { return a.id < b.id; });

    if (!coop || !sticky || (players != memory.players)) {
        memory.numberToPlayer.clear();
        memory.players = players;
    }
    bool useNumbers = (numbers.size() >= 2) || (sticky && !memory.numberToPlayer.empty() && !numbers.empty());

    if (coop && useNumbers) {
        for (int number : numbers) {
            if (memory.numberToPlayer.count(number) != 0) {
                continue;
            }
            // The lowest player nobody has; failing that, one whose controller is gone
            int slot = -1;
            for (int p = 0; (p < players) && (slot < 0); p++) {
                bool taken = false;
                for (auto& [n, q] : memory.numberToPlayer) {
                    taken = taken || (q == p);
                }
                if (!taken) {
                    slot = p;
                }
            }
            for (auto it = memory.numberToPlayer.begin(); (slot < 0) && (it != memory.numberToPlayer.end()); ++it) {
                if ((it->second >= 0) && (std::find(numbers.begin(), numbers.end(), it->first) == numbers.end())) {
                    slot = it->second;
                    memory.numberToPlayer.erase(it);
                    break;
                }
            }
            memory.numberToPlayer[number] = slot; // -1: more controllers than players
        }
    }

    std::vector<std::pair<int32_t, int>> owner;
    for (size_t k = 0; k < pads.size(); k++) {
        int player = 0;
        if (coop) {
            if (useNumbers) {
                // A pad without a number goes to Player 1
                player = (pads[k].playerIndex >= 0) ? memory.numberToPlayer[pads[k].playerIndex] : 0;
            } else {
                // No usable controller numbers: split the pads by connection order
                player = (int) k;
            }
            if ((player < 0) || (player >= players)) {
                player = 0; // more controllers than players: the extras drive Player 1
            }
        }
        owner.push_back({ pads[k].id, player });
    }
    return owner;
}
