#pragma once

// @ar: The headset's own eyes on the player's table, for the live view (VRLive.h) and for a table with several players (VRTable.h):
// its cameras see the printed markers, and it knows where it was at that moment. So the tablet gets to know where the markers are in
// the room, without the player having to touch them, and so does this game. Eyes.java has the camera and finds the markers in its
// pictures; here comes the headset's place to that. Nothing of the pictures is kept or sent. VRManager.cpp includes this.
// On the PC build that imitates the headset, TEST_EYES names a file with the markers' corners in the room (a line for each:
// its number, 0 to 3, and x y z of the four corners, meters): what the camera would see of them is worked out.

#ifdef __ANDROID__
#include <SDL2/SDL_system.h>
#include <jni.h>
#include <time.h>
#endif

#include <atomic>
#include <deque>
#include <fstream>
#include <mutex>
#include <sstream>

#include "VRMarkers.h"

namespace VR {
namespace {

class Eyes {
  public:
    // (The same numbers as in Eyes.java)
    enum class Wish { Nothing, Permission, Seldom, Often };
    enum class State { Off, Asking, On, Denied, None };

    // How the camera sees, as Android has it: in pixels, and where it is on the head, with the turn from the head's axes to
    // its own (to the right, down, ahead)
    struct Lens {
        float focal, middleX, middleY, width, height;
        XrVector3f place;
        XrQuaternionf turn;
    };
    struct Sight { // a marker in a picture
        int number;
        double corners[8], size, fits;
    };

    void Start(XrInstance newInstance, XrSession session) {
        instance = newInstance;
        XrReferenceSpaceCreateInfo info = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
        info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
        info.poseInReferenceSpace.orientation.w = 1.0f;
        if (XR_FAILED(xrCreateReferenceSpace(session, &info, &head))) {
            head = XR_NULL_HANDLE;
        }
#ifdef __ANDROID__
        if (XR_FAILED(xrGetInstanceProcAddr(instance, "xrConvertTimespecTimeToTimeKHR", (PFN_xrVoidFunction*)&convert))) {
            convert = nullptr;
        }
#endif
    }
    void Stop() {
        Want(Wish::Nothing);
        {
            // (a last picture may still come, on another thread, and the headset's software is gone by then)
            std::lock_guard<std::mutex> lock(mutex);
            if (head != XR_NULL_HANDLE) {
                xrDestroySpace(head);
                head = XR_NULL_HANDLE;
            }
        }
        Forget();
    }

    // The headset may move the room's origin, as when the player draws a new play area. What was known then isn't right any
    // more. Room: another number each time. True: it has
    bool HandleEvent(const XrEventDataBuffer& event) {
        if ((event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) &&
            (reinterpret_cast<const XrEventDataReferenceSpaceChangePending*>(&event)->referenceSpaceType ==
             XR_REFERENCE_SPACE_TYPE_STAGE)) {
            VR_LOG_INFO("Eyes: the room's origin has moved");
            {
                std::lock_guard<std::mutex> lock(mutex);
                room++;
            }
            Forget();
            Know(room, {});
            return true;
        }
        return false;
    }
    int Room() const {
        return room;
    }

    // What's needed just now. isQuiet: only if the player has allowed it already, they aren't asked
    void Want(Wish newWish, bool isQuiet = false) {
        if ((newWish == wish) && (isQuiet == quiet)) {
            return;
        }
        wish = newWish;
        quiet = isQuiet;
        Tell();
    }
    Wish Wanted() const {
        return wish;
    }
    State Now() const {
        return (wish == Wish::Nothing) ? State::Off : state.load();
    }

    // For each of the headset's pictures. stage: the room. shown: when this one will be seen. send(json): what the camera has
    // seen, and where it was
    template <class Send> void Step(XrSpace stage, XrTime shown, Send send) {
        if ((wish < Wish::Seldom) || (stage == XR_NULL_HANDLE) || (head == XR_NULL_HANDLE)) {
            if (!ways.empty()) {
                Forget();
            }
            return;
        }
        Remember(stage, shown);
#ifndef __ANDROID__
        Imitate(stage, shown);
#endif
        for (;;) {
            Event event;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (events.empty()) {
                    break;
                }
                event = std::move(events.front());
                events.pop_front();
            }
            if (!event.seen) {
                // (at once: a headset doesn't know for long where it was)
                Where where = { event.time };
                where.picture = event.picture;
                age = (float)(ways.empty() ? 0 : ways.back().time - event.time) * 1.0e-6f;
                where.known = Then(stage, event.time, where.pose, where.speed);
                places.push_back(where);
                if (places.size() > 8) {
                    places.pop_front();
                }
                continue;
            }
            const auto at = std::find_if(places.begin(), places.end(),
                                         [&event](const Where& one) { return one.picture == event.picture; });
            const bool known = (at != places.end()) && at->known;
            Count(event, known);
            if (known && !event.markers.empty()) {
                send(Tale(event, *at));
                Learn(event, *at);
            }
        }
    }

    // ---- from Eyes.java, on its threads

    void Is(int newState) {
        state = (State)(std::clamp)(newState, 0, 4);
        VR_LOG_INFO("Eyes: %s", Word((State)state));
    }
    void Picture(int64_t time) {
        std::lock_guard<std::mutex> lock(mutex);
        if (head == XR_NULL_HANDLE) {
            return;
        }
        Event event;
        event.picture = time;
        event.time = ToXr(time);
        events.push_back(std::move(event));
        if (events.size() > 20) { // (the headset shows nothing now)
            events.pop_front();
        }
    }
    void Saw(int64_t time, const Lens& lens, std::vector<Sight>&& markers, float milliseconds) {
        Event event;
        event.picture = time;
        event.seen = true;
        event.lens = lens;
        event.markers = std::move(markers);
        event.milliseconds = milliseconds;
        std::lock_guard<std::mutex> lock(mutex);
        events.push_back(std::move(event));
    }

    // Where they lie in the room, from all that has been seen. strange: one was somewhere else just now, so more looks have to tell
    void Know(int ofRoom, const VR::Markers& markers, bool strange = false) {
        std::lock_guard<std::mutex> lock(mutex);
        if (ofRoom != room) {
            return;
        }
        known = markers;
        for (int i = 0; i < kMarkers; i++) {
            const VR::Marker &is = markers[i], &was = lastNews[i];
            const XrVector3f d = Minus(is.at, was.at);
            strange |= (is.known != was.known) || (is.good != was.good) || (is.known && (Dot(d, d) > 0.005f * 0.005f));
        }
        if (strange) {
            lastNews = markers;
            news++;
        }
    }

    // ---- for a table with several players

    VR::Markers Known() const {
        std::lock_guard<std::mutex> lock(mutex);
        return known;
    }
    // Another number each time that something new is known
    int News() const {
        std::lock_guard<std::mutex> lock(mutex);
        return news;
    }

    // For the tablet, and the log
    static const char* Word(State state) {
        static const char* const kWords[] = { "off", "asking", "on", "denied", "none" };
        return kWords[(int)state];
    }

  private:
    struct Event {
        int64_t picture = 0; // the picture's own time
        XrTime time = 0;     // and in the headset's
        bool seen = false;   // what was in it, else: it has just been taken
        Lens lens = {};
        std::vector<Sight> markers;
        float milliseconds = 0.0f;
    };
    // Where the head was
    struct Where {
        XrTime time = 0;
        XrPosef pose = { { 0.0f, 0.0f, 0.0f, 1.0f }, {} };
        float speed = 0.0f; // how fast it turned (radians a second)
        int64_t picture = 0;
        bool known = false;
    };

    // Android's clock in the headset's time
    XrTime ToXr(int64_t time) const {
#ifdef __ANDROID__
        if (convert != nullptr) {
            const timespec split = { (time_t)(time / 1000000000), (long)(time % 1000000000) };
            XrTime result = 0;
            if (XR_SUCCEEDED(convert(instance, &split, &result))) {
                return result;
            }
        }
#endif
        return time; // (Meta's headsets count the same way)
    }

    void Tell() {
#ifdef __ANDROID__
        JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
        jobject activity = (jobject)SDL_AndroidGetActivity();
        if ((env == nullptr) || (activity == nullptr)) {
            return;
        }
        jclass type = env->GetObjectClass(activity);
        const jmethodID eyes = env->GetMethodID(type, "eyes", "(I)V");
        if (eyes != nullptr) {
            constexpr int kQuiet = 8;
            env->CallVoidMethod(activity, eyes, (jint)((int)wish | (quiet ? kQuiet : 0)));
        }
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            VR_LOG_ERROR("Eyes: the app doesn't answer");
        }
        env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
#else
        // (TEST_EYES_STATE=denied: the player hasn't allowed it)
        const char* answer = getenv("TEST_EYES_STATE");
        const State now = (getenv("TEST_EYES") == nullptr)                       ? State::None
                          : (answer != nullptr) && (strcmp(answer, "denied") == 0) ? State::Denied
                          : (wish >= Wish::Seldom)                               ? State::On
                                                                                 : State::Off;
        if (now != state) {
            Is((int)now);
        }
#endif
    }

    // ---- where the head was

    bool Locate(XrSpace stage, XrTime time, XrPosef& pose) const {
        XrSpaceLocation at = { XR_TYPE_SPACE_LOCATION };
        constexpr XrSpaceLocationFlags kKnown =
            XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
            XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
        if ((time <= 0) || XR_FAILED(xrLocateSpace(head, stage, time, &at)) || ((at.locationFlags & kKnown) != kKnown)) {
            return false;
        }
        pose = at.pose;
        return true;
    }

    void Forget() {
        std::lock_guard<std::mutex> lock(mutex);
        events.clear();
        ways.clear();
        places.clear();
    }

    // The way of the last second: a headset may no longer know where it was when a picture arrives
    void Remember(XrSpace stage, XrTime shown) {
#ifdef __ANDROID__
        timespec split;
        clock_gettime(CLOCK_MONOTONIC, &split);
        const XrTime now = ToXr(split.tv_sec * 1000000000LL + split.tv_nsec);
#else
        const XrTime now = shown - 30000000;
#endif
        Where where = { now };
        if ((!ways.empty() && (now <= ways.back().time)) || !Locate(stage, now, where.pose)) {
            return;
        }
        if (!ways.empty()) {
            const XrVector3f d = Minus(where.pose.position, ways.back().pose.position);
            if (d.x * d.x + d.y * d.y + d.z * d.z > 0.1f) { // (nobody is that fast: the headset has corrected itself)
                ways.clear();
            }
        }
        ways.push_back(where);
        while (ways.back().time - ways.front().time > 1000000000) {
            ways.pop_front();
        }
    }
    bool Remembered(XrTime time, XrPosef& pose) const {
        for (size_t i = 1; i < ways.size(); i++) {
            const Where &a = ways[i - 1], &b = ways[i];
            if ((a.time > time) || (b.time < time) || (b.time - a.time > 100000000)) {
                continue;
            }
            const float part = (float)((double)(time - a.time) / (double)(b.time - a.time));
            const XrVector3f &p = a.pose.position, &q = b.pose.position;
            pose.position = { p.x + (q.x - p.x) * part, p.y + (q.y - p.y) * part, p.z + (q.z - p.z) * part };
            const XrQuaternionf &s = a.pose.orientation, &t = b.pose.orientation;
            const float side = (s.x * t.x + s.y * t.y + s.z * t.z + s.w * t.w < 0.0f) ? -1.0f : 1.0f;
            XrQuaternionf r = { s.x + (side * t.x - s.x) * part, s.y + (side * t.y - s.y) * part,
                                s.z + (side * t.z - s.z) * part, s.w + (side * t.w - s.w) * part };
            const float length = sqrtf(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
            pose.orientation = { r.x / length, r.y / length, r.z / length, r.w / length };
            return true;
        }
        return false;
    }
    static float Angle(const XrQuaternionf& a, const XrQuaternionf& b) {
        const XrQuaternionf d = Multiply(Conjugate(a), b);
        return 2.0f * atan2f(sqrtf(d.x * d.x + d.y * d.y + d.z * d.z), fabsf(d.w));
    }
    // At this time. The headset is asked, too: it knows it more exactly than the way that's remembered, but for how long isn't
    // said anywhere. So its answer only counts if it's about the same
    bool At(XrSpace stage, XrTime time, XrPosef& pose) {
        XrPosef asked;
        if (!Remembered(time, pose)) {
            return false;
        }
        if (!Locate(stage, time, asked)) {
            unanswered++;
            return true;
        }
        const XrVector3f d = Minus(asked.position, pose.position);
        const float away = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z), turned = Angle(asked.orientation, pose.orientation);
        apart = (std::max)(apart, away);
        turnedApart = (std::max)(turnedApart, turned);
        if ((away > 0.015f) || (turned > 0.02f)) {
            disagreed++;
        } else {
            pose = asked;
        }
        return true;
    }
    // And how fast it turned
    bool Then(XrSpace stage, XrTime time, XrPosef& pose, float& speed) {
        constexpr XrDuration kStep = 20000000;
        XrPosef before;
        if (!At(stage, time, pose) || !At(stage, time - kStep, before)) {
            return false;
        }
        speed = Angle(before.orientation, pose.orientation) / (kStep * 1.0e-9f);
        return true;
    }

    // ---- what the tablet gets to know

    // The camera's place in the room, for axes as the headset has them: to the right, up, and back
    static XrPosef CameraIn(const XrPosef& at, const Lens& lens) {
        const XrQuaternionf over = { 1.0f, 0.0f, 0.0f, 0.0f }; // (down and ahead become up and back)
        const XrQuaternionf fromHead = Multiply(over, lens.turn);
        const XrVector3f place = Rotate(at.orientation, lens.place);
        return { Multiply(at.orientation, Conjugate(fromHead)),
                 { at.position.x + place.x, at.position.y + place.y, at.position.z + place.z } };
    }
    static nlohmann::json Tale(const Event& event, const Where& where) {
        const XrPosef camera = CameraIn(where.pose, event.lens);
        const XrVector3f& p = camera.position;
        const XrQuaternionf& t = camera.orientation;
        nlohmann::json markers = nlohmann::json::array();
        for (const Sight& one : event.markers) {
            markers.push_back({ { "number", one.number },
                                { "corners", std::vector<double>(one.corners, one.corners + 8) },
                                { "size", one.size },
                                { "fits", one.fits } });
        }
        return { { "place", { p.x, p.y, p.z } },
                 { "turn", { t.x, t.y, t.z, t.w } },
                 { "focal", event.lens.focal },
                 { "middle", { event.lens.middleX, event.lens.middleY } },
                 { "size", { event.lens.width, event.lens.height } },
                 { "speed", where.speed },
                 { "markers", markers } };
    }

    // And this game: Eyes.java works it out from several looks, and tells it by Know
    void Learn(const Event& event, const Where& where) {
#ifdef __ANDROID__
        const XrPosef camera = CameraIn(where.pose, event.lens);
        const XrVector3f& p = camera.position;
        const XrQuaternionf& t = camera.orientation;
        const float from[8] = { p.x, p.y, p.z, t.x, t.y, t.z, t.w, where.speed };
        JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
        jobject activity = (jobject)SDL_AndroidGetActivity();
        if ((env == nullptr) || (activity == nullptr)) {
            return;
        }
        jclass type = env->GetObjectClass(activity);
        const jmethodID placed = env->GetMethodID(type, "eyesPlaced", "(JI[F)V");
        jfloatArray numbers = env->NewFloatArray(8);
        if ((placed != nullptr) && (numbers != nullptr)) {
            env->SetFloatArrayRegion(numbers, 0, 8, from);
            env->CallVoidMethod(activity, placed, (jlong)event.picture, (jint)room, numbers);
        }
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        env->DeleteLocalRef(numbers);
        env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
#else
        VR::Markers now = Known();
        bool isNew = false;
        for (const Sight& one : event.markers) {
            for (const Corners& real : table) {
                if ((real.number != one.number) || now[one.number & 3].known) {
                    continue;
                }
                VR::Marker& m = now[one.number & 3];
                m = { true, true };
                for (const XrVector3f& c : real.at) {
                    m.at = { m.at.x + c.x / 4.0f, m.at.y + c.y / 4.0f, m.at.z + c.z / 4.0f };
                }
                m.turn = atan2f(-(real.at[1].z - real.at[0].z), real.at[1].x - real.at[0].x);
                isNew = true;
            }
        }
        if (isNew) {
            Know(room, now);
        }
#endif
    }

    // How it goes, for the log
    void Count(const Event& event, bool known) {
        looks++;
        unknown += !known;
        milliseconds += event.milliseconds;
        with += !event.markers.empty();
        for (const Sight& one : event.markers) {
            each[one.number & 3]++;
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - toldAt < std::chrono::seconds(10)) {
            return;
        }
        VR_LOG_INFO("Eyes: %d looks, %d with markers (1: %d, 2: %d, 3: %d, 4: %d), %.0f ms each, pictures %.0f ms old; %d "
                    "without the head's place; headset and own memory apart %.1f mm, %.2f degrees at most, %d times too far, "
                    "%d times unanswered",
                    looks, with, each[0], each[1], each[2], each[3], milliseconds / looks, age, unknown, apart * 1000.0f,
                    turnedApart * 180.0f / kPi, disagreed, unanswered);
        toldAt = now;
        looks = with = unknown = disagreed = unanswered = 0;
        each = {};
        milliseconds = apart = turnedApart = 0.0f;
    }

#ifndef __ANDROID__
    // What the Quest 3's left camera would see now, by Android's own description of it
    void Imitate(XrSpace stage, XrTime shown) {
        static const char* sFile = getenv("TEST_EYES");
        if ((sFile == nullptr) || (state != State::On)) {
            return;
        }
        if (table.empty()) {
            std::ifstream in(sFile);
            std::string line;
            while (std::getline(in, line)) {
                std::istringstream numbers(line);
                Corners one;
                numbers >> one.number;
                for (XrVector3f& c : one.at) {
                    numbers >> c.x >> c.y >> c.z;
                }
                if (numbers) {
                    table.push_back(one);
                }
            }
            VR_LOG_INFO("Eyes: %d markers on the imitated table", (int)table.size());
        }
        if (!late.empty() && (shown - late.front().time > 160000000)) {
            Event event = std::move(late.front());
            late.pop_front();
            Saw(event.time, event.lens, std::move(event.markers), event.milliseconds);
        }
        const XrDuration pause = (wish == Wish::Often) ? 200000000 : 2000000000;
        if ((shown < next) || table.empty()) {
            return;
        }
        next = shown + pause;
        Event event;
        event.time = shown - 90000000; // (taken a moment ago)
        event.lens = { 1168.32043457f, 863.76361084f, 866.59600830f, 1728.0f, 1728.0f,
                       { -0.03266336f, -0.01783099f, -0.06340159f },
                       { -0.99538767f, -0.00390300f, -0.00194310f, 0.09583531f } };
        event.milliseconds = 70.0f;
        Picture(event.time);
        XrPosef at;
        if (!Locate(stage, event.time, at)) {
            return;
        }
        const Lens& lens = event.lens;
        for (const Corners& one : table) {
            Sight marker = { one.number };
            bool inside = true;
            double height = 1e9;
            for (int i = 0; i < 4; i++) {
                const XrVector3f onHead = Rotate(Conjugate(at.orientation), Minus(one.at[i], at.position));
                const XrVector3f seen = Rotate(lens.turn, Minus(onHead, lens.place));
                const double u = lens.middleX + lens.focal * seen.x / seen.z, v = lens.middleY + lens.focal * seen.y / seen.z;
                inside &= (seen.z > 0.1f) && (u > 2) && (v > 2) && (u < lens.width - 2) && (v < lens.height - 2);
                marker.corners[2 * i] = u;
                marker.corners[2 * i + 1] = v;
            }
            const double* c = marker.corners;
            for (int i = 0; i < 4; i++) {
                const int j = (i + 1) % 4;
                height = (std::min)(height, hypot(c[2 * i] - c[2 * j], c[2 * i + 1] - c[2 * j + 1]));
            }
            const double area = (c[4] - c[0]) * (c[7] - c[3]) - (c[5] - c[1]) * (c[6] - c[2]); // (from above: more than 0)
            if (inside && (area > 0) && (height > 13)) {
                marker.size = height;
                marker.fits = 0.97;
                event.markers.push_back(marker);
            }
        }
        late.push_back(std::move(event));
    }

    struct Corners {
        int number = 0;
        XrVector3f at[4] = {};
    };
    std::vector<Corners> table;
    std::deque<Event> late;
    XrTime next = 0;
#else
    XrResult(XRAPI_PTR* convert)(XrInstance, const timespec*, XrTime*) = nullptr; // XR_KHR_convert_timespec_time
#endif

    XrInstance instance = XR_NULL_HANDLE;
    XrSpace head = XR_NULL_HANDLE;
    Wish wish = Wish::Nothing;
    bool quiet = false;
    std::atomic<State> state{ State::Off };

    mutable std::mutex mutex;
    std::deque<Event> events;
    VR::Markers known, lastNews;
    int news = 0;

    std::deque<Where> ways;   // of the last second
    std::deque<Where> places; // of the last pictures
    int room = 0;
    int looks = 0, with = 0, unknown = 0, disagreed = 0, unanswered = 0;
    std::array<int, 4> each = {};
    float milliseconds = 0.0f, age = 0.0f, apart = 0.0f, turnedApart = 0.0f;
    std::chrono::steady_clock::time_point toldAt = std::chrono::steady_clock::now();
};

Eyes sEyes;

} // namespace
} // namespace VR

#ifdef __ANDROID__
extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_Eyes_nativeState(JNIEnv*, jclass, jint state) {
    VR::sEyes.Is(state);
}

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_Eyes_nativeNote(JNIEnv* env, jclass, jstring text) {
    const char* chars = env->GetStringUTFChars(text, nullptr);
    if (chars != nullptr) {
        VR_LOG_INFO("Eyes: %s", chars);
        env->ReleaseStringUTFChars(text, chars);
    }
}

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_Eyes_nativePicture(JNIEnv*, jclass, jlong time) {
    VR::sEyes.Picture(time);
}

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_Eyes_nativeSaw(JNIEnv* env, jclass, jlong time,
                                                                                jfloatArray lens, jintArray numbers,
                                                                                jdoubleArray corners, jdoubleArray sizes,
                                                                                jdoubleArray fits, jfloat milliseconds) {
    const jsize count = env->GetArrayLength(numbers);
    if ((env->GetArrayLength(lens) < 12) || (env->GetArrayLength(corners) < 8 * count) ||
        (env->GetArrayLength(sizes) < count) || (env->GetArrayLength(fits) < count)) {
        return;
    }
    jfloat l[12];
    env->GetFloatArrayRegion(lens, 0, 12, l);
    std::vector<VR::Eyes::Sight> markers(count);
    for (jsize i = 0; i < count; i++) {
        jint number = 0;
        env->GetIntArrayRegion(numbers, i, 1, &number);
        markers[i].number = number;
        env->GetDoubleArrayRegion(corners, 8 * i, 8, markers[i].corners);
        env->GetDoubleArrayRegion(sizes, i, 1, &markers[i].size);
        env->GetDoubleArrayRegion(fits, i, 1, &markers[i].fits);
    }
    VR::sEyes.Saw(time, { l[0], l[1], l[2], l[3], l[4], { l[5], l[6], l[7] }, { l[8], l[9], l[10], l[11] } },
                  std::move(markers), milliseconds);
}

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_Eyes_nativeMarkers(JNIEnv* env, jclass, jint room,
                                                                                    jfloatArray all) {
    jfloat m[6 * VR::kMarkers + 1] = {};
    if (env->GetArrayLength(all) < 6 * VR::kMarkers + 1) {
        return;
    }
    env->GetFloatArrayRegion(all, 0, 6 * VR::kMarkers + 1, m);
    VR::Markers markers;
    for (int i = 0; i < VR::kMarkers; i++) {
        const jfloat* const one = &m[6 * i];
        markers[i] = { one[0] > 0.0f, one[0] > 1.0f, { one[1], one[2], one[3] }, one[4] };
    }
    VR::sEyes.Know(room, markers, m[6 * VR::kMarkers] > 0.0f);
}
#endif
