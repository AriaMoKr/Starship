// @lan: several copies of the game play together. Each of them works out the whole game by itself, and only the button
// presses travel. A step (30 a second) is taken as soon as everybody's buttons for it are there, so that all copies take
// the same steps with the same buttons. The game is the same everywhere then, as tests/coop_repeat_test.py shows.
//
// The game reads the controllers one step before it uses them. What a copy reads in one step is for the next one, and it
// goes out at once: it has a whole step (33 ms) to arrive. In a good network nobody waits, and playing together answers
// just as quickly as playing alone. If the buttons come too late too often, their copy sends them for a step later
// ("ahead"), until everybody has them in time.
//
// One copy is the host (0). The others only talk to it, and it passes on what they send. Messages can get lost, so each
// one holds everything that the other side hasn't confirmed yet.
//
// Nothing in here knows the game, the network or the time: tests/coop_lockstep_test.cpp tries it with bad connections.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace Net {

constexpr int kPlayers = 4; // the game's controllers
constexpr int kCopies = 4;

struct Pad {
    uint16_t buttons = 0;
    int8_t x = 0, y = 0;
    uint8_t sees = 0; // what this player has in front of them, as far as that decides what stays in the game (CoopNet.cpp)
};
using Pads = std::array<Pad, kPlayers>;

// Puts numbers into a message, lowest byte first
class Writer {
  public:
    Writer(uint8_t* newTo, size_t newMost) : to(newTo), most(newMost) {
    }
    void N8(uint32_t v) {
        if (size < most) {
            to[size++] = static_cast<uint8_t>(v);
        } else {
            fits = false;
        }
    }
    void N16(uint32_t v) {
        N8(v);
        N8(v >> 8);
    }
    void N32(uint32_t v) {
        N16(v);
        N16(v >> 16);
    }
    void Bytes(const void* from, size_t count) {
        for (size_t i = 0; i < count; i++) {
            N8(static_cast<const uint8_t*>(from)[i]);
        }
    }
    size_t Size() const {
        return fits ? size : 0;
    }

  private:
    uint8_t* to;
    size_t most, size = 0;
    bool fits = true;
};

// Reads them again. What comes from the network can be anything: after its end there are only zeros, and Good() is false
class Reader {
  public:
    Reader(const uint8_t* newFrom, size_t newSize) : from(newFrom), size(newSize) {
    }
    uint32_t N8() {
        if (at < size) {
            return from[at++];
        }
        good = false;
        return 0;
    }
    uint32_t N16() {
        const uint32_t low = N8();
        return low | (N8() << 8);
    }
    uint32_t N32() {
        const uint32_t low = N16();
        return low | (N16() << 16);
    }
    void Bytes(void* to, size_t count) {
        for (size_t i = 0; i < count; i++) {
            static_cast<uint8_t*>(to)[i] = static_cast<uint8_t>(N8());
        }
    }
    size_t Left() const {
        return size - at;
    }
    bool Good() const {
        return good;
    }

  private:
    const uint8_t* from;
    size_t size, at = 0;
    bool good = true;
};

// All times are in milliseconds
class Lockstep {
  public:
    static constexpr uint32_t kKept = 256; // steps that are kept
    static constexpr uint32_t kMostAhead = 12;
    static constexpr size_t kMostBytes = 1100; // of a message: as many as go through every network in one piece
    static constexpr int kChecks = 4;

    // newOwner: whose controllers a player uses (the number of the copy), or -1. newAhead: see above
    void Start(int newMe, int newCopies, const std::array<int8_t, kPlayers>& newOwner, uint32_t newAhead) {
        *this = Lockstep();
        me = newMe;
        copies = newCopies;
        owner = newOwner;
        ahead = std::min(newAhead, kMostAhead);
        Fill(Pads()); // (nobody can have pressed anything for the first steps)
    }

    uint32_t Step() const {
        return step;
    }
    uint32_t Ahead() const {
        return ahead;
    }

    // The first copy whose buttons for this step aren't here yet, or -1: the step can be taken
    int WaitingFor() const {
        for (int copy = 0; copy < copies; copy++) {
            if (next[copy] <= step) {
                return copy;
            }
        }
        return -1;
    }

    // Everybody's buttons for this step; it's taken then. wanted: when this copy was ready for it, before any waiting
    Pads Take(double wanted) {
        Pads pads;
        for (int player = 0; player < kPlayers; player++) {
            if ((owner[player] >= 0) && (owner[player] < copies)) {
                pads[player] = kept[owner[player]][step % kKept][player];
            }
        }
        for (int copy = 0; copy < copies; copy++) {
            if (copy != me) {
                timing[copy].Add(wanted - came[copy][step % kKept]);
            }
        }
        step++;
        return pads;
    }

    // What this copy's own players press now, once after each Take
    void Give(const Pads& pads) {
        for (int player = 0; player < kPlayers; player++) {
            if (owner[player] == me) {
                const uint16_t missed = pending[player].buttons; // (pressed while nothing had to be sent)
                pending[player] = pads[player];
                pending[player].buttons |= missed;
            }
        }
        if (Fill(pending)) {
            for (Pad& pad : pending) {
                pad.buttons = 0;
            }
        }
    }

    // What this copy's game was after a step, as one number. If another copy's was different, they aren't the same game
    // any more (Parted)
    void Check(uint32_t ofStep, uint32_t value) {
        checks[me][checkAt++ % kChecks] = { ofStep, value };
        Compare();
    }
    // The first step after which the games weren't the same, or -1
    int64_t Parted() const {
        return parted;
    }

    // The message for a copy (the host's for each of the others, theirs for the host). Returns its size
    size_t Write(int to, uint8_t* message, size_t most) const {
        Writer out(message, std::min(most, kMostBytes));
        out.N32(step);
        out.N8(ahead);
        for (int copy = 0; copy < copies; copy++) {
            out.N32(next[copy]);
            // How early that copy's buttons are here: usually, and at least (tenths of a millisecond). And how often
            // they were late
            out.N16(Tenths(timing[copy].usual));
            out.N16(Tenths(Least(copy)));
            out.N8(Late(copy));
        }
        for (int copy = 0; copy < copies; copy++) {
            if ((copy == me) || (me == 0)) {
                for (const auto& check : checks[copy]) {
                    out.N32(check.step);
                    out.N32(check.value);
                }
            }
        }
        for (int copy = 0; copy < copies; copy++) {
            if ((copy == to) || ((copy != me) && (me != 0))) {
                continue;
            }
            const int players = PlayersOf(copy);
            const uint32_t first = std::max(lacks[to][copy], (next[copy] > kKept) ? (next[copy] - kKept) : 0);
            const size_t room = (kMostBytes - out.Size()) / static_cast<size_t>(copies);
            const uint32_t fit = static_cast<uint32_t>(room / std::max<size_t>(1, players * 5u));
            const uint32_t count = (first < next[copy]) ? std::min({ next[copy] - first, fit, 200u }) : 0;
            out.N32(first);
            out.N8(count);
            for (uint32_t i = 0; i < count; i++) {
                for (int player = 0; player < kPlayers; player++) {
                    if (owner[player] == copy) {
                        const Pad& pad = kept[copy][(first + i) % kKept][player];
                        out.N16(pad.buttons);
                        out.N8(static_cast<uint8_t>(pad.x));
                        out.N8(static_cast<uint8_t>(pad.y));
                        out.N8(pad.sees);
                    }
                }
            }
        }
        return out.Size();
    }

    // Takes a message from a copy. Returns false if it makes no sense
    bool Read(int from, const uint8_t* message, size_t size, double now) {
        Reader in(message, size);
        std::array<uint32_t, kCopies> has = {};
        std::array<Timing, kCopies> seen;
        const uint32_t itsStep = in.N32();
        const uint32_t itsAhead = in.N8();
        for (int copy = 0; copy < copies; copy++) {
            has[copy] = in.N32();
            seen[copy].usual = static_cast<int16_t>(in.N16()) / 10.0;
            seen[copy].least[0] = static_cast<int16_t>(in.N16()) / 10.0;
            seen[copy].late[0] = static_cast<int>(in.N8());
        }
        std::array<std::array<CheckOf, kChecks>, kCopies> itsChecks = {};
        for (int copy = 0; copy < copies; copy++) {
            if ((copy == from) || (from == 0)) {
                for (auto& check : itsChecks[copy]) {
                    check.step = in.N32();
                    check.value = in.N32();
                }
            }
        }
        if (!in.Good() || (from < 0) || (from >= copies) || (from == me) || ((from != 0) && (me != 0))) {
            return false;
        }
        for (int copy = 0; copy < copies; copy++) {
            if ((copy == me) || ((copy != from) && (from != 0))) {
                continue;
            }
            const uint32_t first = in.N32();
            const uint32_t count = in.N8();
            for (uint32_t i = 0; i < count; i++) {
                Pads pads;
                for (int player = 0; player < kPlayers; player++) {
                    if (owner[player] == copy) {
                        pads[player].buttons = static_cast<uint16_t>(in.N16());
                        pads[player].x = static_cast<int8_t>(in.N8());
                        pads[player].y = static_cast<int8_t>(in.N8());
                        pads[player].sees = static_cast<uint8_t>(in.N8());
                    }
                }
                // (Older ones are here already. There is never a gap: the sender begins with the first that is missing)
                if (in.Good() && (first + i == next[copy]) && (next[copy] < step + kKept / 2)) {
                    Put(copy, pads, now);
                    news = true;
                }
            }
        }
        if (!in.Good()) {
            return false;
        }
        for (int copy = 0; copy < copies; copy++) {
            // (messages can overtake each other)
            lacks[from][copy] = std::max(lacks[from][copy], std::min(has[copy], next[copy]));
            if ((copy != me) && ((copy == from) || (from == 0))) {
                checks[copy] = itsChecks[copy];
            }
        }
        // How early this copy's buttons are with the others. The host has passed on the worst that anybody sees
        theirs[from] = seen[me];
        for (int copy = 1; (me == 0) && (copy < copies); copy++) {
            passedOn[from][copy] = seen[copy];
        }
        aheadOf[from] = std::min(itsAhead, kMostAhead);
        stepOf[from] = std::max(stepOf[from], itsStep);
        Compare();
        return true;
    }

    // The host: has anything new come since the last question? The others are waiting for it
    bool HasNews() {
        return std::exchange(news, false);
    }

    // How far the other side was when it sent its last message
    uint32_t StepOf(int copy) const {
        return stepOf[copy];
    }

    // Does the other side still lack something?
    bool Owes(int to) const {
        for (int copy = 0; copy < copies; copy++) {
            if ((copy != to) && ((copy == me) || (me == 0)) && (lacks[to][copy] < next[copy])) {
                return true;
            }
        }
        return false;
    }

    // So many milliseconds this copy is ahead of the others (less than 0: behind them). The one that is ahead always has
    // to wait, the others never
    double AheadBy(double stepTime) const {
        double most = -1000.0;
        for (int copy = 0; copy < copies; copy++) {
            if ((copy != me) && ((me == 0) || (copy == 0))) {
                const double mine = timing[copy].usual - stepTime * (1 + aheadOf[copy]);
                const double its = theirs[copy].usual - stepTime * (1 + ahead);
                most = std::max(most, (its - mine) / 2.0);
            }
        }
        return most;
    }

    // Once a step: how much longer it should take, so that the copies come closer together without anybody noticing.
    // (At the start there's only the title screen, and it may go faster)
    double SlowDown(double stepTime) const {
        const double by = AheadBy(stepTime) - 1.5;
        return (step < 8) ? 0.0 : (step < 90) ? std::clamp(by * 0.3, 0.0, 12.0) : std::clamp(by * 0.1, 0.0, 2.0);
    }

    // Once a step: sends the buttons for a later step if they come too late, and for an earlier one if there's time
    void Adapt(double stepTime) {
        if ((step % 32 != 0) || (step < 90)) {
            return;
        }
        double least = 1000.0;
        int often = 0;
        for (int copy = (me == 0) ? 1 : 0; copy < ((me == 0) ? copies : 1); copy++) {
            least = std::min(least, theirs[copy].least[0]);
            often = std::max(often, theirs[copy].late[0]);
        }
        // While the copies are still apart, one of them has to wait, whatever the network does. And if this one is behind and
        // never has to wait itself, then its device is too slow, and that's why its buttons are late: sending them for a later
        // step wouldn't help, the others would only be further ahead then. (22 ms: beyond that, SlowDown can't bring them together.
        // With three or four copies everybody can be behind the first one, because the others' buttons come by way of it. But
        // then they do have to wait)
        bool waits = false;
        for (int copy = 0; copy < copies; copy++) {
            waits |= (copy != me) && (timing[copy].late[1] >= 3);
        }
        const double by = AheadBy(stepTime);
        const bool apart = std::abs(by) > 6.0;
        const bool slow = !waits && (by < -22.0);
        late = ((often >= 3) && !slow) ? (late + 1) : 0;
        early = (least > stepTime + 15.0) ? (early + 1) : 0;
        if ((late >= (apart ? 5 : 3)) && (ahead < kMostAhead)) {
            ahead++;
            late = early = 0;
        } else if ((early >= 10) && (ahead > 0)) {
            ahead--;
            late = early = 0;
        }
    }

  private:
    struct CheckOf {
        uint32_t step = 0, value = 0; // (step 0: none)
    };
    // How early the buttons are: an average, the least of the last 32 to 64 steps, and how many of the 32 before were
    // late (a single hiccup, while something loads, doesn't matter)
    struct Timing {
        double usual = 0.0;
        std::array<double, 2> least = { 1000.0, 1000.0 };
        std::array<int, 2> late = { 0, 0 };
        int count = 0;
        void Add(double value) {
            value = std::clamp(value, -1000.0, 1000.0);
            usual += (value - usual) / std::min(++count, 16);
            if (count % 32 == 0) {
                least = { 1000.0, least[0] };
                late = { 0, late[0] };
                count = 32; // (it only counts on for the average)
            }
            least[0] = std::min(least[0], value);
            late[0] += (value < 2.0) ? 1 : 0;
        }
    };

    static uint32_t Tenths(double value) {
        return static_cast<uint16_t>(static_cast<int16_t>(std::clamp(value, -3000.0, 3000.0) * 10.0));
    }

    double Least(int copy) const {
        double least = std::min(timing[copy].least[0], timing[copy].least[1]);
        for (int other = 1; (me == 0) && (other < copies); other++) {
            if (other != copy) {
                least = std::min(least, passedOn[other][copy].least[0]);
            }
        }
        return least;
    }

    uint32_t Late(int copy) const {
        int most = timing[copy].late[1];
        for (int other = 1; (me == 0) && (other < copies); other++) {
            if (other != copy) {
                most = std::max(most, passedOn[other][copy].late[0]);
            }
        }
        return static_cast<uint32_t>(most);
    }

    int PlayersOf(int copy) const {
        return static_cast<int>(std::count(owner.begin(), owner.end(), static_cast<int8_t>(copy)));
    }

    void Put(int copy, const Pads& pads, double now) {
        kept[copy][next[copy] % kKept] = pads;
        came[copy][next[copy] % kKept] = now;
        next[copy]++;
    }

    // This copy's own buttons, for as many steps as are due
    bool Fill(const Pads& pads) {
        bool any = false;
        while (next[me] < step + 1 + ahead) {
            Put(me, pads, 0.0);
            any = true;
        }
        return any;
    }

    void Compare() {
        for (const CheckOf& mine : checks[me]) {
            for (int copy = 0; copy < copies; copy++) {
                for (const CheckOf& its : checks[copy]) {
                    if ((mine.step != 0) && (mine.step == its.step) && (mine.value != its.value) &&
                        ((parted < 0) || (mine.step < parted))) {
                        parted = mine.step;
                    }
                }
            }
        }
    }

    int me = 0, copies = 1;
    std::array<int8_t, kPlayers> owner = { -1, -1, -1, -1 };
    uint32_t step = 0;  // the next one to take
    uint32_t ahead = 0;
    int late = 0, early = 0;
    bool news = false;
    Pads pending;
    std::array<uint32_t, kCopies> next = {}; // of each copy's buttons: the first step that isn't here
    std::array<std::array<Pads, kKept>, kCopies> kept = {};
    std::array<std::array<double, kKept>, kCopies> came = {};
    std::array<std::array<uint32_t, kCopies>, kCopies> lacks = {}; // [who][of whose buttons]: its first missing step
    std::array<Timing, kCopies> timing;                            // how early each copy's buttons are here
    std::array<Timing, kCopies> theirs;                            // how early this copy's buttons are there
    std::array<std::array<Timing, kCopies>, kCopies> passedOn;     // the host: [who][of whose buttons]
    std::array<uint32_t, kCopies> aheadOf = {};
    std::array<uint32_t, kCopies> stepOf = {};
    std::array<std::array<CheckOf, kChecks>, kCopies> checks = {};
    uint32_t checkAt = 0;
    int64_t parted = -1;
};

} // namespace Net
