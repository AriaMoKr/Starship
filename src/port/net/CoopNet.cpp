// @lan: see CoopNet.h
#include "CoopNet.h"
#include "CoopMath.h"
#include "CoopNetMenu.h"
#include "CoopNetSettings.h"
#include "CoopNetTable.h"
#include "Lockstep.h"
#include "NetSocket.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <random>
#include <string_view>
#include <thread>
#include <unordered_map>

#include <libultraship.h>
#include <spdlog/spdlog.h>

#include "coop_game_sources.h" // (made by the build)
#include "coop_version.h"
#include "port/notification/notification.h"
#include "port/vr/VRManager.h"
#include "port/vr/VRShows.h"

#undef min // (windows.h)
#undef max

extern "C" {
extern uint8_t gVIsPerFrame;
void Timer_Clear(void);
bool CoopRecord_IsFast(void);
uint32_t CoopRecord_Fingerprint(void);
void FrameInterpolation_DontInterpolateCamera(void);
// SaveState.cpp
bool GameState_KeepFresh(void);
bool GameState_GoBack(void);
// CoopNetGame.c
void CoopNetGame_ReadSave(uint8_t* save);
void CoopNetGame_Begin(const uint8_t* save, const uint32_t* seeds, const uint8_t* own);
void CoopNetGame_Reboot(void);
void CoopNetGame_Hold(void);
int32_t CoopNetGame_InputPlayer(void);
uint32_t CoopNetGame_Voices(void);
}

namespace Net {
namespace {

constexpr uint8_t kProtocol = 1;
constexpr size_t kSaveSize = 256;
constexpr size_t kMostName = 24;
constexpr uint32_t kCheckEvery = 30; // steps
// Two of the 16 button bits have no button. They tell what a player has chosen for themselves, so it counts in the same step
// in every copy, also when it's changed during the game: the stick upside down, and no flashes (they fill everybody's
// screen, so one player who doesn't want them is enough)
constexpr uint16_t kInverted = 0x0040, kNoFlashes = 0x0080;
// Pad::sees: the miniature
constexpr uint8_t kMiniature = 1;
// Nobody has heard from the other side for so long. (In the game there's time to put the headset down for a moment and go to
// the door. Whoever doesn't want to wait can leave in the menu. But somebody who doesn't even answer to the start isn't there)
constexpr double kGoneInLobby = 5000.0, kGoneAtStart = 10000.0, kGoneInGame = 180000.0;
// Before the start, the others wait that long for the host: somebody may take the headset off to help a friend at the PC
constexpr double kHostGoneInLobby = 60000.0;

enum Kind : uint8_t {
    // (FIND, HERE and NO count whatever protocol the other side has, so that different versions can tell each other what's
    // wrong. For that they have to stay as they are)
    FIND = 1, // to everybody in the network: who is waiting for players?
    HERE,     // a host's answer
    JOIN,     // to a host, again and again: I'd like to join, or I'm still here
    WELCOME,  // its answer
    NO,       // its answer if that's impossible, with the reason
    START,    // from the host: everybody starts now, with this
    READY,    // the answer
    STEPS,    // the button presses (Lockstep.h)
    BYE,      // somebody leaves, with the reason
    TABLE,    // where the miniature stands on the players' table (CoopNetTable.h)
};

double Now() {
    static const auto sStart = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - sStart).count();
}

double StepTime() {
    return std::max<int>(gVIsPerFrame, 1) * 1000.0 / 60.0;
}

// Copies can only play together if their game has the same rules: the same version, built from the same sources of the game. (Two
// builds with one version number, such as a draft of a release and the release, can differ)
uint32_t Rules() {
    uint32_t rules = 2166136261u;
    auto add = [&](std::string_view text) {
        for (const char c : text) {
            rules = (rules ^ static_cast<uint8_t>(c)) * 16777619u;
        }
        rules = (rules ^ 0xFF) * 16777619u;
    };
    add(COOP_VERSION);
    rules = (rules ^ COOP_GAME_SOURCES) * 16777619u;
    for (const Setting& setting : kShared) {
        add(setting.name);
    }
    return rules;
}

// The version of the ROM that the game data comes from. (Voice packs in mods/ carry one too, see CoopNetGame_Voices)
uint32_t RomVersion() {
    const auto archives = Ship::Context::GetInstance()->GetResourceManager()->GetArchiveManager()->GetArchives();
    for (const auto& archive : *archives) {
        if (archive->HasGameVersion() && (std::filesystem::path(archive->GetPath()).filename() == "sf64.o2r")) {
            return archive->GetGameVersion();
        }
    }
    return 0;
}

void PutText(Writer& out, const std::string& text, size_t most) {
    const std::string part = text.substr(0, most);
    out.N8(static_cast<uint32_t>(part.size()));
    out.Bytes(part.data(), part.size());
}

std::string TakeText(Reader& in) {
    std::string text(std::min<size_t>(in.N8(), in.Left()), ' ');
    in.Bytes(text.data(), text.size());
    for (char& c : text) { // (it's shown, and written into the log)
        if ((static_cast<uint8_t>(c) < 32) || (c == 127)) {
            c = ' ';
        }
    }
    return text;
}

// What the host sends to everybody at the start
struct Beginning {
    uint32_t game = 0; // a number for this game together. Messages from another one don't count
    int copies = 0;
    std::array<int8_t, kPlayers> owner = { -1, -1, -1, -1 };
    uint32_t ahead = 0;
    bool headset = false;  // somebody wears one
    std::array<uint32_t, 3> seeds = {};
    std::array<uint32_t, std::size(kShared)> settings = {};
    std::array<uint8_t, kSaveSize> save = {};
    std::array<std::string, kCopies> names;
};

struct Other { // another copy
    bool here = false;
    Address at;
    uint32_t id = 0;
    std::string name;
    double heard = 0.0, sent = -1000.0;
    double takes = 0.0, most = 0.0; // so long a message to it takes
    bool headset = false;
    bool ready = false;
};

class Session {
  public:
    std::mutex lock;
    std::condition_variable arrived;

    State state = State::Off;
    std::string note;
    bool isHost = false;
    int me = 0;
    std::array<Other, kCopies> others;
    Beginning beginning;
    bool begins = false; // the game itself still has to go to the title screen
    bool ends = false;   // ... and back to normal
    Lockstep steps;
    std::vector<Found> found;
    std::vector<double> foundAt;
    Address wanted;      // the host to join
    double wantedSince = 0.0;
    TablePlace table;    // the newest one that this copy knows
    double tableSent = -1000.0;
    uint8_t othersSee = 0; // Pad::sees of all the others

    ~Session() {
        Stop();
    }

    bool Start(uint16_t port, bool onlyHere) {
        Stop();
        if (!socket.Open(port, onlyHere)) {
            return false;
        }
        here = onlyHere;
        stop = false;
        thread = std::thread([this] { Run(); });
        return true;
    }

    bool IsRunning() const {
        return thread.joinable();
    }

    void Stop() {
        if (thread.joinable()) {
            stop = true;
            thread.join();
        }
        socket.Close();
        later.clear();
    }

    // Those who have joined, this copy included
    int Count() const {
        return 1 + static_cast<int>(std::count_if(others.begin(), others.end(), [](const Other& o) { return o.here; }));
    }

    // (with the lock)
    void Send(const Address& to, const uint8_t* data, size_t size) {
        if (!socket.IsOpen() || (size == 0)) {
            return;
        }
        if (!bad) {
            socket.Send(to, data, size);
            return;
        }
        // A test: a bad connection
        if (std::uniform_real_distribution<double>(0.0, 100.0)(dice) >= lost) {
            const double when = Now() + delay + std::uniform_real_distribution<double>(0.0, 1.0)(dice) * jitter;
            later.push_back({ when, to, std::vector<uint8_t>(data, data + size) });
        }
    }

    void SendSteps(int to) {
        uint8_t data[1200];
        Writer head(data, 10);
        Head(head, STEPS);
        head.N32(beginning.game);
        const size_t size = steps.Write(to, data + head.Size(), sizeof(data) - head.Size());
        if (size > 0) {
            Send(others[to].at, data, head.Size() + size);
        }
        others[to].sent = Now();
    }

    void SendSteps() {
        for (int copy = 0; copy < beginning.copies; copy++) {
            if ((copy != me) && (isHost || (copy == 0))) {
                SendSteps(copy);
            }
        }
    }

    // To everybody but one. (Empty: they only learn that this copy has left)
    void SayBye(const std::string& why, int butNot = -1) {
        uint8_t data[200];
        Writer out(data, sizeof(data));
        Head(out, BYE);
        out.N32((state == State::Playing) ? beginning.game : id);
        PutText(out, why, 100);
        for (int copy = 0; copy < kCopies; copy++) {
            if (others[copy].here && (copy != butNot)) {
                for (int i = 0; i < 3; i++) { // (one of them will get there)
                    socket.Send(others[copy].at, data, out.Size());
                }
            }
        }
    }

    // The game together is over, for whatever reason. The game's own thread does the rest
    void End(const std::string& why) {
        if (state == State::Playing) {
            ends = true;
        }
        state = State::Off;
        note = why;
        arrived.notify_all();
    }

    void ReadTest(const char* line) {
        bad = (line != nullptr) && (sscanf(line, "%lf/%lf/%lf", &delay, &jitter, &lost) == 3);
    }

    uint32_t id = 0; // this copy's own number: how the host tells apart who wants to join
    uint32_t rom = 0, voices = 0;
    std::string name;

  private:
    struct Late {
        double when;
        Address to;
        std::vector<uint8_t> data;
    };

    static void Head(Writer& out, Kind kind) {
        out.Bytes("S64C", 4);
        out.N8(kProtocol);
        out.N8(kind);
    }

    void Run() {
        while (!stop) {
            socket.Wait(3);
            std::lock_guard guard(lock);
            const double now = Now();
            uint8_t data[1500];
            Address from;
            // (not for ever, if somebody sends more than anyone can read)
            for (int i = 0; i < 200; i++) {
                const int size = socket.Receive(from, data, sizeof(data));
                if (size < 0) {
                    break;
                }
                Reader in(data, static_cast<size_t>(size));
                char magic[4];
                in.Bytes(magic, 4);
                const uint32_t protocol = in.N8();
                const uint32_t kind = in.N8();
                if (in.Good() && (memcmp(magic, "S64C", 4) == 0)) {
                    Take(from, static_cast<Kind>(kind), protocol, in, now);
                }
            }
            if ((state == State::Playing) && isHost && (beginning.copies > 2) && steps.HasNews()) {
                for (int copy = 1; copy < beginning.copies; copy++) { // (the others are waiting for it)
                    if (steps.Owes(copy)) {
                        SendSteps(copy);
                    }
                }
            }
            Tick(now);
            for (size_t i = 0; i < later.size();) {
                if (later[i].when <= now) {
                    socket.Send(later[i].to, later[i].data.data(), later[i].data.size());
                    later.erase(later.begin() + static_cast<std::ptrdiff_t>(i));
                } else {
                    i++;
                }
            }
        }
    }

    int WhoIs(const Address& address) const {
        for (int copy = 0; copy < kCopies; copy++) {
            if (others[copy].here && (others[copy].at == address)) {
                return copy;
            }
        }
        return -1;
    }

    void Refuse(const Address& to, uint32_t itsId, const std::string& why) {
        uint8_t data[300];
        Writer out(data, sizeof(data));
        Head(out, NO);
        PutText(out, why, 200);
        out.N32(itsId);
        Send(to, data, out.Size());
    }

    void Take(const Address& from, Kind kind, uint32_t protocol, Reader& in, double now) {
        if ((protocol != kProtocol) && (kind != FIND) && (kind != HERE) && (kind != NO)) {
            if (isHost && (kind == JOIN)) {
                Refuse(from, 0, "The two games are different versions. Both need the same one");
            }
            return;
        }
        const int copy = WhoIs(from);
        switch (kind) {
            case FIND:
                if (isHost) {
                    uint8_t data[200];
                    Writer out(data, sizeof(data));
                    Head(out, HERE);
                    out.N32(Rules());
                    out.N32(rom);
                    out.N32(voices);
                    out.N8(state == State::Playing);
                    out.N8(static_cast<uint32_t>(Count()));
                    PutText(out, name, kMostName);
                    PutText(out, COOP_VERSION, 16);
                    Send(from, data, out.Size());
                }
                break;
            case HERE:
                if (state == State::Looking) {
                    Found game;
                    const bool sameRules = in.N32() == Rules();
                    const bool sameRom = in.N32() == rom;
                    const bool sameVoices = in.N32() == voices;
                    const bool playing = in.N8() != 0;
                    game.players = static_cast<int>(in.N8());
                    game.name = TakeText(in);
                    const std::string version = TakeText(in);
                    game.address = from.Text();
                    game.why = version != COOP_VERSION    ? "another version of the game: " + version
                               : !sameRules               ? "another build of version " COOP_VERSION
                               : !sameRom                 ? "another version of the ROM"
                               : !sameVoices              ? "another voice pack"
                               : playing                  ? "playing already"
                               : (game.players >= kCopies) ? "four players already"
                                                          : "";
                    if (!in.Good()) {
                        break;
                    }
                    size_t at = 0;
                    while ((at < found.size()) && (found[at].address != game.address)) {
                        at++;
                    }
                    if (at == found.size()) {
                        if (found.size() >= 20) {
                            break;
                        }
                        found.emplace_back();
                        foundAt.push_back(0.0);
                    }
                    found[at] = game;
                    foundAt[at] = now;
                }
                break;
            case JOIN:
                if (isHost) {
                    TakeJoin(from, copy, in, now);
                }
                break;
            case WELCOME:
                if ((state == State::Joining) || (state == State::Joined)) {
                    TakeWelcome(from, in, now);
                }
                break;
            case NO:
                // (also when this copy thinks it's in: the host lets go of somebody who hasn't answered for a while)
                if ((state == State::Joining) || (state == State::Joined)) {
                    const std::string why = TakeText(in);
                    const uint32_t whose = in.N32();
                    if (in.Good() && ((from == wanted) || (whose == id))) {
                        End(why);
                    }
                }
                break;
            case START:
                if (!isHost && (copy == 0)) {
                    TakeStart(in, now);
                }
                break;
            case READY:
                if (isHost && (copy > 0) && (in.N32() == beginning.game)) {
                    others[copy].ready = true;
                    others[copy].heard = now;
                }
                break;
            case STEPS:
                if ((state == State::Playing) && (copy >= 0) && (copy != me) && (in.N32() == beginning.game)) {
                    others[copy].heard = now;
                    others[copy].ready = true;
                    uint8_t rest[1500];
                    const size_t size = std::min(in.Left(), sizeof(rest));
                    in.Bytes(rest, size);
                    const int before = steps.WaitingFor();
                    steps.Read(copy, rest, size, now);
                    if ((before >= 0) && (steps.WaitingFor() < 0)) {
                        arrived.notify_all();
                    }
                }
                break;
            case TABLE:
                if ((state == State::Playing) && (copy >= 0) && (copy != me) && (in.N32() == beginning.game)) {
                    TablePlace its;
                    if (its.Read(in) && its.Newer(table)) {
                        table = its;
                        tableSent = -1000.0; // (the host passes it on at once)
                    }
                }
                break;
            case BYE:
                if (copy >= 0) {
                    const uint32_t which = in.N32();
                    const std::string why = TakeText(in);
                    if (!in.Good()) {
                        break;
                    }
                    // (somebody may have left just before the start reached them: that still has the number from the lobby)
                    if ((state == State::Playing) &&
                        ((which == beginning.game) || (isHost && (which == others[copy].id)))) {
                        const std::string text = why.empty() ? others[copy].name + " has left" : why;
                        if (isHost) { // (the others only talk to the host)
                            SayBye(text, copy);
                        }
                        End(text);
                    } else if (isHost && (which == others[copy].id)) {
                        others[copy] = {};
                        Order();
                    } else if ((state == State::Joined) && (copy == 0)) {
                        End(others[0].name + " doesn't wait any more");
                    }
                }
                break;
        }
    }

    // Somebody has left before the start: the others move up
    void Order() {
        std::stable_sort(others.begin() + 1, others.end(), [](const Other& a, const Other& b) { return a.here && !b.here; });
    }

    void TakeJoin(const Address& from, int copy, Reader& in, double now) {
        const uint32_t itsId = in.N32();
        const uint32_t rules = in.N32();
        const uint32_t itsRom = in.N32();
        const uint32_t itsVoices = in.N32();
        const uint32_t clock = in.N32();
        const double takes = in.N16() / 10.0, most = in.N16() / 10.0;
        const bool itsHeadset = in.N8() != 0;
        const std::string itsName = TakeText(in);
        const std::string version = TakeText(in);
        if (!in.Good()) {
            return;
        }
        if (state == State::Playing) {
            // (its START can have been lost, or it's just a little late)
            if ((copy < 0) || (others[copy].id != itsId)) {
                Refuse(from, itsId, "They are playing already");
            }
            return;
        }
        if (rules != Rules()) {
            Refuse(from, itsId, (version != COOP_VERSION)
                                    ? "The two games are different versions: " COOP_VERSION " there, " + version + " here"
                                    : std::string("Both games are version " COOP_VERSION ", but not the same build. Get both "
                                                  "from the same release"));
            return;
        }
        if (itsRom != rom) {
            Refuse(from, itsId, "The two games were made from different versions of the ROM");
            return;
        }
        if (itsVoices != voices) {
            Refuse(from, itsId, "One of the two games has a voice pack (Japanese or European, in its mods folder), and the other "
                                "one doesn't have the same");
            return;
        }
        for (int i = 1; (copy < 0) && (i < kCopies); i++) {
            if (others[i].here && (others[i].id == itsId)) { // (the same one, by way of another address)
                others[i].at = from;
                copy = i;
            }
        }
        if (copy < 0) {
            copy = 1;
            while ((copy < kCopies) && others[copy].here) {
                copy++;
            }
            if (copy == kCopies) {
                Refuse(from, itsId, "There are four players already");
                return;
            }
            others[copy] = {};
            others[copy].here = true;
            others[copy].at = from;
            SPDLOG_INFO("[net] {} ({}) joins as player {}", itsName, from.Text(), copy + 1);
        }
        Other& other = others[copy];
        other.id = itsId;
        other.name = itsName.empty() ? "Player " + std::to_string(copy + 1) : itsName;
        other.heard = now;
        other.takes = takes;
        other.most = most;
        other.headset = itsHeadset;

        uint8_t data[300];
        Writer out(data, sizeof(data));
        Head(out, WELCOME);
        out.N32(clock);
        out.N32(itsId);
        out.N8(static_cast<uint32_t>(copy));
        out.N8(static_cast<uint32_t>(Count()));
        PutText(out, name, kMostName);
        for (int i = 1; i < kCopies; i++) {
            if (others[i].here) {
                PutText(out, others[i].name, kMostName);
            }
        }
        Send(from, data, out.Size());
    }

    void TakeWelcome(const Address& from, Reader& in, double now) {
        const uint32_t clock = in.N32();
        const uint32_t whose = in.N32();
        const int number = static_cast<int>(in.N8());
        const int count = static_cast<int>(in.N8());
        std::array<std::string, kCopies> names;
        for (int i = 0; i < std::min(count, kCopies); i++) {
            names[i] = TakeText(in);
        }
        if (!in.Good() || (whose != id) || (number < 1) || (number >= kCopies)) {
            return;
        }
        if (!(from == wanted)) {
            // A host that is in the network twice, by cable and by Wi-Fi, may answer with its other address
            if (state != State::Joining) {
                return;
            }
            wanted = from;
        }
        // There and back again: half of it is one way
        const double takes = static_cast<uint32_t>(static_cast<uint32_t>(now) - clock) / 2.0;
        Other& host = others[0];
        if (!host.here) {
            host = {};
            host.here = true;
            host.at = from;
            SPDLOG_INFO("[net] joined {} ({}) as player {}", names[0], from.Text(), number + 1);
        }
        host.heard = now;
        if (takes < 500.0) { // (longer: one of the two slept, that says nothing about the way)
            host.takes += (takes - host.takes) * ((host.takes > 0.0) ? 0.25 : 1.0);
            host.most = std::max(host.most * 0.98, takes);
        }
        me = number;
        for (int i = 0; i < kCopies; i++) {
            beginning.names[i] = names[i];
        }
        host.name = names[0];
        state = State::Joined;
    }

    void PutStart(Writer& out, int to) {
        Head(out, START);
        out.N32(beginning.game);
        out.N8(static_cast<uint32_t>(beginning.copies));
        out.N8(static_cast<uint32_t>(to));
        out.Bytes(beginning.owner.data(), beginning.owner.size());
        out.N8(beginning.ahead);
        out.N8(beginning.headset);
        for (const uint32_t seed : beginning.seeds) {
            out.N32(seed);
        }
        out.N8(static_cast<uint32_t>(beginning.settings.size()));
        for (const uint32_t value : beginning.settings) {
            out.N32(value);
        }
        out.Bytes(beginning.save.data(), beginning.save.size());
        for (const std::string& one : beginning.names) {
            PutText(out, one, kMostName);
        }
    }

    void TakeStart(Reader& in, double now) {
        Beginning start;
        start.game = in.N32();
        if (state == State::Joined) {
            start.copies = static_cast<int>(in.N8());
            const int number = static_cast<int>(in.N8());
            in.Bytes(start.owner.data(), start.owner.size());
            start.ahead = in.N8();
            start.headset = in.N8() != 0;
            for (uint32_t& seed : start.seeds) {
                seed = in.N32();
            }
            const bool sameSettings = in.N8() == start.settings.size();
            for (uint32_t& value : start.settings) {
                value = in.N32();
            }
            in.Bytes(start.save.data(), start.save.size());
            for (std::string& one : start.names) {
                one = TakeText(in);
            }
            if (!in.Good() || !sameSettings || (start.copies < 2) || (start.copies > kCopies) || (number < 1) ||
                (number >= start.copies)) {
                return;
            }
            beginning = start;
            me = number;
            table = {};
            steps.Start(me, beginning.copies, beginning.owner, beginning.ahead);
            state = State::Playing;
            begins = true;
            others[0].heard = now;
            others[0].sent = -1000.0;
            others[0].ready = false;
        } else if ((state != State::Playing) || (start.game != beginning.game)) {
            return;
        }
        uint8_t data[20];
        Writer out(data, sizeof(data));
        Head(out, READY);
        out.N32(beginning.game);
        Send(others[0].at, data, out.Size());
    }

    // What is due by the clock
    void Tick(double now) {
        if (state == State::Looking) {
            if (now - lastFind > 1000.0) {
                lastFind = now;
                uint8_t data[20];
                Writer out(data, sizeof(data));
                Head(out, FIND);
                const uint16_t port = (wanted.port != 0) ? wanted.port : kUsualPort;
                for (const uint32_t everybody : here ? std::vector<uint32_t>{ kThisDevice } : Socket::Everybody()) {
                    Send({ everybody, port }, data, out.Size());
                }
            }
            for (size_t i = 0; i < found.size();) {
                if (now - foundAt[i] > 4000.0) {
                    found.erase(found.begin() + static_cast<std::ptrdiff_t>(i));
                    foundAt.erase(foundAt.begin() + static_cast<std::ptrdiff_t>(i));
                } else {
                    i++;
                }
            }
        } else if ((state == State::Joining) || (state == State::Joined)) {
            Other& host = others[0];
            if (now - host.sent > 250.0) {
                host.sent = now;
                uint8_t data[200];
                Writer out(data, sizeof(data));
                Head(out, JOIN);
                out.N32(id);
                out.N32(Rules());
                out.N32(rom);
                out.N32(voices);
                out.N32(static_cast<uint32_t>(now));
                out.N16(static_cast<uint32_t>(std::clamp(host.takes, 0.0, 6000.0) * 10.0));
                out.N16(static_cast<uint32_t>(std::clamp(host.most, 0.0, 6000.0) * 10.0));
                out.N8(headset);
                PutText(out, name, kMostName);
                PutText(out, COOP_VERSION, 16);
                Send(wanted, data, out.Size());
            }
            if ((state == State::Joining) && (now - wantedSince > kGoneInLobby)) {
                End("No answer from " + wanted.Text() + ". Is the other game waiting for players, in the same network? Or its "
                    "firewall keeps it from hearing you");
            } else if ((state == State::Joined) && (now - host.heard > kHostGoneInLobby)) {
                End("The connection to " + host.name + " is gone");
            }
        } else if (state == State::Hosting) {
            bool gone = false;
            for (int copy = 1; copy < kCopies; copy++) {
                if (others[copy].here && (now - others[copy].heard > kGoneInLobby)) {
                    SPDLOG_INFO("[net] {} doesn't answer any more", others[copy].name);
                    others[copy] = {};
                    gone = true;
                }
            }
            if (gone) {
                Order();
            }
        } else if (state == State::Playing) {
            // (again and again: messages can get lost)
            const bool tells = (table.count > 0) && (now - tableSent > 700.0);
            tableSent = tells ? now : tableSent;
            for (int copy = 0; copy < beginning.copies; copy++) {
                Other& other = others[copy];
                if ((copy == me) || (!isHost && (copy != 0))) {
                    continue;
                }
                if (tells && other.ready) {
                    uint8_t data[120];
                    Writer out(data, sizeof(data));
                    Head(out, TABLE);
                    out.N32(beginning.game);
                    table.Write(out);
                    Send(other.at, data, out.Size());
                }
                if (now - other.heard > (other.ready ? kGoneInGame : kGoneAtStart)) {
                    const std::string text = "The connection between " + name + " and " + other.name + " is gone";
                    SayBye(text); // (it may still get there, and with three or four players the others don't know yet)
                    End(text);
                    return;
                }
                if (isHost && !other.ready) {
                    if (now - other.sent > 40.0) {
                        other.sent = now;
                        uint8_t data[1400];
                        Writer out(data, sizeof(data));
                        PutStart(out, copy);
                        Send(other.at, data, out.Size());
                    }
                } else if (now - other.sent > (steps.Owes(copy) ? 10.0 : 100.0)) {
                    SendSteps(copy);
                }
            }
        }
    }

  public:
    bool headset = false;

  private:
    Socket socket;
    std::thread thread;
    std::atomic<bool> stop = false;
    bool here = false; // (a test: only this device)
    double lastFind = -10000.0;

    bool bad = false;
    double delay = 0.0, jitter = 0.0, lost = 0.0;
    std::minstd_rand dice{ std::random_device{}() };
    std::vector<Late> later;
};

Session& TheSession() {
    static Session sSession;
    return sSession;
}

// ---- What only the game's own thread uses ----
bool sOn = false;      // a game together is running, and this copy is in it
bool sHolding = false; // the last picture is shown again
int sPlayers = 0;
bool sHost = false;
double sWanted = -1.0; // since when this copy has been ready for its next step
double sSlowDown = 0.0;
double sLastWait = 0.0; // so long it had to wait for its last step
uint32_t sInverted = 0; // a bit for each player
bool sNoFlashes = false;
bool sCanGoBack = false; // to a fresh game. Without that, copies of the game can't begin in the same way
uint32_t sVoices = 0;
bool sHeadset = false;
bool sMiniature = false; // somebody has the miniature in front of them
int sJoined = 1; // the host: how many it knew of when it looked last
std::vector<std::string> sOwn; // this device's addresses
double sOwnAt = -100000.0;
std::unordered_map<std::string_view, uint32_t> sSettings;
int64_t sParted = -1;
double sNoteAt = 0.0;
// For the menu: how much of the last seconds went into waiting
double sWaited = 0.0, sWaitedSince = 0.0, sWaitedShare = 0.0;

void Say(const std::string& prefix, const std::string& text, float seconds) {
    SPDLOG_INFO("[net] {} {}", prefix, text);
    Notification::Emit({ .prefix = prefix,
                         .message = text,
                         .messageColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f),
                         .remainingTime = seconds });
}

std::string MyName() {
    return DeviceName().substr(0, kMostName);
}

// "host" or "join": a test that does by itself what people do in the menu. Otherwise nullptr
const char* TestRole() {
    static const char* const sAsked = getenv("STARSHIP_NET");
    static const bool sByHand = (sAsked != nullptr) && (std::string_view(sAsked) == "menu");
    return sByHand ? nullptr : sAsked;
}

// STARSHIP_NET_BEFORE=<level>/<seconds>: the level, as long as the time isn't over; otherwise empty
const char* TestBefore() {
    static std::string sLevel;
    static double sUntil = -1.0;
    if (sUntil < 0.0) {
        const char* before = getenv("STARSHIP_NET_BEFORE");
        const std::string text = (before != nullptr) ? before : "";
        sLevel = text.substr(0, text.find('/'));
        sUntil = (sLevel.size() < text.size()) ? Now() + 1000.0 * atof(text.c_str() + sLevel.size() + 1) : 0.0;
    }
    return (!sOn && (Now() < sUntil)) ? sLevel.c_str() : "";
}

// STARSHIP_NET_LEAVE=<step>: both copies know it, but only the one that isn't the host leaves
uint32_t sTestLeaveAt = (getenv("STARSHIP_NET_LEAVE") != nullptr) ? atoi(getenv("STARSHIP_NET_LEAVE")) : 0;

bool TestLeaves() {
    return (sTestLeaveAt > 0) && (std::string_view(TestRole()) != "host");
}

// Tests stay on this device, unless STARSHIP_NET_ALL is set
bool OnlyHere() {
    return (getenv("STARSHIP_NET") != nullptr) && (getenv("STARSHIP_NET_ALL") == nullptr);
}

uint16_t Port() {
    const char* port = getenv("STARSHIP_NET_PORT");
    const int number = (port != nullptr) ? atoi(port) : 0;
    return ((number > 0) && (number < 65536)) ? static_cast<uint16_t>(number) : kUsualPort;
}

// Everybody goes back to the same beginning
void BeginGame(const Beginning& start, int me, bool host) {
    uint8_t own[kSaveSize];
    CoopNetGame_ReadSave(own); // (this copy's own save file: everybody keeps their own volumes)
    if (!GameState_GoBack()) {
        SPDLOG_WARN("[net] this build can't go back to a fresh game: what was played before may still show");
    }
    Timer_Clear();
    sSettings.clear();
    for (size_t i = 0; i < std::size(kShared); i++) {
        sSettings[kShared[i].name] = start.settings[i];
    }
    sSettings["gCoopPlayers"] = static_cast<uint32_t>(start.copies);
    sInverted = 0;
    sNoFlashes = false;
    sHeadset = start.headset;
    sMiniature = false;
    sPlayers = static_cast<int>(std::count_if(start.owner.begin(), start.owner.end(), [](int8_t o) { return o >= 0; }));
    sHost = host;
    sOn = true;
    gCoopSameMath = true;
    sParted = -1;
    sWanted = -1.0;
    sLastWait = sSlowDown = 0.0;
    sWaited = sWaitedShare = 0.0;
    sWaitedSince = Now();
    CoopNetGame_Begin(start.save.data(), start.seeds.data(), own);
    FrameInterpolation_DontInterpolateCamera();
    // (nobody needs the menu any more. The headset's own one is closed by its button, see ImguiUI.cpp)
    if (const auto menuBar = Ship::Context::GetInstance()->GetWindow()->GetGui()->GetMenuBar(); menuBar != nullptr) {
        menuBar->Hide();
    }
    Say("Playing together:", "you are Player " + std::to_string(me + 1), 6.0f);
}

void EndGame(const std::string& why) {
    sOn = false;
    gCoopSameMath = false;
    sHolding = false;
    sSettings.clear();
    GameState_GoBack();
    Timer_Clear();
    CoopNetGame_Reboot();
    FrameInterpolation_DontInterpolateCamera();
    Say("The game together is over:", why, 10.0f);
    VR::ShowNote(8.0);
}

// STARSHIP_NET: what a person would do in the menu
void Test() {
    static bool sStarted = false;
    static double sNext = 0.0;
    if (TestBefore()[0] != '\0') {
        return;
    }
    const bool isHost = std::string_view(TestRole()) == "host";
    // (whoever joins looks for the game first, unless the test says where it is)
    auto begin = [&] {
        const char* address = getenv("STARSHIP_NET_ADDRESS");
        if (isHost) {
            Host();
        } else if (address != nullptr) {
            Join(std::string(address) + ":" + std::to_string(Port()));
        } else {
            Search();
        }
    };
    if (!sStarted) {
        sStarted = true;
        begin();
        return;
    }
    if (Now() < sNext) {
        return;
    }
    sNext = Now() + 20.0;
    if (sOn && TestLeaves() && (TheSession().steps.Step() >= sTestLeaveAt)) {
        sTestLeaveAt = 0;
        SPDLOG_INFO("[net] test: leaves");
        Leave();
        return;
    }
    const char* copies = getenv("STARSHIP_NET_COPIES");
    const View view = Look();
    if ((view.state == State::Hosting) &&
        (static_cast<int>(view.players.size()) >= ((copies != nullptr) ? atoi(copies) : 2))) {
        Begin();
    } else if ((view.state == State::Off) && !sOn) {
        SPDLOG_INFO("[net] test: {}", view.note);
        sTestLeaveAt = 0; // (the other one may have been the one who left)
        begin();          // (or the host isn't there yet)
    } else if ((view.state == State::Looking) && !view.found.empty() && view.found[0].why.empty()) {
        Join(view.found[0].address);
    }
}

} // namespace

View Look() {
    Session& s = TheSession();
    std::lock_guard guard(s.lock);
    View view;
    view.state = s.state;
    view.note = s.note;
    view.me = s.me;
    if ((s.state == State::Hosting) || s.isHost) {
        view.players.push_back(s.name);
        for (const Other& other : s.others) {
            if (other.here) {
                view.players.push_back(other.name);
                view.takes = std::max(view.takes, other.takes);
            }
        }
    } else if ((s.state == State::Joined) || (s.state == State::Playing)) {
        for (const std::string& one : s.beginning.names) {
            if (!one.empty()) {
                view.players.push_back(one);
            }
        }
        view.takes = s.others[0].takes;
    }
    if (s.state == State::Hosting) {
        if (Now() - sOwnAt > 3000.0) { // (it can change, but asking takes a moment)
            sOwnAt = Now();
            sOwn.clear();
            for (const uint32_t ip : Socket::Own()) {
                sOwn.push_back(Address{ ip, Port() }.Text());
            }
        }
        view.own = sOwn;
    }
    view.found = s.found;
    view.looksFor = (Now() - s.wantedSince) / 1000.0;
    view.stepsLate = static_cast<int>(s.steps.Ahead());
    view.waited = sWaitedShare;
    return view;
}

void TellTable(const TablePlace& place, bool more) {
    if (!sOn) {
        return;
    }
    Session& s = TheSession();
    std::lock_guard guard(s.lock);
    if ((s.state != State::Playing) || (more && (s.table.from != s.me))) {
        return;
    }
    const uint32_t count = std::max<uint32_t>(s.table.count + (more ? 0 : 1), 1);
    s.table = place;
    s.table.count = count;
    s.table.from = static_cast<uint8_t>(s.me);
    s.tableSent = -1000.0;
}

bool CommonTable(TablePlace& place) {
    if (!sOn) {
        return false;
    }
    Session& s = TheSession();
    std::lock_guard guard(s.lock);
    place = s.table;
    return place.count > 0;
}

bool OthersSeeMiniature() {
    if (!sOn) {
        return false;
    }
    Session& s = TheSession();
    std::lock_guard guard(s.lock);
    return (s.othersSee & kMiniature) != 0;
}

// Nobody needs the network any more
static void Rest(Session& s) {
    s.Stop();
    KeepWiFiAwake(false);
    s.isHost = false;
    s.others = {};
    s.found.clear();
    s.foundAt.clear();
}

void Leave() {
    Session& s = TheSession();
    {
        std::lock_guard guard(s.lock);
        if (s.state != State::Off) {
            s.SayBye("");
            s.End((s.state == State::Playing) ? "you have left it" : "");
        }
    }
    Rest(s);
}

static bool Prepare(Session& s) {
    Leave();
    if (!sCanGoBack) { // (see CMakeLists.txt, SAVESTATE_GAME_FILES)
        s.note = "This build of the game can't play over the network. The ones from the releases page can";
        return false;
    }
    s.note.clear();
    s.name = MyName();
    s.id = std::random_device{}() | 1u;
    s.rom = RomVersion();
    s.voices = sVoices;
    s.me = 0;
    s.headset = VR::IsActive();
    s.beginning = {};
    s.wanted = {};
    s.ReadTest(getenv("STARSHIP_NET_LINE"));
    return true;
}

void Host() {
    Session& s = TheSession();
    if (!Prepare(s)) {
        return;
    }
    s.isHost = true;
    s.state = State::Hosting;
    if (!s.Start(Port(), OnlyHere())) {
        s.state = State::Off;
        s.isHost = false;
        s.note = "Port " + std::to_string(Port()) + " is in use. Is the game open a second time?";
        return;
    }
    KeepWiFiAwake(true);
}

void Search() {
    Session& s = TheSession();
    if (!Prepare(s)) {
        return;
    }
    s.wanted.port = Port();
    s.wantedSince = Now();
    s.state = State::Looking;
    if (!s.Start(0, OnlyHere())) {
        s.state = State::Off;
        s.note = "There is no network";
    }
}

void Join(const std::string& address) {
    Session& s = TheSession();
    if (!Prepare(s)) {
        return;
    }
    if (!ReadAddress(address, s.wanted)) {
        s.note = "\"" + address + "\" isn't an address like 192.168.0.10";
        return;
    }
    s.wantedSince = Now();
    s.state = State::Joining;
    if (!s.Start(0, OnlyHere())) {
        s.state = State::Off;
        s.note = "There is no network";
        return;
    }
    KeepWiFiAwake(true);
}

void Begin() {
    Session& s = TheSession();
    std::lock_guard guard(s.lock);
    if (s.state != State::Hosting) {
        return;
    }
    Beginning& start = s.beginning;
    start = {};
    start.game = std::random_device{}() | 1u;
    start.copies = 1;
    start.names[0] = s.name;
    start.owner[0] = 0;
    start.headset = s.headset;
    double most = 0.0;
    for (int copy = 1; copy < kCopies; copy++) {
        Other& other = s.others[copy];
        if (other.here) {
            start.copies++;
            start.owner[copy] = static_cast<int8_t>(copy);
            start.names[copy] = other.name;
            start.headset |= other.headset;
            most = std::max(most, other.most);
            other.ready = false;
            other.sent = -1000.0;
        }
    }
    if (start.copies < 2) {
        return;
    }
    // How many steps earlier the buttons have to be on their way: usually none (see Lockstep.h)
    const double way = ((start.copies > 2) ? 2.0 : 1.0) * most + 6.0;
    start.ahead = std::min<uint32_t>(static_cast<uint32_t>(way / (1000.0 / 30.0)), Lockstep::kMostAhead);
    std::random_device chance;
    for (uint32_t& seed : start.seeds) {
        seed = 1 + chance() % 29999;
    }
    for (size_t i = 0; i < std::size(kShared); i++) {
        const Setting& setting = kShared[i];
        const std::string_view name = setting.name;
        if (setting.whole) {
            int32_t value = CVarGetInteger(setting.name, static_cast<int32_t>(setting.usual));
            if (name == "gCoopSplitscreen") {
                value = 1;
            } else if (name == "gCoopPlayers") {
                value = start.copies;
            } else if (name == "gDebugPause") {
                value = 0;
            }
            memcpy(&start.settings[i], &value, 4);
        } else {
            const float value = CVarGetFloat(setting.name, static_cast<float>(setting.usual));
            memcpy(&start.settings[i], &value, 4);
        }
    }
    CoopNetGame_ReadSave(start.save.data());
    s.table = {};
    s.steps.Start(0, start.copies, start.owner, start.ahead);
    s.state = State::Playing;
    s.begins = true;
    SPDLOG_INFO("[net] {} players start; a message takes up to {:.1f} ms, the buttons go out {} steps earlier",
                start.copies, most, start.ahead);
}

} // namespace Net

using namespace Net;

extern "C" bool CoopNet_StepIsReady(void) {
    static bool sIsFirst = true;
    if (std::exchange(sIsFirst, false)) { // (before anything has changed: the sound's scripts may write into themselves)
        sCanGoBack = GameState_KeepFresh();
        sVoices = CoopNetGame_Voices();
        SPDLOG_INFO("[net] voices {:08x}", sVoices);
    }
    if (TestRole() != nullptr) {
        Test();
    }
    Session& s = TheSession();
    std::unique_lock guard(s.lock);
    if (s.ends) {
        s.ends = false;
        const std::string why = s.note;
        guard.unlock();
        if (sOn) {
            EndGame(why);
        }
        return true;
    }
    if (s.state != State::Playing) {
        const int before = std::exchange(sJoined, (s.state == State::Hosting) ? s.Count() : 1);
        if ((s.state == State::Hosting) && (sJoined > before)) {
            // (the menu may be closed)
            const std::string who = s.others[sJoined - 1].name;
            guard.unlock();
            Say(who, "is here. You can start in the menu: Play over the network", 8.0f);
            VR::ShowNote(8.0);
        } else if ((s.state == State::Off) && s.IsRunning()) { // (somebody else has ended it)
            guard.unlock();
            Rest(s);
        }
        return true;
    }
    if (s.begins) {
        s.begins = false;
        const Beginning start = s.beginning;
        const int me = s.me;
        const bool host = s.isHost;
        guard.unlock();
        BeginGame(start, me, host);
        guard.lock();
    }
    // A test: this copy stands still for a while, as a headset that was taken off
    static const char* const sNap = getenv("STARSHIP_NET_NAP");
    static uint32_t sNapAt = 0;
    static double sNapFor = 0.0;
    if ((sNap != nullptr) && (sNapFor == 0.0) && (sscanf(sNap, "%u/%lf", &sNapAt, &sNapFor) != 2)) {
        sNapFor = -1.0;
    }
    if ((sNapFor > 0.0) && (s.steps.Step() == sNapAt)) {
        std::this_thread::sleep_for(std::chrono::duration<double>(sNapFor)); // (with the lock: its network thread too)
        sNapFor = -1.0;
    }
    if (sWanted < 0.0) {
        sWanted = Now();
    }
    const bool ready = s.arrived.wait_for(guard, std::chrono::milliseconds(15), [&] {
        return (s.steps.WaitingFor() < 0) || (s.state != State::Playing);
    });
    if (s.state != State::Playing) {
        sHolding = false;
        return s.ends ? false : true; // (the next call goes back to the normal game)
    }
    const double now = Now();
    if (!ready) {
        if (!sHolding) {
            sHolding = true;
            CoopNetGame_Hold();
        }
        int copy = s.steps.WaitingFor();
        if (!s.isHost && (now - s.others[0].heard > 1000.0)) {
            copy = 0; // (nothing at all comes from the host, which passes on what the others send)
        }
        if ((now - sWanted > 1500.0) && (now - sNoteAt > 5000.0) && (copy >= 0)) {
            sNoteAt = now;
            const std::string who = s.beginning.names[copy];
            guard.unlock();
            Say("Waiting for", (now - sWanted > 10000.0) ? who + ". You can leave in the menu: Play over the network" : who,
                4.8f);
            VR::ShowNote(6.0);
        }
        return false;
    }
    if (sHolding) {
        sHolding = false;
        sNoteAt = 0.0;
        VR::ShowNote(0.0);
    }
    sLastWait = now - sWanted;
    sWaited += sLastWait;
    if (now - sWaitedSince > 5000.0) {
        sWaitedShare = sWaited / (now - sWaitedSince) * 100.0;
        SPDLOG_INFO("[net] step {}: waited {:.1f} % of the last seconds, {:.1f} ms before the others, buttons {} steps ahead",
                    s.steps.Step(), sWaitedShare, s.steps.AheadBy(StepTime()), s.steps.Ahead());
        sWaited = 0.0;
        sWaitedSince = now;
    }
    return true;
}

extern "C" bool CoopNet_IsHolding(void) {
    return sHolding;
}

extern "C" bool CoopNet_HadToWait(void) {
    return sOn && (sHolding || (sLastWait > 2.0) || (sSlowDown > 0.5));
}

// Milliseconds that this step should take longer
extern "C" double CoopNet_SlowDown(void) {
    return sOn ? sSlowDown : 0.0;
}

// For CoopNetGame.c: everybody's buttons for this step (four of each). Returns the number of players, 0 without a game
// together
extern "C" int32_t CoopNet_Take(uint16_t* buttons, int8_t* x, int8_t* y) {
    if (!sOn) {
        return 0;
    }
    // (Asked before the lock: it takes a moment, and the network's thread doesn't have to wait for it)
    Session& s = TheSession();
    const uint32_t step = s.steps.Step();
    const bool check = (step > 0) && (step % kCheckEvery == 0);
    const uint32_t print = check ? CoopRecord_Fingerprint() : 0;
    std::lock_guard guard(s.lock);
    if (check) {
        s.steps.Check(step, print);
    }
    if (s.steps.WaitingFor() >= 0) {
        return sPlayers; // (the connection has just ended)
    }
    const Pads pads = s.steps.Take((sWanted >= 0.0) ? sWanted : Now());
    sInverted = 0;
    sNoFlashes = sMiniature = false;
    s.othersSee = 0;
    for (int player = 0; player < kPlayers; player++) {
        sMiniature |= (pads[player].sees & kMiniature) != 0;
        s.othersSee |= (s.beginning.owner[player] != s.me) ? pads[player].sees : 0;
        sInverted |= ((pads[player].buttons & kInverted) ? 1u : 0u) << player;
        sNoFlashes |= (pads[player].buttons & kNoFlashes) != 0;
        buttons[player] = pads[player].buttons & static_cast<uint16_t>(~(kInverted | kNoFlashes));
        x[player] = pads[player].x;
        y[player] = pads[player].y;
    }
    if (!CoopRecord_IsFast()) {
        s.steps.Adapt(StepTime());
        sSlowDown = s.steps.SlowDown(StepTime());
    }
    if ((sParted < 0) && (s.steps.Parted() >= 0)) {
        sParted = s.steps.Parted();
        SPDLOG_ERROR("[net] the games are not the same any more after step {}", sParted);
        Say("The two games aren't the same any more.", "It's best to start again together", 12.0f);
        VR::ShowNote(6.0);
    }
    sWanted = -1.0;
    return sPlayers;
}

// What this copy's own player presses, for the next step
extern "C" void CoopNet_Give(const uint16_t* buttons, const int8_t* x, const int8_t* y, bool byPlayer) {
    if (!sOn) {
        return;
    }
    Session& s = TheSession();
    std::lock_guard guard(s.lock);
    if (s.state != State::Playing) {
        return;
    }
    static const bool sTwisted = getenv("STARSHIP_NET_TWIST") != nullptr;
    const uint16_t chosen = ((CVarGetInteger("gInvertYAxis", 0) == 1) ? kInverted : 0) |
                            ((CVarGetInteger("gDisableGorgonFlash", 0) != 0) ? kNoFlashes : 0);
    Pads pads;
    int own = 0;
    for (int player = 0; player < kPlayers; player++) {
        if (s.beginning.owner[player] == s.me) {
            const int from = byPlayer ? player : own++; // (a person uses the first controller, whichever player it is)
            pads[player] = { static_cast<uint16_t>(buttons[from] | chosen), x[from], y[from],
                             (VR_Showing() == VR_SHOWS_MINIATURE) ? kMiniature : uint8_t(0) };
            if (sTwisted) {
                pads[player].x = static_cast<int8_t>(-std::max<int>(pads[player].x, -127));
            }
        }
    }
    s.steps.Give(pads);
    s.SendSteps();
}

extern "C" bool CoopNet_IsOn(void) {
    return sOn;
}

extern "C" int32_t CoopNet_OwnPlayer(void) {
    return sOn ? TheSession().me : -1;
}

extern "C" int32_t CoopNet_Players(void) {
    return sOn ? sPlayers : 0;
}

extern "C" bool CoopNet_SeesAround(void) {
    return sOn ? (sHeadset || sMiniature) : VR_IsActive(); // (the game's own question: not while it draws for the monitor's players)
}

extern "C" bool CoopNet_SeesAll(void) {
    return sOn ? sMiniature : (VR_Showing() == VR_SHOWS_MINIATURE);
}

extern "C" bool CoopNet_KeepsSave(void) {
    return sOn && !sHost;
}

extern "C" bool CoopNet_IsWaiting(void) {
    return (TestRole() != nullptr) && !sOn && (TestBefore()[0] == '\0');
}

extern "C" bool CoopNet_TestGoesOn(void) {
    return (TestRole() != nullptr) && (sTestLeaveAt > 0);
}

extern "C" const char* CoopNet_TestBefore(void) {
    return ((TestRole() != nullptr) && (TestBefore()[0] != '\0')) ? TestBefore() : nullptr;
}

extern "C" void CoopNet_Close(void) {
    Session& s = TheSession();
    if (sOn) {
        // The others may still need this copy's last buttons. (And in a test, all of them have to get to the end: the host
        // waits for the others, and they wait for the host to leave)
        const bool test = TestRole() != nullptr;
        const double end = Now() + (test ? 20000.0 : 700.0);
        while (Now() < end) {
            {
                std::lock_guard guard(s.lock);
                bool waits = test && !s.isHost;
                for (int copy = 0; copy < s.beginning.copies; copy++) {
                    if ((copy != s.me) && (s.isHost || (copy == 0))) {
                        waits |= s.steps.Owes(copy) || (test && (s.steps.StepOf(copy) < s.steps.Step()));
                    }
                }
                if (!waits || (s.state != State::Playing)) {
                    break;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        sOn = false;
    }
    Leave();
}

extern "C" int32_t CoopNet_GetInteger(const char* name, int32_t usual) {
    if (sOn) {
        if (strcmp(name, "gInvertYAxis") == 0) {
            return (sInverted >> CoopNetGame_InputPlayer()) & 1;
        }
        if (strcmp(name, "gDisableGorgonFlash") == 0) {
            return sNoFlashes;
        }
        const auto found = sSettings.find(name);
        if (found != sSettings.end()) {
            return static_cast<int32_t>(found->second);
        }
    }
    return CVarGetInteger(name, usual);
}

extern "C" float CoopNet_GetFloat(const char* name, float usual) {
    if (sOn) {
        const auto found = sSettings.find(name);
        if (found != sSettings.end()) {
            float value;
            memcpy(&value, &found->second, sizeof(value));
            return value;
        }
    }
    return CVarGetFloat(name, usual);
}

extern "C" void CoopNet_SetInteger(const char* name, int32_t value) {
    if (sOn) {
        const auto found = sSettings.find(name);
        if (found != sSettings.end()) {
            found->second = static_cast<uint32_t>(value);
            return;
        }
    }
    CVarSetInteger(name, value);
}

extern "C" void CoopNet_SetFloat(const char* name, float value) {
    // The three volumes: the game only tells the menu what's in this copy's own save file, and the menu knows already
    if (!sOn) {
        CVarSetFloat(name, value);
    }
}
