#ifdef HANDHELD
#include "ArCamera.h"

#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <SDL2/SDL.h>
#include <jni.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <mutex>

namespace ArCamera {
namespace {

using Clock = std::chrono::steady_clock;

// The app's thread tells these
std::atomic<int> sState{ (int)Is::Off };
std::mutex sWordsLock;
std::string sWords;

Look sLook;
float sCorners[6] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f }; // the screen's upper left, upper right and lower left one in the picture

// ---- The app's part (ArCamera.java, by way of MobileActivity.java) ------------------------------------------------------

// What it's asked for with each picture, and what it answers
enum Asked { kFind = 1, kTake = 2, kMeasure = 4, kLevel = 8, kMarks = 16 };
enum Told {
    kPicture = 1, kTracked = 2, kSurface = 4, kPlaced = 8, kGone = 16, kDark = 32, kFast = 64, kBare = 128, kTaken = 256, kNew = 512,
    kRough = 1024, kExact = 2048, kMarked = 4096
};
// ... with these numbers: the eye's place (3) and turn (4), the tangents of the picture's edges (left, right, up, down), the corners (6),
// the place that was taken (3) and its turn (4), the point on the surface (3), and the measured heights, the rough one and the exact one. The
// next twelve are the game's: the two points that it asks about (6), and between which heights (2). And around which point it wants to know
// the table's height (x and z), and between which heights that can be.
// Then the four markers: whether each is known (2: well), its place (3) and its turn, and how long ago one of them was seen
constexpr int kAsked = 29, kWants = 12, kMarkersAt = kAsked + kWants, kAgo = kMarkersAt + 5 * VR::kMarkers, kNumbers = kAgo + 1;

struct App {
    JNIEnv* env = nullptr;
    jobject activity = nullptr;
    jmethodID want = nullptr, look = nullptr;
    jfloatArray numbers = nullptr;
};

// (for the game's own thread, which calls all this)
const App& TheApp() {
    static const App app = [] {
        App a;
        a.env = (JNIEnv*)SDL_AndroidGetJNIEnv();
        jobject local = (jobject)SDL_AndroidGetActivity();
        if ((a.env == nullptr) || (local == nullptr)) {
            return a;
        }
        a.activity = a.env->NewGlobalRef(local); // (as long as the app runs)
        jclass kind = a.env->GetObjectClass(local);
        a.want = a.env->GetMethodID(kind, "arWant", "(ZZ)V");
        a.look = a.env->GetMethodID(kind, "arLook", "(IIII[F)I");
        jfloatArray numbers = a.env->NewFloatArray(kNumbers);
        a.numbers = (jfloatArray)a.env->NewGlobalRef(numbers);
        a.env->DeleteLocalRef(numbers);
        a.env->DeleteLocalRef(kind);
        a.env->DeleteLocalRef(local);
        return a;
    }();
    return app;
}

GLuint sTexture = 0; // the camera's picture
int sPictures = 0;    // so many new ones since the log told about it

void AskApp(int width, int height, const Ask& ask) {
    const App& app = TheApp();
    if (app.look == nullptr) {
        return;
    }
    if (sTexture == 0) {
        GLint bound = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_EXTERNAL_OES, &bound);
        glGenTextures(1, &sTexture);
        glBindTexture(GL_TEXTURE_EXTERNAL_OES, sTexture);
        glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_EXTERNAL_OES, bound);
    }
    const float wants[kWants] = { ask.from.x, ask.from.y, ask.from.z, ask.to.x,     ask.to.y,     ask.to.z,
                                             ask.lowest, ask.highest, ask.around.x, ask.around.z, ask.low, ask.high };
    app.env->SetFloatArrayRegion(app.numbers, kAsked, kWants, wants);
    const int asked = (ask.find ? kFind : 0) | (ask.take ? kTake : 0) | (ask.measure ? kMeasure : 0) | (ask.level ? kLevel : 0) |
                      (ask.marks ? kMarks : 0);
    const int told = app.env->CallIntMethod(app.activity, app.look, (jint)sTexture, (jint)width, (jint)height, (jint)asked, app.numbers);
    if (app.env->ExceptionCheck()) {
        app.env->ExceptionClear();
        return;
    }
    if (told < 0) {
        return; // (it's just being started or stopped: all stays as it was)
    }
    float n[kNumbers];
    app.env->GetFloatArrayRegion(app.numbers, 0, kNumbers, n);
    sLook.picture = (told & kPicture) != 0;
    sLook.tracked = (told & kTracked) != 0;
    sLook.trouble = (told & kDark) ? Trouble::Dark : (told & kFast) ? Trouble::Fast : (told & kBare) ? Trouble::Bare : Trouble::None;
    sLook.surface = (told & kSurface) != 0;
    sLook.placed = (told & kPlaced) != 0;
    sLook.gone = (told & kGone) != 0;
    sLook.taken = (told & kTaken) != 0;
    sPictures += (told & kNew) != 0;
    if (sLook.tracked) {
        sLook.eye = { { n[3], n[4], n[5], n[6] }, { n[0], n[1], n[2] } };
        sLook.fov = { atanf(n[7]), atanf(n[8]), atanf(n[9]), atanf(n[10]) };
    }
    if (sLook.picture) {
        memcpy(sCorners, &n[11], sizeof(sCorners));
    }
    if (sLook.placed || sLook.taken) {
        sLook.place = { { n[20], n[21], n[22], n[23] }, { n[17], n[18], n[19] } };
    }
    if (sLook.surface) {
        sLook.at = { n[24], n[25], n[26] };
    }
    sLook.rough = (told & kRough) != 0;
    if (sLook.rough) {
        sLook.height = n[27];
    }
    sLook.exact = (told & kExact) != 0;
    if (sLook.exact) {
        sLook.level = n[28];
    }
    sLook.marked = (told & kMarked) != 0;
    for (int i = 0; sLook.marked && (i < VR::kMarkers); i++) {
        const float* const m = &n[kMarkersAt + 5 * i];
        sLook.markers[i] = { m[0] > 0.0f, m[0] > 1.0f, { m[1], m[2], m[3] }, m[4] };
    }
    sLook.ago = sLook.marked ? n[kAgo] : 0.0f;
}

// ---- A made-up room, for tests: a table with a pattern of 10 cm squares, and the device moves around in front of it ------------

constexpr float kTableHeight = 0.72f, kTableLeft = -0.7f, kTableRight = 0.9f, kTableNear = -0.3f, kTableFar = -1.8f; // (meters)
Clock::time_point sMadeUpSince;
XrPosef sReally = { { 0.0f, 0.0f, 0.0f, 1.0f }, {} }; // where the device is in there. Its own idea of that can be off
// Where the markers lie: x, z, and how far they are turned
constexpr float kMade[VR::kMarkers][3] = { { -0.24f, -1.02f, 0.2f }, { 0.43f, -1.05f, -0.1f }, { -0.22f, -0.55f, 0.05f }, { 0.45f, -0.52f, -0.25f } };

void MakeUp(int width, int height, const Ask& ask) {
    const char* const how = getenv("STARSHIP_COOP_TEST_TABLE");
    const bool flies = strcmp(how, "fly") == 0, measures = strcmp(how, "rough") == 0, marks = strcmp(how, "marks") == 0;
    const bool drifts = marks || (strcmp(how, "drift") == 0);
    const float t = std::chrono::duration<float>(Clock::now() - sMadeUpSince).count();
    const XrVector3f middle = { 0.1f, kTableHeight, -0.8f };
    // (in somebody's hand it looks somewhere else now and then, or doesn't know where it is)
    const float in30 = (flies || drifts) ? 0.0f : fmodf(t, 30.0f);
    const bool aside = (in30 > 17.0f) && (in30 < 21.0f);
    sLook.picture = true;
    sLook.tracked = (t > 1.0f) && !((in30 > 25.0f) && (in30 < 27.0f));
    sLook.trouble = sLook.tracked ? Trouble::None : Trouble::Fast;
    // (as it was with a real one: at first it's held low)
    const float low = flies ? 0.0f : 0.2f * std::clamp(1.0f - (t - 1.0f) / 3.0f, 0.0f, 1.0f);
    const float turn = 0.35f * sinf(t * 0.31f), away = 0.52f + 0.08f * sinf(t * 0.23f), up = 0.42f + 0.07f * sinf(t * 0.4f) - low;
    const XrVector3f eye = { middle.x + away * sinf(turn), middle.y + up, middle.z + away * cosf(turn) };
    const float down = atan2f(up, away + 0.12f), nod = (aside ? 0.6f : -down) * 0.5f; // (it looks a bit beyond the middle)
    sLook.eye = { VR::Multiply(VR::Turned(turn), { sinf(nod), 0.0f, 0.0f, cosf(nod) }), eye };
    // (and on a dark table its idea of its own height drifts, and also that of its place and turn. After a while the service notices)
    const float late = !drifts || (t > 46.0f) ? 0.0f : std::clamp((t - 14.0f) / 9.0f, 0.0f, 1.0f);
    const XrVector3f off = { marks ? -0.06f * late : 0.0f, 0.09f * late, marks ? 0.04f * late : 0.0f };
    const float offTurn = marks ? 0.05f * late : 0.0f;
    const auto believed = [&](const XrVector3f& p) {
        const XrVector3f d = VR::Rotate(VR::Turned(offTurn), VR::Minus(p, middle));
        return XrVector3f{ middle.x + d.x + off.x, middle.y + d.y + off.y, middle.z + d.z + off.z };
    };
    sReally = sLook.eye;
    sLook.eye = { VR::Multiply(VR::Turned(offTurn), sReally.orientation), believed(sReally.position) };
    const float across = 0.62f, high = across * height / width; // (as a Galaxy Tab S7's)
    sLook.fov = { -atanf(across), atanf(across), atanf(high), -atanf(high) };
    // It takes a while until it knows the table, as with a real one without any pattern. The floor below it knows soon
    const bool known = sLook.tracked && (t > ((flies || drifts) ? 2.0f : measures ? 14.0f : 11.0f));
    sLook.surface = false;
    for (const float height : { kTableHeight, 0.0f }) {
        const bool table = height > 0.0f;
        const float way = (height - ask.from.y) / (ask.to.y - ask.from.y);
        const XrVector3f at = { ask.from.x + (ask.to.x - ask.from.x) * way, height, ask.from.z + (ask.to.z - ask.from.z) * way };
        const bool on = !table || ((at.x > kTableLeft) && (at.x < kTableRight) && (at.z < kTableNear) && (at.z > kTableFar));
        if (!sLook.surface && (ask.find || ask.take) && (table ? known : (t > 1.8f)) && (way > 0.0f) && on && (height >= ask.lowest) &&
            (height <= ask.highest)) {
            sLook.surface = true;
            sLook.at = at;
        }
    }
    sLook.rough = ask.measure && measures && sLook.tracked && (t > 6.0f);
    sLook.height = kTableHeight + 0.012f;
    // What it measures is as far below the device as it really is
    sLook.level = kTableHeight + off.y + 0.003f * sinf(t * 9.0f);
    sLook.exact = ask.level && sLook.tracked && (t > (drifts ? 4.0f : 9.0f)) && (measures || (drifts && !marks)) && (sLook.level > ask.low) &&
                  (sLook.level < ask.high) && (ask.around.x > kTableLeft) && (ask.around.x < kTableRight) && (ask.around.z < kTableNear) &&
                  (ask.around.z > kTableFar);
    sLook.marked = ask.marks && marks && sLook.tracked && (t > 3.0f);
    for (int i = 0; i < VR::kMarkers; i++) {
        sLook.markers[i] = { true, t > 6.0f, believed({ kMade[i][0], kTableHeight, kMade[i][1] }), kMade[i][2] + offTurn };
    }
    static bool sTaken = false;
    sLook.taken = ask.take && sLook.tracked;
    if (sLook.taken) {
        sTaken = true;
        sLook.place = { VR::Turned(sLook.surface ? 0.7f : -0.4f), sLook.surface ? sLook.at : ask.to }; // (the service turns its places as it likes)
    }
    sLook.placed = sTaken && sLook.tracked;
    sPictures++;
}

// For whoever reads the log afterwards
void Tell(Clock::duration took) {
    static Clock::time_point sSince = Clock::now();
    static Clock::duration sTook{};
    static int sGames = 0, sTracked = 0;
    sGames++;
    sTracked += sLook.tracked;
    sTook += took;
    const float seconds = std::chrono::duration<float>(Clock::now() - sSince).count();
    if (seconds < 10.0f) {
        return;
    }
    if (seconds < 12.0f) {
        SPDLOG_INFO("[ar] {:.1f} pictures a second from the camera, {:.1f} of the game; it knew where it is in {:.0f}% of them; {:.1f} ms each",
                    sPictures / seconds, sGames / seconds, 100.0f * sTracked / sGames, 1000.0f * std::chrono::duration<float>(sTook).count() / sGames);
    }
    sSince = Clock::now();
    sTook = {};
    sPictures = sGames = sTracked = 0;
}

// ---- The camera's picture and the game's, in one ----------------------------------------------------------------------------

constexpr const char* kVertices = R"(#version 300 es
out vec2 vPlace;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vPlace = vec2(p.x, 1.0 - p.y); // (from the upper left corner)
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";
constexpr const char* kCamera = R"(#version 300 es
#extension GL_OES_EGL_image_external_essl3 : require
precision highp float;
uniform samplerExternalOES uCamera;
uniform vec2 uCorners[3];
vec3 room(vec2 at) {
    return texture(uCamera, uCorners[0] + (uCorners[1] - uCorners[0]) * at.x + (uCorners[2] - uCorners[0]) * at.y).rgb;
}
)";
constexpr const char* kMadeUp = R"(#version 300 es
precision highp float;
uniform vec3 uEye;
uniform mat3 uTurn;
uniform vec4 uEdges;
uniform vec4 uTable;
uniform float uHeight;
uniform vec3 uMarkers[4];
uniform float uMarks;
vec3 squares(vec2 p, vec3 a, vec3 b) {
    vec2 c = floor(p);
    return mix(a, b, mod(c.x + c.y, 2.0));
}
vec3 room(vec2 at) {
    vec3 d = uTurn * vec3(mix(uEdges.x, uEdges.y, at.x), mix(uEdges.z, uEdges.w, at.y), -1.0);
    vec3 table = uEye + d * ((uHeight - uEye.y) / d.y), ground = uEye - d * (uEye.y / d.y);
    if ((d.y < 0.0) && (table.x > uTable.x) && (table.x < uTable.y) && (table.z < uTable.z) && (table.z > uTable.w)) {
        for (int i = 0; i < 4; i++) { // (white sheets with a black square, and a white dot in its upper left corner)
            vec2 b = table.xz - uMarkers[i].xy, c = vec2(cos(uMarkers[i].z), sin(uMarkers[i].z));
            vec2 p = vec2(b.x * c.x - b.y * c.y, b.x * c.y + b.y * c.x), a = abs(p);
            if ((uMarks > 0.0) && (max(a.x, a.y) < 0.07)) {
                return ((max(a.x, a.y) < 0.052) && (distance(p, vec2(-0.025)) > 0.014)) ? vec3(0.05) : vec3(0.95);
            }
        }
        return squares(table.xz * 10.0, vec3(0.42, 0.27, 0.16), vec3(0.50, 0.33, 0.20));
    }
    if ((d.y < 0.0) && (ground.z > -4.0)) {
        return squares(ground.xz * 2.0, vec3(0.62, 0.60, 0.56), vec3(0.70, 0.68, 0.64));
    }
    return vec3(0.80, 0.79, 0.74) - 0.1 * d.y;
}
)";
constexpr const char* kBoth = R"(
uniform sampler2D uGame;
uniform float uShare;
in vec2 vPlace;
out vec4 fragColor;
void main() {
    vec4 game = texture(uGame, vPlace) * uShare; // (the interpreter draws its frames upside down)
    fragColor = vec4(room(vPlace) * (1.0 - game.a) + game.rgb, 1.0);
}
)";

struct Program {
    GLuint name = 0, nothing = 0;
    GLint corners, eye, turn, edges, table, height, markers, marks, share;
};

const Program& TheProgram() {
    static const Program program = [] {
        Program p;
        p.name = glCreateProgram();
        const char* pixels[] = { MadeUp() ? kMadeUp : kCamera, kBoth };
        for (GLenum kind : { GL_VERTEX_SHADER, GL_FRAGMENT_SHADER }) {
            const GLuint shader = glCreateShader(kind);
            (kind == GL_VERTEX_SHADER) ? glShaderSource(shader, 1, &kVertices, nullptr) : glShaderSource(shader, 2, pixels, nullptr);
            glCompileShader(shader);
            glAttachShader(p.name, shader);
            glDeleteShader(shader); // (with the program)
        }
        glLinkProgram(p.name);
        GLint ok = 0;
        glGetProgramiv(p.name, GL_LINK_STATUS, &ok);
        if (!ok) {
            char text[600] = {};
            glGetProgramInfoLog(p.name, sizeof(text), nullptr, text);
            SPDLOG_ERROR("[ar] shader: {}", text);
        }
        const auto find = [&](const char* name) { return glGetUniformLocation(p.name, name); };
        glUseProgram(p.name);
        glUniform1i(find("uGame"), 0);
        glUniform1i(find("uCamera"), 1);
        p.corners = find("uCorners");
        p.eye = find("uEye");
        p.turn = find("uTurn");
        p.edges = find("uEdges");
        p.table = find("uTable");
        p.height = find("uHeight");
        p.markers = find("uMarkers");
        p.marks = find("uMarks");
        p.share = find("uShare");
        glGenVertexArrays(1, &p.nothing);
        return p;
    }();
    return program;
}

} // namespace

bool MadeUp() {
    static const bool sMadeUp = getenv("STARSHIP_COOP_TEST_TABLE") != nullptr;
    return sMadeUp;
}

void Want(bool on, bool byHand) {
    if (MadeUp()) {
        sMadeUpSince = Clock::now();
        sState = (int)(on ? Is::Running : Is::Off);
        return;
    }
    const App& app = TheApp();
    if (app.want == nullptr) {
        return;
    }
    sState = (int)(on ? Is::Starting : Is::Off);
    app.env->CallVoidMethod(app.activity, app.want, (jboolean)on, (jboolean)byHand);
    if (app.env->ExceptionCheck()) {
        app.env->ExceptionClear();
    }
}

Is State() {
    return (Is)sState.load();
}

std::string Words() {
    std::lock_guard lock(sWordsLock);
    return sWords;
}

const Look& Next(int width, int height, const Ask& ask) {
    sLook.taken = false;
    if (State() != Is::Running) {
        sLook.tracked = sLook.surface = sLook.rough = sLook.exact = sLook.marked = sLook.placed = sLook.gone = false; // (the last picture stays)
        return sLook;
    }
    const auto began = Clock::now();
    if (MadeUp()) {
        MakeUp(width, height, ask);
    } else {
        AskApp(width, height, ask);
    }
    Tell(Clock::now() - began);
    return sLook;
}

void Show(uint32_t game, float share, int width, int height) {
    // The renderer relies on its settings
    GLint program, vertices, active, textures[2], camera, viewport[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertices);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glGetIntegerv(GL_VIEWPORT, viewport);
    constexpr GLenum kOff[] = { GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_STENCIL_TEST };
    GLboolean on[std::size(kOff)];
    for (size_t i = 0; i < std::size(kOff); i++) {
        on[i] = glIsEnabled(kOff[i]);
        glDisable(kOff[i]);
    }
    glActiveTexture(GL_TEXTURE1);
    glGetIntegerv(GL_TEXTURE_BINDING_EXTERNAL_OES, &camera);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &textures[1]);

    const Program& p = TheProgram();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glUseProgram(p.name);
    glUniform1f(p.share, (game != 0) ? share : 0.0f);
    if (MadeUp()) {
        float r[3][3];
        VR::QuatToRows(sReally.orientation, r);
        glUniform3f(p.eye, sReally.position.x, sReally.position.y, sReally.position.z);
        glUniform3fv(p.markers, VR::kMarkers, &kMade[0][0]);
        glUniform1f(p.marks, strcmp(getenv("STARSHIP_COOP_TEST_TABLE"), "marks") == 0 ? 1.0f : 0.0f);
        glUniformMatrix3fv(p.turn, 1, GL_TRUE, &r[0][0]);
        glUniform4f(p.edges, tanf(sLook.fov.angleLeft), tanf(sLook.fov.angleRight), tanf(sLook.fov.angleUp), tanf(sLook.fov.angleDown));
        glUniform4f(p.table, kTableLeft, kTableRight, kTableNear, kTableFar);
        glUniform1f(p.height, kTableHeight);
    } else {
        glUniform2fv(p.corners, 3, sCorners);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindTexture(GL_TEXTURE_EXTERNAL_OES, sTexture);
    }
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &textures[0]);
    glBindTexture(GL_TEXTURE_2D, game);
    glBindVertexArray(p.nothing);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindTexture(GL_TEXTURE_2D, textures[0]);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, camera);
    glBindTexture(GL_TEXTURE_2D, textures[1]);
    glActiveTexture(active);
    for (size_t i = 0; i < std::size(kOff); i++) {
        if (on[i]) {
            glEnable(kOff[i]);
        }
    }
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glBindVertexArray(vertices);
    glUseProgram(program);
}

} // namespace ArCamera

// ---- Called by the app (MobileActivity.java), in Android's own thread --------------------------------------------------

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_mobile_MobileActivity_nativeAr(JNIEnv* env, jclass, jint state,
                                                                                                  jstring text) {
    if (const char* words = env->GetStringUTFChars(text, nullptr)) {
        {
            std::lock_guard lock(ArCamera::sWordsLock);
            ArCamera::sWords = words;
        }
        env->ReleaseStringUTFChars(text, words);
    }
    ArCamera::sState = state;
}

#endif
