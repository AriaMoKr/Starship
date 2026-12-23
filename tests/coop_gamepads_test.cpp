// Unit tests for the co-op gamepad assignment (src/port/CoopGamepads.h). Standalone: no SDL, no game.
// Build and run (Visual Studio developer prompt):  cl /std:c++20 /EHsc /nologo tests\coop_gamepads_test.cpp && coop_gamepads_test
// With GCC or Clang:  g++ -std=c++20 -o coop_gamepads_test tests/coop_gamepads_test.cpp && ./coop_gamepads_test
#include "../src/port/CoopGamepads.h"
#include <cstdio>
#include <string>

static int sFailures = 0;
static int sChecks = 0;

static int PlayerOf(const std::vector<std::pair<int32_t, int>>& owner, int32_t id) {
    for (auto& [i, p] : owner) {
        if (i == id) {
            return p;
        }
    }
    return -99;
}

static void Expect(const char* test, const std::vector<std::pair<int32_t, int>>& owner,
                   std::vector<std::pair<int32_t, int>> want) {
    for (auto& [id, player] : want) {
        sChecks++;
        int got = PlayerOf(owner, id);
        if (got != player) {
            sFailures++;
            std::printf("FAIL %s: pad %d -> P%d, expected P%d\n", test, id, got + 1, player + 1);
        }
    }
}

int main() {
    // 1. Co-op off: everything drives Player 1
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 2 } }, false, 1, false, m);
        Expect("co-op off", o, { { 10, 0 }, { 11, 0 }, { 12, 0 } });
    }
    // 2. Numbered pads: number order decides, not connection order
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 2 }, { 11, 0 }, { 12, 3 }, { 13, 1 } }, true, 4, false, m);
        Expect("4 numbered pads", o, { { 11, 0 }, { 13, 1 }, { 10, 2 }, { 12, 3 } });
    }
    // 3. Numbers with gaps (Steam Input can skip numbers): ranked
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 1 }, { 11, 5 }, { 12, 3 } }, true, 3, false, m);
        Expect("numbers with gaps", o, { { 10, 0 }, { 12, 1 }, { 11, 2 } });
    }
    // 4. No numbers: connection order (instance id)
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 21, -1 }, { 20, -1 }, { 22, -1 } }, true, 3, false, m);
        Expect("no numbers", o, { { 20, 0 }, { 21, 1 }, { 22, 2 } });
    }
    // 5. More pads than players: extras drive Player 1
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 2 } }, true, 2, false, m);
        Expect("extra numbered pad", o, { { 10, 0 }, { 11, 1 }, { 12, 0 } });
        CoopPadMemory m2;
        auto o2 = CoopPlanGamepads({ { 10, -1 }, { 11, -1 }, { 12, -1 } }, true, 2, false, m2);
        Expect("extra unnumbered pad", o2, { { 10, 0 }, { 11, 1 }, { 12, 0 } });
    }
    // 6. Mixed: two numbered pads and one without a number -> the unnumbered one drives Player 1
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 0 }, { 11, -1 }, { 12, 1 } }, true, 3, false, m);
        Expect("mixed numbered/unnumbered", o, { { 10, 0 }, { 12, 1 }, { 11, 0 } });
    }
    // 7. Only one pad reports a number: not trusted, connection order
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, -1 }, { 11, 1 } }, true, 2, false, m);
        Expect("one number only", o, { { 10, 0 }, { 11, 1 } });
    }
    // 8. Mid-level disconnect of controller 1: nobody shifts up; it gets Player 1 back when it returns
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 2 } }, true, 3, true, m);
        Expect("level start", o, { { 10, 0 }, { 11, 1 }, { 12, 2 } });
        o = CoopPlanGamepads({ { 11, 1 }, { 12, 2 } }, true, 3, true, m);
        Expect("P1 unplugged", o, { { 11, 1 }, { 12, 2 } });
        o = CoopPlanGamepads({ { 11, 1 }, { 12, 2 }, { 15, 0 } }, true, 3, true, m); // new instance id, same number
        Expect("P1 back", o, { { 15, 0 }, { 11, 1 }, { 12, 2 } });
    }
    // 9. Mid-level: 2 of 3 unplugged leaves one numbered pad; it keeps its player
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 2 } }, true, 3, true, m);
        auto o = CoopPlanGamepads({ { 12, 2 } }, true, 3, true, m);
        Expect("only P3 left", o, { { 12, 2 } });
    }
    // 10. Mid-level: a controller comes back with a different number -> takes the free player
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 10, 0 }, { 11, 1 } }, true, 2, true, m);
        CoopPlanGamepads({ { 10, 0 } }, true, 2, true, m);
        auto o = CoopPlanGamepads({ { 10, 0 }, { 16, 3 } }, true, 2, true, m);
        Expect("P2 back with a new number", o, { { 10, 0 }, { 16, 1 } });
    }
    // 11. Back in the menus: assignment starts afresh by number (P2's pad connected first)
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 11, 1 } }, true, 2, false, m);
        auto o = CoopPlanGamepads({ { 11, 1 }, { 10, 0 } }, true, 2, false, m);
        Expect("menu: late P1 pad", o, { { 10, 0 }, { 11, 1 } });
    }
    // 12. Player count changes: assignment starts afresh
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 2 }, { 13, 3 } }, true, 4, true, m);
        auto o = CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 2 }, { 13, 3 } }, true, 2, true, m);
        Expect("4 -> 2 players", o, { { 10, 0 }, { 11, 1 }, { 12, 0 }, { 13, 0 } });
    }
    // 13. Duplicate number (two pads report the same slot): both drive the same player, no crash
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 1 } }, true, 2, false, m);
        Expect("duplicate number", o, { { 10, 0 }, { 11, 1 }, { 12, 1 } });
    }
    // 14. Nothing connected
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({}, true, 4, true, m);
        sChecks++;
        if (!o.empty()) {
            sFailures++;
            std::printf("FAIL no pads\n");
        }
    }
    // 15. Every result is a valid player for every player count
    for (int players = 2; players <= 4; players++) {
        for (int n = 0; n <= 6; n++) {
            std::vector<CoopPad> pads;
            for (int k = 0; k < n; k++) {
                pads.push_back({ 100 + k, (k % 3 == 2) ? -1 : (k * 7) % 5 });
            }
            CoopPadMemory m;
            auto o = CoopPlanGamepads(pads, true, players, false, m);
            for (auto& [id, p] : o) {
                sChecks++;
                if ((p < 0) || (p >= players)) {
                    sFailures++;
                    std::printf("FAIL range: %d players, pad %d -> %d\n", players, id, p);
                }
            }
        }
    }

    // 16. A level started with one pad (number 1): a second pad with a lower number joins as Player 2
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 1 } }, true, 2, true, m);
        Expect("alone", o, { { 10, 0 } });
        o = CoopPlanGamepads({ { 10, 1 }, { 11, 0 } }, true, 2, true, m);
        Expect("lower number joins mid-level", o, { { 10, 0 }, { 11, 1 } });
        o = CoopPlanGamepads({ { 11, 0 } }, true, 2, true, m);
        Expect("P1's pad gone", o, { { 11, 1 } });
        o = CoopPlanGamepads({ { 11, 0 }, { 12, 1 } }, true, 2, true, m);
        Expect("P1's pad back", o, { { 12, 0 }, { 11, 1 } });
    }
    // 17. Mixed brands: an Xbox pad takes number 0 mid-level and pushes a PlayStation pad to number 1
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 20, 0 } }, true, 3, true, m);
        auto o = CoopPlanGamepads({ { 20, 1 }, { 21, 0 } }, true, 3, true, m);
        Expect("number taken over", o, { { 20, 0 }, { 21, 1 } });
        o = CoopPlanGamepads({ { 20, 1 }, { 21, 0 }, { 22, 2 } }, true, 3, true, m);
        Expect("third joins", o, { { 20, 0 }, { 21, 1 }, { 22, 2 } });
    }
    // 18. Two pads drop out together and come back in the other order: each gets its own player back
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 2 }, { 13, 3 } }, true, 4, true, m);
        CoopPlanGamepads({ { 10, 0 }, { 12, 2 } }, true, 4, true, m);
        CoopPlanGamepads({ { 10, 0 }, { 12, 2 }, { 14, 3 } }, true, 4, true, m);
        auto o = CoopPlanGamepads({ { 10, 0 }, { 12, 2 }, { 14, 3 }, { 15, 1 } }, true, 4, true, m);
        Expect("two back", o, { { 10, 0 }, { 15, 1 }, { 12, 2 }, { 14, 3 } });
    }
    // 19. Every pad off and on again mid-level
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 10, 1 }, { 11, 0 } }, true, 2, true, m);
        CoopPlanGamepads({}, true, 2, true, m);
        auto o = CoopPlanGamepads({ { 12, 0 }, { 13, 1 } }, true, 2, true, m);
        Expect("all back", o, { { 12, 0 }, { 13, 1 } });
    }
    // 20. A controller listed twice (same number) joins mid-level: both copies drive the same player
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 10, 0 } }, true, 2, true, m);
        auto o = CoopPlanGamepads({ { 10, 0 }, { 11, 1 }, { 12, 1 } }, true, 2, true, m);
        Expect("listed twice, mid-level", o, { { 10, 0 }, { 11, 1 }, { 12, 1 } });
    }
    // 21. VR, Player 1 on the motion controllers: a single gamepad is Player 2's, in the menus and in a level, whether
    // it was there from the start or joins later, and also when it is listed twice
    {
        CoopPadMemory m;
        Expect("VR menu: one pad", CoopPlanGamepads({ { 10, 0 } }, true, 2, false, m, true), { { 10, 1 } });
        Expect("VR menu: one pad, listed twice", CoopPlanGamepads({ { 10, 0 }, { 11, -1 } }, true, 2, false, m, true),
               { { 10, 1 }, { 11, 1 } });
        CoopPlanGamepads({}, true, 2, true, m, true);
        auto o = CoopPlanGamepads({ { 12, -1 } }, true, 2, true, m, true);
        Expect("VR level: joins later", o, { { 12, 1 } });
        CoopPlanGamepads({}, true, 2, true, m, true);
        o = CoopPlanGamepads({ { 13, -1 } }, true, 2, true, m, true);
        Expect("VR level: off and on again, no number", o, { { 13, 1 } });
        o = CoopPlanGamepads({ { 13, -1 }, { 14, -1 } }, true, 2, true, m, true);
        Expect("VR level: a second one", o, { { 13, 1 }, { 14, 0 } });
    }
    // 22. VR with two gamepads: Player 1 has the first, as on the monitor
    {
        CoopPadMemory m;
        auto o = CoopPlanGamepads({ { 10, 0 }, { 11, 1 } }, true, 2, true, m, true);
        Expect("VR: two pads", o, { { 10, 0 }, { 11, 1 } });
    }
    // 23. Motion controllers switched off during a level: a single gamepad goes to Player 1, as on the monitor
    {
        CoopPadMemory m;
        CoopPlanGamepads({ { 10, 0 } }, true, 2, true, m, true);
        auto o = CoopPlanGamepads({ { 10, 0 } }, true, 2, true, m, false);
        Expect("motion controllers off", o, { { 10, 0 } });
    }

    std::printf("%d checks, %d failures\n", sChecks, sFailures);
    return (sFailures == 0) ? 0 : 1;
}
