#pragma once

// @ar: The live view: a tablet beside the table shows the miniature in its own camera's picture, while the player plays. The
// headset draws the miniature once more in each of the game's steps, as the tablet's camera sees it, and sends it there as
// a video (LiveLink.h, LiveVideo.h). The tablet's app (android/view) lays it over its camera's picture.
// The tablet can be carried around: for each of its camera's pictures it tells the game where it was. It knows that by the
// printed markers on the table, which it sees. Where those are in the room, the headset's own cameras find out (VREyes.h).
// If they can't, the player shows the places as for the pictures from outside (VROutside.h). VRManager.cpp includes this.

#include "LiveLink.h"
#include "LivePace.h"
#include "LiveSound.h"
#include "LiveVideo.h"

#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <mutex>

namespace VR {
namespace {

class Live {
  public:
    static constexpr const char* kCvar = "gVR.ARLive";

    // Whether the headset's cameras are of use now, and how often they should look. inRoom: the game is in the player's room.
    // worn: and in front of them. focused: and nothing else is
    Eyes::Wish WantsEyes(bool inRoom, bool worn, bool focused, Eyes::Wish now) const {
        if (!link.Running() || !inRoom) {
            return Eyes::Wish::Nothing;
        }
        if (!worn || (!focused && (now < Eyes::Wish::Seldom))) { // (they may just be asked whether they allow it)
            return (now == Eyes::Wish::Nothing) ? now : Eyes::Wish::Permission;
        }
        if (!link.Connected() || (version < 2)) {
            return Eyes::Wish::Permission;
        }
        return often ? Eyes::Wish::Often : Eyes::Wish::Seldom;
    }

    // The player has switched it on
    bool On() const {
        return link.Running();
    }
    // There's a tablet that shows it, or it's only gone for a moment
    bool Shown() const {
        return link.Running() &&
               (link.Connected() || (std::chrono::steady_clock::now() - thereSince < std::chrono::seconds(10)));
    }

    // What the tablet should know of the headset. worn: the game is running in front of the player. photo: it stands still
    // for pictures. hidden: the player doesn't see the miniature just now. room: another number when the headset has moved the
    // room's origin. Then the places that the tablet knows are no longer right
    void State(bool worn, bool miniature, bool photo, bool hidden, Eyes::State eyes, int room) {
        if (!link.Connected() || (connection != link.Connection())) {
            return;
        }
        nlohmann::json now = { { "worn", worn },   { "eyes", Eyes::Word(eyes) }, { "miniature", miniature },
                               { "photo", photo }, { "hidden", hidden },         { "room", room } };
        if (now != told) {
            told = std::move(now);
            link.Send("STAT", told.dump());
        }
    }

    // The headset's cameras have seen markers
    void Seen(const nlohmann::json& seen) {
        if (version >= 2) {
            link.Send("SEEN", seen.dump());
        }
    }

    // In each of the game's steps. places: what the player has shown (VROutside.h), or nothing yet
    void Step(const nlohmann::json& places) {
        const bool on = (CVarGetInteger(kCvar, 0) == 1);
        if (on != link.Running()) {
            if (!on) {
                VR_LOG_INFO("Live: off");
                Stop();
            } else if (!failed && !link.Start("Quest")) {
                VR_LOG_ERROR("Live: the network can't be used");
                failed = true;
            } else if (!failed) {
                VR_LOG_INFO("Live: on, waiting for a tablet");
            }
        }
        failed &= on;
        if (!link.Connected()) {
            if (known || !name.empty()) {
                VR_LOG_INFO("Live: the tablet is gone");
                name.clear();
                StopVideo();
            }
            return;
        }
        thereSince = std::chrono::steady_clock::now();
        if (connection != link.Connection()) {
            connection = link.Connection();
            name = "a tablet";
            says.clear();
            soon = -1;
            sent = told = nullptr;
            version = 1;
            hears = false;
            often = true;
            unable = false;
            fails = 0;
            StopVideo();
            pace = LivePace{};
            VR_LOG_INFO("Live: a tablet has called");
            link.Send("HELO", nlohmann::json{ { "version", 4 }, { "name", "Star Fox" } }.dump());
        }
        if (sent != places) {
            sent = places;
            known &= hasId; // (else the tablet has to look again)
            link.Send("ROOM", places.dump());
        }
        Listen();
    }

    // What the tablet has said meanwhile. (Not without end: it may go on talking)
    void Listen() {
        LiveLink::Message message;
        for (int i = 0; (i < 20) && link.Next(message, connection); i++) {
            Take(message);
        }
    }

    // Whether the miniature has to be drawn for the tablet now, and as seen by which camera (in the room: STAGE). A place
    // with an id is where it was at one of its pictures: without a new one it isn't known for long
    bool Watching() const {
        return known && !unable && link.Connected() &&
               (!hasId || (std::chrono::steady_clock::now() - viewSince < kGood));
    }
    // From where the miniature is to be drawn now. False: it has been, for every place that the tablet has told
    bool Next() {
        if (views.empty()) {
            return (version < 3) || !hasId;
        }
        Use(views.front());
        views.pop_front();
        return true;
    }
    const XrPosef& Camera() const {
        return camera;
    }
    const XrFovf& Fov() const {
        return fov;
    }
    int Width() const {
        return width;
    }
    int Height() const {
        return height;
    }

    // Nothing to be seen of the miniature now
    void Nothing() {
        if (shown) {
            shown = false;
            link.Send("NONE", std::string());
        }
    }

    // The encoder for the size that the tablet wishes
    bool Ready() {
        const auto now = std::chrono::steady_clock::now();
        const bool same = (videoWidth == width) && (videoHeight == height);
        if (same && !video.Failed()) {
            // (when the network can't keep up, pictures are left out: better a few less than all of them later and later)
            if (!KeepsUp()) {
                LeftOut();
                return false;
            }
            return true;
        }
        if (now - videoSince < std::chrono::seconds(2)) { // (a new start takes a moment: not again and again)
            return false;
        }
        if (same) {
            VR_LOG_INFO("Live: the video encoder has stopped working");
            fails = gave ? 1 : fails + 1;
            if (!gave) {
                video.AsItLikes();
            }
            if (fails > 3) {
                VR_LOG_ERROR("Live: it never gave a picture");
                unable = true;
                StopVideo();
                return false;
            }
        }
        videoSince = now;
        gave = false;
        const char* problem = "";
        bool good = false;
        for (;;) {
            video.Stop();
            videoWidth = width;
            videoHeight = height;
            // (a tablet that doesn't tell what has arrived can't ask for a whole picture either: it gets one now and then)
            good = video.Start(width, height, 30, (version < 3) ? LivePace::kMost : pace.Bits(), (version < 3) ? 2 : 3600,
                               [this](LiveVideo::Kind kind, const uint8_t* data, size_t size, int64_t time) {
                                   SendVideo(kind, data, size, time);
                               },
                               &problem);
            if (good || (width < 640)) {
                break;
            }
            // (a smaller one? The tablet makes it as large as its own picture)
            width = (width * 3 / 4) & ~15;
            height = (height * 3 / 4) & ~7;
        }
        if (!good) {
            VR_LOG_ERROR("Live: %s", problem);
            unable = true; // (else it would be tried in every step)
            StopVideo();
        } else {
            countSince = std::chrono::steady_clock::now();
            VR_LOG_INFO("Live: %d x %d for %s, ready in %d ms", width, height, name.c_str(),
                        (int)std::chrono::duration_cast<std::chrono::milliseconds>(countSince - now).count());
            count = late = 0;
            workSum = 0.0;
            arrived = 0;
            waySum = wayLongest = 0.0f;
        }
        return good;
    }
    void LeftOut() {
        late++;
    }
    // Whether the network takes one more picture now
    bool KeepsUp() {
        if (version < 3) { // (that app doesn't tell)
            return link.Waiting() <= 6;
        }
        const LiveLink::Flow flow = link.HowFar();
        arrived += flow.arrived;
        waySum += flow.sum;
        wayLongest = (std::max)(wayLongest, flow.longest);
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        const bool may = pace.May(now, flow);
        video.SetBits(pace.Bits());
        return may;
    }
    // The picture that is being drawn has this time. It's for that picture of the tablet's of which the place is
    void Mark(int64_t when) {
        std::lock_guard<std::mutex> lock(idsLock);
        if (hasId) {
            ids[when / 1000] = id; // (a video counts in microseconds)
            drawn = id;
            drawnAt = made;
        }
        while (ids.size() > 64) {
            ids.erase(ids.begin());
        }
    }
    // The game has made the next part of its sound. (Its sound's thread says that: the step's picture has been drawn by then)
    void Sound(const int16_t* samples, int frames, int channels) {
        const int64_t first = made;
        made = first + frames; // (nobody else changes it)
        if (!hears || !link.Connected()) {
            sound.Reset();
            return;
        }
        int64_t last = 0, at = 0;
        {
            std::lock_guard<std::mutex> lock(idsLock);
            last = drawn;
            at = drawnAt;
        }
        link.Send("SOUN", sound.Pack(samples, frames, channels, first, last, at));
    }
    // Whether the tablet should hear once more where the player's hands are. (Then Body has to follow)
    bool WantsBody() {
        const auto now = std::chrono::steady_clock::now();
        if ((version < 4) || !shown || !Watching() || (now - bodySince < std::chrono::milliseconds(60))) {
            return false;
        }
        bodySince = now;
        return true;
    }
    // In the room. nullptr: nobody knows
    void Body(const XrVector3f& ship, const XrVector3f& head, const XrVector3f* left, const XrVector3f* right) {
        const auto at = [](const XrVector3f* place) {
            return (place == nullptr) ? nlohmann::json() : nlohmann::json{ place->x, place->y, place->z };
        };
        link.Send("BODY", nlohmann::json{
                              { "ship", at(&ship) }, { "head", at(&head) }, { "left", at(left) }, { "right", at(right) } }
                              .dump());
    }
    // The player takes a picture (a click on the left stick): the tablet keeps its own of this moment
    void Snap() {
        std::vector<uint8_t> time;
        const int64_t now = LiveLink::Now();
        for (int i = 0; i < 8; i++) {
            time.push_back((uint8_t)((uint64_t)now >> (8 * i)));
        }
        link.Send("SNAP", std::move(time));
    }
    // The tablet's own timer has been started: in how many milliseconds it takes the picture (0: it has been stopped). -1:
    // nothing new
    int Soon() {
        return std::exchange(soon, -1);
    }
    // What a picture for the tablet costs the headset, for its log
    void Count(std::chrono::steady_clock::duration work) {
        workSum += std::chrono::duration<double, std::milli>(work).count();
        if (++count < 300) {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        const double seconds = std::chrono::duration<double>(now - countSince).count();
        VR_LOG_INFO("Live: %.1f pictures a second, %.2f ms each, %d left out; there after %.0f ms, %.0f at most; %.1f Mbit/s",
                    count / seconds, workSum / count, late, waySum / (std::max)(arrived, 1), wayLongest,
                    ((version < 3) ? LivePace::kMost : pace.Bits()) * 1e-6);
        countSince = now;
        count = late = 0;
        workSum = 0.0;
        arrived = 0;
        waySum = wayLongest = 0.0f;
    }
    LiveVideo& Video() {
        if (!shown) {
            shown = true;
#ifdef __ANDROID__
            if (version < 3) {
                video.KeyPicture(); // (the first one after a while has to be complete in itself)
            }
#endif
        }
        return video;
    }

    void Stop() {
        StopVideo();
        link.Stop();
        name.clear();
        says.clear();
    }

    // What the menu says about it
    std::string Text(Eyes::State eyes, bool placesReady) const {
        if (failed) {
            return "The home network can't be used";
        }
        if (!link.Running()) {
            return "Your room, you and the miniature, live on a tablet. See android/README.md";
        }
        if (!link.Connected()) {
            return "Waiting for the tablet: start \"Starship Live View\" there, in the same Wi-Fi";
        }
        if (unable) {
            return "This headset can't make a video of the miniature for the tablet";
        }
        if (eyes == Eyes::State::Asking) {
            return "The headset asks whether the game may use its cameras: they look for the markers";
        }
        if (!says.empty()) {
            return says;
        }
        if (Watching()) {
            return "Live on " + name + ". A click on the left stick takes a photo there. Y stops the\n"
                   "game for pictures, and then X hides the miniature here, so that you see the tablet.\n"
                   "It stays hidden when the game goes on, until you press X again";
        }
        if ((eyes == Eyes::State::Denied) || (eyes == Eyes::State::None)) {
            if (!placesReady) {
                return (eyes == Eyes::State::None)
                           ? "Connected. Now show it the places: \"Pictures from outside: set up\""
                           : "The headset's cameras aren't allowed. Switch this off and on to be asked again,\n"
                             "or show the places instead: \"Pictures from outside: set up\"";
            }
            return "Connected. The tablet is looking for the markers";
        }
        return "Connected. Look at the markers on your table for a moment";
    }

  private:
    // A place of the tablet's, and what its camera sees from there
    struct View {
        XrPosef camera;
        XrFovf fov;
        bool hasId; // it's that of one of its pictures: this one
        int64_t id;
    };
    void Use(const View& view) {
        camera = view.camera;
        fov = view.fov;
        std::lock_guard<std::mutex> lock(idsLock);
        hasId = view.hasId;
        id = view.id;
    }

    void StopVideo() {
        video.Stop();
        videoWidth = videoHeight = wishedWidth = wishedHeight = 0;
        known = shown = hasId = false;
        views.clear();
        std::lock_guard<std::mutex> lock(idsLock);
        ids.clear(); // (the encoder's thread has ended)
        drawn = 0;
    }

    void Take(const LiveLink::Message& message) {
        const std::string text(message.data.begin(), message.data.end());
        const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
        if (j.is_discarded() || !j.is_object()) {
            return;
        }
        if (message.type == "HELO") {
            const auto it = j.find("name");
            if ((it != j.end()) && it->is_string()) {
                name = it->get<std::string>().substr(0, 40);
            }
            const auto its = j.find("version");
            version = ((its != j.end()) && its->is_number_integer()) ? its->get<int>() : 1;
            VR_LOG_INFO("Live: %s (version %d)", name.c_str(), version);
        } else if (message.type == "LOST") {
            video.KeyPicture();
        } else if (message.type == "LOOK") {
            const auto it = j.find("often");
            often = (it == j.end()) || !it->is_boolean() || it->get<bool>();
        } else if (message.type == "HEAR") {
            const auto it = j.find("on");
            hears = (it != j.end()) && it->is_boolean() && it->get<bool>();
            VR_LOG_INFO("Live: %s", hears ? "it wants the sound" : "it doesn't want the sound any more");
        } else if (message.type == "SOON") {
            const auto it = j.find("ms");
            soon = ((it != j.end()) && it->is_number_integer()) ? (std::clamp)(it->get<int>(), 0, 60000) : -1;
        } else if (message.type == "SAYS") {
            const auto it = j.find("text");
            says = ((it != j.end()) && it->is_string()) ? it->get<std::string>().substr(0, 200) : std::string();
            for (size_t start = 0; says.size() - start > 72;) { // (the menu becomes as wide as its longest line)
                const size_t space = says.rfind(' ', start + 72);
                if ((space == std::string::npos) || (space <= start)) {
                    break;
                }
                says[space] = '\n';
                start = space + 1;
            }
        } else if (message.type == "VIEW") {
            float place[3], turn[4], tangents[4], size[2];
            if (Numbers(j, "place", place, 3) && Numbers(j, "turn", turn, 4) && Numbers(j, "tangents", tangents, 4) &&
                Numbers(j, "size", size, 2)) {
                const float length =
                    sqrtf(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2] + turn[3] * turn[3]);
                if ((length < 0.5f) || (tangents[1] - tangents[0] < 0.1f) || (tangents[2] - tangents[3] < 0.1f)) {
                    return;
                }
                const auto it = j.find("id");
                View view;
                view.camera = { { turn[0] / length, turn[1] / length, turn[2] / length, turn[3] / length },
                                { place[0], place[1], place[2] } };
                view.fov = { atanf(tangents[0]), atanf(tangents[1]), atanf(tangents[2]), atanf(tangents[3]) };
                view.hasId = (it != j.end()) && it->is_number_integer();
                view.id = view.hasId ? it->get<int64_t>() : 0;
                // The tablet takes about as many pictures a second as the game has steps, but not at the same moments. So each of
                // its places waits for its turn, else some would get two pictures and others none. (Not for long)
                if ((version < 3) || !view.hasId || !known) {
                    Use(view);
                }
                if ((version >= 3) && view.hasId) {
                    views.push_back(view);
                    while (views.size() > 2) {
                        views.pop_front();
                    }
                }
                const int wide = (std::clamp)((int)size[0], 320, 1920) & ~15;
                const int high = (std::clamp)((int)size[1], 240, 1440) & ~7;
                if ((wide != wishedWidth) || (high != wishedHeight)) { // (the video may be smaller, see Ready)
                    width = wishedWidth = wide;
                    height = wishedHeight = high;
                }
                known = true;
                viewSince = std::chrono::steady_clock::now();
            }
        }
    }

    static bool Numbers(const nlohmann::json& j, const char* key, float* to, size_t count) {
        const auto it = j.find(key);
        if ((it == j.end()) || !it->is_array() || (it->size() != count)) {
            return false;
        }
        for (size_t i = 0; i < count; i++) {
            if (!(*it)[i].is_number()) {
                return false;
            }
            to[i] = (*it)[i].get<float>();
            if (!std::isfinite(to[i])) {
                return false;
            }
        }
        return true;
    }

    // (the encoder's thread calls this)
    void SendVideo(LiveVideo::Kind kind, const uint8_t* data, size_t size, int64_t time) {
        if (kind == LiveVideo::Kind::Setup) {
            std::vector<uint8_t> all = { (uint8_t)videoWidth, (uint8_t)(videoWidth >> 8), (uint8_t)videoHeight,
                                         (uint8_t)(videoHeight >> 8) };
            all.insert(all.end(), data, data + size);
            link.Send("VCFG", std::move(all));
            return;
        }
        {
            std::lock_guard<std::mutex> lock(idsLock);
            const auto it = ids.find(time / 1000);
            if (it != ids.end()) {
                time = it->second;
                ids.erase(ids.begin(), std::next(it));
            }
        }
        gave = true;
        std::vector<uint8_t> all;
        all.reserve(9 + size);
        for (int i = 0; i < 8; i++) {
            all.push_back((uint8_t)((uint64_t)time >> (8 * i)));
        }
        all.push_back((kind == LiveVideo::Kind::KeyPicture) ? 1 : 0);
        all.insert(all.end(), data, data + size);
        link.Send("VIDE", std::move(all));
    }

  public:
    // The interpreter's own pictures for it (their size differs from the eyes')
    int pictures = 0, picturesResolved = 0;

  private:
    LiveLink link;
    LivePace pace;
    LiveVideo video;
    uint32_t connection = 0;
    std::chrono::steady_clock::time_point thereSince; // the last moment that a tablet was connected
    nlohmann::json sent, told;
    std::string name, says;
    int soon = -1;      // see Soon
    int version = 1;    // the tablet's app
    bool often = true;  // the headset's cameras should look often
    bool failed = false;
    bool known = false; // the tablet has told where its camera is
    bool shown = false; // the last thing that it got was a picture
    static constexpr std::chrono::milliseconds kGood{ 300 };
    std::chrono::steady_clock::time_point viewSince, bodySince;
    std::deque<View> views; // places that haven't had their picture yet
    std::mutex idsLock;
    bool hasId = false; // its place is that of one of its pictures: this one
    int64_t id = 0;
    std::map<int64_t, int64_t> ids; // of the pictures that the encoder has: their time, and for which of the tablet's
    int64_t drawn = 0, drawnAt = 0; // the last one of those (0: none), and how much of the sound had been made then
    std::atomic<int64_t> made{ 0 };
    std::atomic<bool> hears{ false }; // the tablet wants the sound
    LiveSound sound;
    XrPosef camera = {};
    XrFovf fov = {};
    int width = 0, height = 0, videoWidth = 0, videoHeight = 0, wishedWidth = 0, wishedHeight = 0;
    bool unable = false; // there's no encoder for it
    int fails = 0;       // so often in a row an encoder has stopped before it gave a picture
    std::atomic<bool> gave{ false }; // this one has given one
    int count = 0, late = 0; // since then
    double workSum = 0.0;
    int arrived = 0; // and how the pictures have got to the tablet
    float waySum = 0.0f, wayLongest = 0.0f;
    std::chrono::steady_clock::time_point countSince = std::chrono::steady_clock::now(), videoSince;
};

Live sLive;

} // namespace
} // namespace VR
