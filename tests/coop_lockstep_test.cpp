// Tries the part that keeps several copies of the game in step (src/port/net/Lockstep.h), without the game and without a
// network: copies with clocks of their own, and a connection that is slow, irregular, loses messages, doubles them and
// mixes them up. It needs nothing but a compiler:
//
//   g++ -std=c++20 -O2 -o coop_lockstep_test tests/coop_lockstep_test.cpp && ./coop_lockstep_test
#include "../src/port/net/Lockstep.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace Net;

namespace {

constexpr double kStepTime = 1000.0 / 30.0;

struct Line {
    double delay = 1.0, jitter = 0.0; // milliseconds one way, and up to so many more
    double lost = 0.0, twice = 0.0;   // shares of the messages
    double stopsFrom = -1.0, stopsTo = -1.0;
};

struct Case {
    std::string name;
    int copies = 2;
    std::array<int8_t, kPlayers> owner = { 0, 1, -1, -1 };
    Line line;
    double drift = 0.0;   // so much faster the first copy's clock runs
    double hiccup = 0.0;  // every so many seconds one copy takes 120 ms longer for a step
    double seconds = 120.0;
    int mostAhead = 0;    // what the test expects at the end
    double mostWaiting = 1.0; // percent of the time
    int partsAt = -1;
    int slow = -1; // this copy's device is too slow: it needs so long for every step (milliseconds)
    double slowStep = 0.0;
    int ahead = -1; // so many steps earlier the buttons go out at first, instead of as many as the line needs
};

struct Game {
    Lockstep steps;
    double due = 0.0, wanted = -1.0, waited = 0.0, lastSent = 0.0, nextLook = 0.0;
    std::vector<Pads> taken;
    std::mt19937 dice;
    std::vector<int> pressed; // how often each button was pressed (that has to arrive)
};

int sWrong = 0;

void Expect(bool ok, const std::string& what) {
    if (!ok) {
        sWrong++;
        printf("  WRONG: %s\n", what.c_str());
    }
}

void Run(const Case& test) {
    struct Message {
        int from, to;
        std::vector<uint8_t> data;
    };
    std::multimap<double, Message> onTheWay;
    std::mt19937 dice(7);
    std::uniform_real_distribution<double> share(0.0, 1.0);
    std::vector<Game> games(test.copies);
    size_t messages = 0, bytes = 0, largest = 0;

    auto send = [&](int from, int to, double now) {
        uint8_t data[Lockstep::kMostBytes];
        const size_t size = games[from].steps.Write(to, data, sizeof(data));
        Expect(size > 0, "a message didn't fit");
        messages++;
        bytes += size;
        largest = std::max(largest, size);
        const bool stopped = (now >= test.line.stopsFrom * 1000.0) && (now < test.line.stopsTo * 1000.0);
        const int count = (stopped || (share(dice) < test.line.lost)) ? 0 : (share(dice) < test.line.twice) ? 2 : 1;
        for (int i = 0; i < count; i++) {
            onTheWay.insert({ now + test.line.delay + share(dice) * test.line.jitter,
                              { from, to, std::vector<uint8_t>(data, data + size) } });
        }
    };
    auto sendAll = [&](int from, double now) {
        for (int to = 0; to < test.copies; to++) {
            if ((to != from) && ((from == 0) || (to == 0))) {
                send(from, to, now);
            }
        }
        games[from].lastSent = now;
    };

    for (int i = 0; i < test.copies; i++) {
        // (the game has seen in its lobby how long a message takes)
        const double takes = (test.line.delay + test.line.jitter) * ((test.copies > 2) ? 2.0 : 1.0);
        games[i].steps.Start(i, test.copies, test.owner,
                             (test.ahead >= 0) ? test.ahead : static_cast<uint32_t>((takes + 5.0) / kStepTime));
        games[i].due = 5.0 + i * 170.0; // (they never begin at the same time)
        games[i].dice.seed(100 + i);
        games[i].pressed.assign(16, 0);
    }
    const double end = test.seconds * 1000.0;
    for (double now = 0.0; now < end; now += 0.25) {
        while (!onTheWay.empty() && (onTheWay.begin()->first <= now)) {
            const Message message = onTheWay.begin()->second;
            onTheWay.erase(onTheWay.begin());
            Expect(games[message.to].steps.Read(message.from, message.data.data(), message.data.size(), now),
                   "a good message was refused");
        }
        if (games[0].steps.HasNews()) { // (the host passes it on at once)
            for (int to = 1; (to < test.copies) && (test.copies > 2); to++) {
                if (games[0].steps.Owes(to)) {
                    send(0, to, now);
                }
            }
        }
        for (int i = 0; i < test.copies; i++) {
            Game& game = games[i];
            if (now >= game.nextLook) { // the network's thread
                game.nextLook = now + 5.0;
                bool owes = false;
                for (int to = 0; to < test.copies; to++) {
                    owes |= (to != i) && ((i == 0) || (to == 0)) && game.steps.Owes(to);
                }
                if (now - game.lastSent >= (owes ? 10.0 : 100.0)) {
                    sendAll(i, now);
                }
            }
            if (now < game.due) {
                continue;
            }
            if (game.wanted < 0.0) {
                game.wanted = now;
            }
            if (game.steps.WaitingFor() >= 0) {
                game.waited += 0.25;
                continue;
            }
            const uint32_t step = game.steps.Step();
            game.taken.push_back(game.steps.Take(game.wanted));
            Pads pads;
            for (int player = 0; player < kPlayers; player++) {
                // Every button is pressed for a single step now and then
                pads[player].buttons = static_cast<uint16_t>(1u << (game.dice() % 16));
                pads[player].x = static_cast<int8_t>(game.dice() % 161 - 80);
                pads[player].y = static_cast<int8_t>(game.dice() % 161 - 80);
                pads[player].sees = static_cast<uint8_t>(game.dice() % 2);
            }
            game.steps.Give(pads);
            // The "game": all the buttons so far, as one number
            uint32_t state = 2166136261u;
            for (size_t s = (step > 200) ? (step - 200) : 0; s <= step; s++) {
                for (const Pad& pad : game.taken[s]) {
                    state = (state ^ (pad.buttons + 65536u * static_cast<uint8_t>(pad.x) + 16777216u * pad.sees)) * 16777619u;
                }
            }
            if ((step % 30 == 0) && (step > 0)) {
                game.steps.Check(step, ((test.partsAt >= 0) && (i == 1) && (static_cast<int>(step) >= test.partsAt)) ? 1 : state);
            }
            sendAll(i, now);
            game.steps.Adapt(kStepTime);
            const double clock = (i == test.slow) ? test.slowStep : (kStepTime * ((i == 0) ? (1.0 - test.drift) : 1.0));
            const bool hiccup = (test.hiccup > 0.0) && (i == 1) && (step % static_cast<uint32_t>(test.hiccup * 30.0) == 29);
            // (after waiting for the others the game goes on at its pace from there, it doesn't make up for the time)
            game.due = ((now > game.wanted) ? now : std::max(game.due, now - 20.0)) + clock + game.steps.SlowDown(kStepTime) +
                       (hiccup ? 120.0 : 0.0);
            game.wanted = -1.0;
        }
    }

    size_t least = games[0].taken.size();
    std::string text;
    char line[200];
    for (int i = 0; i < test.copies; i++) {
        least = std::min(least, games[i].taken.size());
        snprintf(line, sizeof(line), " | copy %d: %zu steps, waited %.2f %%, ahead %u, before the others by %.1f ms", i,
                 games[i].taken.size(), games[i].waited / end * 100.0, games[i].steps.Ahead(), games[i].steps.AheadBy(kStepTime));
        text += line;
    }
    size_t others = 0;
    for (int i = 1; i < test.copies; i++) {
        for (size_t s = 0; s < least; s++) {
            for (int player = 0; player < kPlayers; player++) {
                const Pad &a = games[0].taken[s][player], &b = games[i].taken[s][player];
                others += (a.buttons != b.buttons) || (a.x != b.x) || (a.y != b.y) || (a.sees != b.sees);
            }
        }
    }
    printf("%s: %.0f messages a second, %.0f bytes each, at most %zu%s\n", test.name.c_str(),
           messages / test.seconds / test.copies, double(bytes) / messages, largest, text.c_str());
    Expect(others == 0, std::to_string(others) + " buttons weren't the same everywhere");
    const double possible = (test.slow >= 0) ? (1000.0 / test.slowStep) : 30.0; // steps a second
    Expect(least > (test.seconds - ((test.line.stopsTo > 0) ? (test.line.stopsTo - test.line.stopsFrom) : 0.0)) * possible * 0.95 - 30.0,
           "too few steps: " + std::to_string(least));
    // Did every pressed button arrive? (What the last steps gave may still be on its way)
    for (int i = 0; i < test.copies; i++) {
        std::mt19937 again(100 + i);
        for (int player = 0; player < kPlayers; player++) {
            Expect((test.owner[player] >= 0) || (games[i].taken.back()[player].buttons == 0), "a player who isn't there pressed something");
        }
        size_t at = 0, lost = 0;
        for (size_t s = 0; s + 40 < least; s++) {
            for (int player = 0; player < kPlayers; player++) {
                const uint16_t button = static_cast<uint16_t>(1u << (again() % 16));
                const int8_t x = static_cast<int8_t>(again() % 161 - 80), y = static_cast<int8_t>(again() % 161 - 80);
                const uint8_t sees = static_cast<uint8_t>(again() % 2);
                (void)x, (void)y, (void)sees;
                if (test.owner[player] == i) {
                    bool found = false;
                    for (size_t look = s + 1; look <= s + 2 + Lockstep::kMostAhead; look++) {
                        found |= (games[0].taken[look][player].buttons & button) != 0;
                    }
                    lost += !found;
                    at++;
                }
            }
        }
        Expect(lost == 0, std::to_string(lost) + " of " + std::to_string(at) + " buttons of copy " + std::to_string(i) + " never arrived");
        Expect(static_cast<int>(games[i].steps.Ahead()) <= test.mostAhead, "the buttons go out for later steps than needed");
        Expect(games[i].waited / end * 100.0 <= test.mostWaiting, "it had to wait too often");
        if (test.partsAt < 0) {
            Expect(games[i].steps.Parted() < 0, "it says that the games aren't the same any more");
        } else {
            Expect((games[i].steps.Parted() >= test.partsAt) && (games[i].steps.Parted() < test.partsAt + 30),
                   "it didn't notice the right step: " + std::to_string(games[i].steps.Parted()));
        }
    }
}

// Whatever comes from the network: it must never crash, write anywhere else, or stop the others
void Rubbish() {
    std::mt19937 dice(3);
    int taken = 0;
    for (int round = 0; round < 200000; round++) {
        static Lockstep steps;
        if (round % 1000 == 0) {
            steps.Start(round % 2000 ? 1 : 0, 3, { 0, 1, 2, 1 }, 1);
        }
        std::vector<uint8_t> data(dice() % 300);
        for (uint8_t& b : data) {
            b = static_cast<uint8_t>((dice() % 3) ? 0 : dice());
        }
        taken += steps.Read(static_cast<int>(dice() % 5) - 1, data.data(), data.size(), round);
        if (steps.WaitingFor() < 0) {
            steps.Take(round);
            steps.Give({});
        }
        uint8_t out[Lockstep::kMostBytes];
        Expect(steps.Write(dice() % 3, out, sizeof(out)) <= sizeof(out), "too long");
    }
    printf("rubbish: 200000 messages, %d of them could be read\n", taken);
}

} // namespace

int main() {
    const std::array<int8_t, kPlayers> four = { 0, 1, 2, 3 };
    // name, copies, owner, { delay, jitter, lost, twice, stops }, drift, hiccup, seconds, most ahead, most waiting, parts, slow
    Run({ "one network cable", 2, { 0, 1, -1, -1 }, { 0.3, 0.2 } });
    Run({ "good Wi-Fi", 2, { 0, 1, -1, -1 }, { 2.0, 4.0, 0.002 } });
    Run({ "good Wi-Fi, clocks 0.2 % apart", 2, { 0, 1, -1, -1 }, { 2.0, 4.0, 0.002 }, 0.002 });
    Run({ "weak Wi-Fi", 2, { 0, 1, -1, -1 }, { 5.0, 40.0, 0.05, 0.01 }, 0.0, 0.0, 120.0, 2, 3.0 });
    Run({ "something loads every 10 s", 2, { 0, 1, -1, -1 }, { 2.0, 4.0, 0.002 }, 0.0, 10.0, 120.0, 0, 2.0 });
    Run({ "over the internet", 2, { 0, 1, -1, -1 }, { 45.0, 15.0, 0.01, 0.01 }, 0.0, 0.0, 120.0, 2, 2.0 });
    Run({ "far away", 2, { 0, 1, -1, -1 }, { 140.0, 30.0, 0.02, 0.01 }, 0.0, 0.0, 180.0, 6, 5.0 });
    Run({ "every third message is lost", 2, { 0, 1, -1, -1 }, { 3.0, 10.0, 0.33, 0.1 }, 0.0, 0.0, 120.0, 2, 3.0 });
    Run({ "gone for 4 seconds", 2, { 0, 1, -1, -1 }, { 2.0, 4.0, 0.0, 0.0, 40.0, 44.0 }, 0.0, 0.0, 120.0, 0, 5.0 });
    Run({ "four copies", 4, four, { 2.0, 4.0, 0.01 }, 0.0, 0.0, 120.0, 1, 2.0 });
    Run({ "four copies, weak Wi-Fi", 4, four, { 5.0, 30.0, 0.05, 0.01 }, 0.001, 0.0, 120.0, 3, 5.0 });
    Run({ "three players at two copies", 2, { 0, 1, 1, -1 }, { 2.0, 4.0, 0.01 } });
    Run({ "the games part at step 1000", 2, { 0, 1, -1, -1 }, { 2.0, 4.0 }, 0.0, 0.0, 60.0, 0, 2.0, 1000 });
    // (the others have to wait for it, but its own player's buttons mustn't take longer for that)
    Run({ "one PC only manages 25 steps a second", 2, { 0, 1, -1, -1 }, { 0.3, 0.2 }, 0.0, 0.0, 180.0, 0, 20.0, -1, 1, 40.0 });
    Run({ "the first one only manages 28", 2, { 0, 1, -1, -1 }, { 2.0, 4.0, 0.002 }, 0.0, 0.0, 180.0, 0, 20.0, -1, 0, 36.0 });
    Run({ "one of four only manages 25", 4, four, { 2.0, 4.0, 0.01 }, 0.0, 0.0, 180.0, 1, 20.0, -1, 2, 40.0 });
    // (the line got bad after the start: they have to find out for themselves)
    Run({ "two copies, a line that got slow", 2, { 0, 1, -1, -1 }, { 40.0, 4.0 }, 0.0, 0.0, 400.0, 2, 5.0, -1, -1, 0.0, 0 });
    Run({ "three copies, a line that got slow", 3, { 0, 1, 2, -1 }, { 40.0, 4.0 }, 0.0, 0.0, 400.0, 3, 8.0, -1, -1, 0.0, 0 });
    Run({ "three copies, a bit slower only", 3, { 0, 1, 2, -1 }, { 20.0, 5.0 }, 0.0, 0.0, 180.0, 2, 8.0, -1, -1, 0.0, 0 });
    Run({ "four copies, a line that got slow", 4, four, { 40.0, 4.0 }, 0.0, 0.0, 400.0, 3, 8.0, -1, -1, 0.0, 0 });
    Rubbish();
    printf(sWrong ? "%d things are wrong\n" : "everything as it should be\n", sWrong);
    return sWrong ? 1 : 0;
}
