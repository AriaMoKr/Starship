#pragma once

// @ar: The live view's connection (VRLive.h): the game waits in the home network for a tablet that wants to show it. Once a
// second it tells everyone there that it's here, and the first one that calls is connected. Nothing of this happens unless
// the player has switched the live view on in the menu.
// Both sides send messages: four letters, the length of what follows (4 bytes, the lowest first), and that.
//
// From the game (places are in the room, STAGE, in meters; a turn is a quaternion x, y, z, w; cameras look along their -z):
//   HELO {version, name}
//   STAT {worn, eyes, miniature, photo, hidden, room}: whether the player wears the headset; its cameras (VREyes.h): on, off,
//        asking, denied or none; whether there's a miniature now; whether the game stands still for pictures, and whether the
//        player has hidden the miniature from themselves then. room: another number when the headset has moved the room's
//        origin. Places from before that are no longer right
//   SEEN {place, turn, focal, middle, size, speed, markers: [{number, corners, size, fits}]}: where the headset's camera was
//        when it saw markers, how it sees (pixels), how fast the head turned (radians a second), and what it saw (Markers.java)
//   ROOM {front, shown}: the places that the player has shown with the controller (VROutside.h)
//   VCFG the video's width and height (2 bytes each), and what its decoder has to know first
//   VIDE a picture of it: the id of the VIEW that it was drawn for (8 bytes; without one the time, see Now), whether it needs
//        no earlier picture (1 byte), and the picture. NONE: there's nothing to see now. A tablet of version 3 gets pictures
//        that need no earlier one only at the beginning and when it asks for one (LOST), and one of version 2 every 2 seconds
//   SOUN (to version 4, while it wants to HEAR) the next part of the game's sound, see LiveSound.h: the count of its first
//        frame, the id of the VIEW that was drawn last (0: none yet), and the count at that moment (8 bytes each); for the
//        left ear and the right one: the sample before it (2 bytes), how large the steps are (1 byte) and a 0; and then a byte
//        for each frame, the lower half of it for the left ear
//   BODY {ship, head, left, right} (to version 4, 15 times a second): where the player's ship, the headset and both controllers
//        are, or null. A hand that's nearer to the tablet than the ship belongs in front of the miniature
//   SNAP the time (8 bytes): the player wants a photo of this moment
//   TIME the answer to PING: what that said, and the time (8 bytes each)
// From the tablet:
//   HELO {version, name}
//   PING its own time (8 bytes), once a second. When nothing comes for 5 seconds, it's gone
//   VIEW {id, place, turn, tangents: [left, right, up, down], size}: where its camera was at one of its pictures, and what it
//        sees. The id is that picture's time. It's good for 0.3 seconds; without an id it's good until the next one. For
//        version 3 the miniature is drawn once for each of them, for older ones in each step for the newest
//   HAVE (from version 3) how many pictures of the video have arrived since the connection was made (4 bytes), after each
//   LOST (from version 3) its decoder has lost its way: the next picture has to be one that needs no earlier one
//   LOOK {often}: how often the headset's cameras should look for markers: 5 times a second, or once in 2 seconds
//   SAYS {text}: what the headset's menu should say. Empty: its own text
//   SOON {ms}: its own timer has been started: in so many milliseconds it takes a photo (0: it has been stopped)
//   HEAR {on}: (from version 4) whether it wants the game's sound: it records a video

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace VR {

class LiveLink {
  public:
    // The port that the tablet listens on for "StarshipLive 1 <port> <name>", and the one that it calls
    static constexpr uint16_t kCallPort = 47290, kPort = 47291;

    struct Message {
        std::string type;
        std::vector<uint8_t> data;
    };

    LiveLink() = default;
    LiveLink(const LiveLink&) = delete;
    ~LiveLink() {
        Stop();
    }

    bool Start(const std::string& name);
    void Stop();
    bool Running() const {
        return listener.joinable();
    }
    bool Connected() const {
        return connected;
    }
    // Counts the connections: another number is another tablet, or the same one once more
    uint32_t Connection() const {
        return connection;
    }

    // What the tablet of this connection said. False: nothing new
    bool Next(Message& message, uint32_t from);
    void Send(const char* type, std::vector<uint8_t>&& data);
    void Send(const char* type, const std::string& data) {
        Send(type, std::vector<uint8_t>(data.begin(), data.end()));
    }
    // The time that the pictures are marked with (nanoseconds). The tablet finds out how far its own clock is from this one
    static int64_t Now();
    // How many messages still wait to be sent (the network can't keep up)
    size_t Waiting();

    // How the video gets through, by the tablet's answers (HAVE). Times are in milliseconds
    struct Flow {
        int under = 0;         // so many pictures are on their way
        float oldest = 0.0f;   // for so long the first one of them
        bool whole = false;    // and it's one that needs no earlier one, which is several times as large
        int arrived = 0;       // so many have arrived since the last question, and the times that they took. (Without the
        float quickest = 0.0f; // large ones, and those that had to wait behind them)
        float longest = 0.0f;
        float sum = 0.0f;
    };
    Flow HowFar();

  private:
    using Socket = intptr_t;
    static constexpr Socket kNone = -1;

    void Listen();
    void Talk(Socket other);
    void Arrived(uint32_t count);
    void Write(Socket other);
    void Announce(Socket caller);

    std::string name;
    Socket server = kNone;
    std::thread listener;
    std::atomic<bool> stop{ false }, connected{ false }, broken{ false };
    std::atomic<uint32_t> connection{ 0 };

    std::mutex mutex;
    std::condition_variable news;
    std::deque<Message> inbox, outbox;
    uint32_t inboxOf = 0; // the connection that it's from
    struct Picture {
        int64_t sent;
        bool whole, behind; // behind: it has to wait for a whole one before it
    };
    std::deque<Picture> pictures; // of the video: those on their way
    uint32_t have = 0;            // and how many have arrived before them
    Flow flow;                    // since the last question
};

} // namespace VR
