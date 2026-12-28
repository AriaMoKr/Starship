#pragma once

// @ar: Pictures from outside: the player, their room and the miniature in one picture. A phone or tablet beside the table
// takes the photo. At the same moment the miniature is drawn once more, as seen from there and with nothing around it, and
// saved as a PNG file. On a PC, android/outside_pictures.py starts both and puts the two together.
// Before that the player shows where things are, with the front of the right controller: the camera, then the table's four
// corners. The tool finds these corners in the photo, and from them it knows which way the camera looks. VRManager.cpp
// includes this.

#include <zlib.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace VR {
namespace {

XrVector3f Plus(const XrVector3f& a, const XrVector3f& b) {
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}

class Outside {
  public:
    // The picture, and the tangents of half its field of view, to the sides and up and down. That's more than the usual
    // camera sees: it needn't look exactly at the middle of the table, as the picture does
    static constexpr int kWidth = 4096, kHeight = 3072;
    static constexpr float kTanX = 1.2f, kTanY = 0.9f;
    // How far the controller's front is ahead of the point that the headset tracks (its aim pose), about. The tool finds
    // out more exactly, from how the controller was held at the five places
    static constexpr float kFront = 0.035f;

    void Start(XrSession session) {
        // The room itself. (LOCAL, which everything else is in, moves when the player holds the Meta button)
        XrReferenceSpaceCreateInfo info = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
        info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
        info.poseInReferenceSpace.orientation.w = 1.0f;
        if (XR_FAILED(xrCreateReferenceSpace(session, &info, &stage))) {
            stage = XR_NULL_HANDLE;
        }
    }
    void Stop() {
        if (writer.joinable()) {
            writer.join();
        }
        if (stage != XR_NULL_HANDLE) {
            xrDestroySpace(stage);
        }
        *this = Outside{};
    }

    // The player shows the places, one after the other, while the menu is open
    void SetUp() {
        points.clear();
        settingUp = true;
        letGo = false;
        due = 0;
    }
    void MenuClosed() {
        if (settingUp) {
            points.clear();
            settingUp = false;
        }
    }
    // The headset has moved the room's origin: they are all somewhere else now
    void RoomMoved() {
        points.clear();
    }
    bool Available() const {
        return stage != XR_NULL_HANDLE;
    }
    // The room itself
    XrSpace Stage() const {
        return stage;
    }
    bool Ready() const {
        return !settingUp && (points.size() == kPoints);
    }
    // What the menu says about it
    const char* Text() const {
        static const char* const kNext[kPoints] = {
            "1 of 5: touch the camera with the front of the right controller, and pull the trigger",
            "2 of 5: now a corner of the table in the same way (or the point in the middle of a marker)",
            "3 of 5: the next corner, going around the table (or the next marker)",
            "4 of 5: the next corner (or marker)",
            "5 of 5: the last corner (or marker)",
        };
        return settingUp ? kNext[points.size()]
               : Ready() ? "Ready: a click on the left stick takes a picture, three seconds later"
                         : "For pictures with you and your room in them. See android/README.md";
    }
    // Whether the right trigger is taken: it shows a place, or was just pulled for the last one
    bool TakesTrigger() const {
        return settingUp || !letGo;
    }
    // The right controller, and its trigger. True: that was one of the places
    bool Show(XrSpace controller, XrTime time, bool pulled) {
        if (!pulled) {
            letGo = true;
            return false;
        }
        XrSpaceLocation at = { XR_TYPE_SPACE_LOCATION };
        // (tracked: the headset may not see the controller there, and then it only guesses where it is)
        constexpr XrSpaceLocationFlags kSeen = XR_SPACE_LOCATION_POSITION_VALID_BIT |
                                               XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
                                               XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
        if (!letGo || !settingUp || XR_FAILED(xrLocateSpace(controller, stage, time, &at)) ||
            ((at.locationFlags & kSeen) != kSeen)) {
            return false;
        }
        letGo = false;
        points.push_back(at.pose);
        settingUp = points.size() < kPoints;
        VR_LOG_INFO("Outside: place %d of %d shown", (int)points.size(), kPoints);
        return true;
    }

    // The player wants a picture. It's taken a bit later, so that they can hold still. live: a tablet shows the miniature now
    // (VRLive.h). It takes a picture of its own then, and doesn't need the places for that
    void Click(XrTime time, bool live) {
        if (((due != 0) && !itsOwn) || (!Ready() && !live)) {
            return;
        }
        due = time + kWait;
        itsOwn = false;
        told = kWait / kSecond + 1;
        onlyLive = !Ready();
        name = Name();
        if (onlyLive) {
            VR_LOG_INFO("Outside: the tablet's own picture in %d ms", (int)(kWait / 1000000));
        } else {
            // (the tool waits for this line. Then it has the time to get the camera ready)
            VR_LOG_INFO("Outside: %s in %d ms", name.c_str(), (int)(kWait / 1000000));
        }
    }
    // The tablet takes a picture by itself in so many milliseconds, with its own timer (0: it doesn't any more). Whoever
    // stands in front of it doesn't see its screen: so the controllers buzz for that, too
    void Expect(XrTime time, int soon) {
        if ((due != 0) && !itsOwn) {
            return; // (the player's own comes first)
        }
        itsOwn = soon > 0;
        due = itsOwn ? time + soon * (kSecond / 1000) : 0;
        told = (std::min)(soon * (kSecond / 1000), kWait) / kSecond + 1; // (only the last three seconds)
        VR_LOG_INFO("Outside: %s (%d ms)", itsOwn ? "the tablet takes a picture by itself" : "the tablet has stopped its timer", soon);
    }
    // Whether this is the moment for the tablet's picture. (Once)
    bool Now() {
        return std::exchange(now, false);
    }
    // For every picture of the headset. How long the controllers should buzz now (nanoseconds; 0: not at all): shortly for
    // each second until then, and longer at the moment itself
    XrDuration Count(XrTime time) {
        if (due == 0) {
            return 0;
        }
        const XrDuration left = due - time;
        if (left <= 0) {
            due = 0;
            now = !itsOwn;
            wanted = !itsOwn && !onlyLive;
            return kSecond / 4;
        }
        const XrDuration seconds = (left + kSecond - 1) / kSecond;
        if (seconds >= told) {
            return 0;
        }
        told = seconds;
        return kSecond / 25;
    }
    // One of the game's steps is over. It takes two of them: in the first one, all that faces the player's eyes turns to
    // the camera. The headset's pictures lie between two steps, and only after the second one it has turned in both
    void Step(bool miniature) {
        phase = (!miniature || (phase == 2)) ? 0 : (phase == 1) ? 2 : wanted ? 1 : 0;
        if (wanted && !miniature) {
            VR_LOG_INFO("Outside: no miniature to be seen now");
        }
        wanted = false;
    }
    bool SeenByCamera() const {
        return phase != 0;
    }
    bool Due() const {
        return phase == 2;
    }

    // Something in the room (as the places are kept), in the space that everything is drawn in
    XrPosef InLocal(const XrPosef& there) const {
        return { Multiply(room.orientation, there.orientation),
                 Plus(Rotate(room.orientation, there.position), room.position) };
    }
    // ... and the other way round
    XrVector3f InRoom(const XrVector3f& here) const {
        return Rotate(Conjugate(room.orientation), Minus(here, room.position));
    }
    // The places as the player has shown them, for the live view (VRLive.h). In the room
    nlohmann::json Places() const {
        nlohmann::json shownThere = nlohmann::json::array();
        if (Ready()) {
            for (const XrPosef& pose : points) {
                const XrVector3f& p = pose.position;
                const XrQuaternionf& t = pose.orientation;
                shownThere.push_back({ { "place", { p.x, p.y, p.z } }, { "turn", { t.x, t.y, t.z, t.w } } });
            }
        }
        return { { "shown", shownThere }, { "front", { 0.0f, 0.0f, -kFront } } };
    }

    // Where the room is now, in this space (for the live view, too). And the camera, and the picture's direction: towards the
    // middle of the table
    void Locate(XrSpace local, XrTime time) {
        XrSpaceLocation at = { XR_TYPE_SPACE_LOCATION };
        constexpr XrSpaceLocationFlags kKnown =
            XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if ((stage == XR_NULL_HANDLE) || XR_FAILED(xrLocateSpace(stage, local, time, &at)) ||
            ((at.locationFlags & kKnown) != kKnown)) {
            return; // (it's where it was before)
        }
        room = at.pose;
        if (!Ready()) {
            return;
        }
        shown.clear();
        places.clear();
        XrVector3f table = {};
        for (const XrPosef& point : points) {
            const XrVector3f p = Plus(Rotate(at.pose.orientation, point.position), at.pose.position);
            shown.push_back({ Multiply(at.pose.orientation, point.orientation), p });
            places.push_back(Plus(p, Rotate(shown.back().orientation, { 0.0f, 0.0f, -kFront })));
            if (places.size() > 1) {
                table = { table.x + places.back().x / (kPoints - 1), table.y + places.back().y / (kPoints - 1),
                          table.z + places.back().z / (kPoints - 1) };
            }
        }
        const XrVector3f back = Minus(places[0], table);
        const float yaw = atan2f(back.x, back.z), pitch = -atan2f(back.y, sqrtf(back.x * back.x + back.z * back.z));
        const XrQuaternionf nod = { sinf(pitch * 0.5f), 0.0f, 0.0f, cosf(pitch * 0.5f) };
        view = { XR_TYPE_VIEW };
        view.pose = { Multiply(Turned(yaw), nod), places[0] };
        view.fov = { -atanf(kTanX), atanf(kTanX), atanf(kTanY), -atanf(kTanY) };
    }
    const XrView& View() const {
        return view;
    }

    // The picture has been drawn (RGBA, the top row first; the colors are multiplied with the alpha). The rest is done
    // beside the game. facts: what the caller knows about it
    void Save(std::vector<uint8_t>&& pixels, nlohmann::json&& facts) {
        phase = 0;
        const auto vector = [](const XrVector3f& v) { return nlohmann::json{ v.x, v.y, v.z }; };
        const XrQuaternionf& q = view.pose.orientation;
        facts["version"] = 2;
        facts["size"] = { kWidth, kHeight };
        facts["tangents"] = { kTanX, kTanY };
        facts["camera"] = { { "place", vector(places[0]) },
                            { "right", vector(Rotate(q, { 1.0f, 0.0f, 0.0f })) },
                            { "up", vector(Rotate(q, { 0.0f, 1.0f, 0.0f })) },
                            { "back", vector(Rotate(q, { 0.0f, 0.0f, 1.0f })) } };
        facts["corners"] = nlohmann::json::array();
        for (size_t i = 1; i < places.size(); i++) {
            facts["corners"].push_back(vector(places[i]));
        }
        // The controller at the five places, and what the places above count as the way to its front
        facts["shown"] = nlohmann::json::array();
        for (const XrPosef& pose : shown) {
            const XrQuaternionf& t = pose.orientation;
            facts["shown"].push_back({ { "place", vector(pose.position) }, { "turn", { t.x, t.y, t.z, t.w } } });
        }
        facts["front"] = { 0.0f, 0.0f, -kFront };
        if (writer.joinable()) {
            writer.join();
        }
        writer = std::thread([file = name, pixels = std::move(pixels), facts = std::move(facts)]() mutable {
            const std::filesystem::path folder = Ship::Context::GetPathRelativeToAppDirectory("outside");
            std::error_code error;
            std::filesystem::create_directories(folder, error);
            std::ofstream((folder / (file + ".json"))) << facts.dump(2) << "\n";
            const bool written = WritePng(folder / (file + ".png"), pixels, kWidth, kHeight);
            VrLog(!written, written ? "Outside: %s saved" : "Outside: %s could not be saved", file.c_str());
        });
    }

  private:
    static constexpr int kPoints = 5; // the camera, and the table's corners
    static constexpr XrDuration kSecond = 1000000000, kWait = 3 * kSecond;

    static std::string Name() {
        const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        char text[40] = "";
        std::strftime(text, sizeof(text), "outside-%Y%m%d-%H%M%S", std::localtime(&now));
        return text;
    }

    // PNG files don't multiply their colors with the alpha
    static bool WritePng(const std::filesystem::path& path, const std::vector<uint8_t>& pixels, int width, int height) {
        std::ofstream out(path, std::ios::binary);
        const auto number = [](uint32_t n, uint8_t* to) {
            for (int i = 0; i < 4; i++) {
                to[i] = (uint8_t)(n >> (24 - 8 * i));
            }
        };
        const auto chunk = [&](const char* type, const uint8_t* data, uint32_t size) {
            uint8_t head[8], tail[4];
            number(size, head);
            memcpy(head + 4, type, 4);
            number((uint32_t)crc32(crc32(0, head + 4, 4), data, size), tail);
            out.write((const char*)head, 8);
            out.write((const char*)data, size);
            out.write((const char*)tail, 4);
        };
        out.write("\x89PNG\r\n\x1a\n", 8);
        uint8_t header[13] = {};
        number((uint32_t)width, header);
        number((uint32_t)height, header + 4);
        header[8] = 8; // bits, and then: with colors and alpha
        header[9] = 6;
        chunk("IHDR", header, sizeof(header));

        z_stream z = {};
        if (deflateInit(&z, 3) != Z_OK) {
            return false;
        }
        const size_t stride = (size_t)width * 4;
        std::vector<uint8_t> row(1 + stride), above(stride), now(stride), packed(1 << 18);
        row[0] = 2; // (each row as the difference to the one above)
        for (int y = 0; y <= height; y++) {
            const bool last = y == height;
            if (!last) {
                const uint8_t* from = pixels.data() + y * stride;
                for (size_t x = 0; x < stride; x += 4) {
                    const int alpha = from[x + 3];
                    for (int c = 0; c < 3; c++) {
                        now[x + c] = (alpha == 0) ? 0 : (uint8_t)(std::min)((from[x + c] * 255 + alpha / 2) / alpha, 255);
                    }
                    now[x + 3] = (uint8_t)alpha;
                }
                for (size_t x = 0; x < stride; x++) {
                    row[1 + x] = (uint8_t)(now[x] - above[x]);
                }
                std::swap(above, now);
            }
            z.next_in = row.data();
            z.avail_in = last ? 0 : (uInt)row.size();
            do {
                z.next_out = packed.data();
                z.avail_out = (uInt)packed.size();
                deflate(&z, last ? Z_FINISH : Z_NO_FLUSH);
                const uint32_t size = (uint32_t)(packed.size() - z.avail_out);
                if (size > 0) {
                    chunk("IDAT", packed.data(), size);
                }
            } while (z.avail_out == 0);
        }
        deflateEnd(&z);
        chunk("IEND", nullptr, 0);
        out.close();
        return out.good();
    }

    XrSpace stage = XR_NULL_HANDLE;
    XrPosef room = { { 0.0f, 0.0f, 0.0f, 1.0f }, {} }; // (its origin)
    std::vector<XrPosef> points;    // the controller at the five places, in the room (stage)
    std::vector<XrPosef> shown;     // the same, as Locate() found them last,
    std::vector<XrVector3f> places; // and its front there
    XrView view = { XR_TYPE_VIEW };
    bool settingUp = false;
    bool letGo = true;    // the trigger, since the last place was shown
    XrTime due = 0;       // when the next picture is taken (0: none is wanted)
    XrDuration told = 0;  // the seconds left when the controllers buzzed last
    bool onlyLive = false; // only the tablet takes one
    bool itsOwn = false;   // and it does so by its own timer
    bool now = false;     // this is its moment
    bool wanted = false;  // with the game's next steps
    int phase = 0;        // of these (Step)
    std::string name;
    std::thread writer;
};

Outside sOutside;

} // namespace
} // namespace VR
