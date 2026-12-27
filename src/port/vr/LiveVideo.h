#pragma once

// @ar: Turns the live view's pictures (VRLive.h) into a video for the tablet, with the headset's own video encoder. A video
// has no transparency, so each of its pictures is twice as wide: the colors at the left, and how much they cover at the
// right. It works beside the game, in a thread and an OpenGL context of its own that share the picture with the game's.
// The PC build that imitates the headset has no such encoder: there the pictures are only packed.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <utility>
#include <vector>

#ifdef __ANDROID__
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <android/native_window.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#else
#include <zlib.h>
#endif

namespace VR {

class LiveVideo {
  public:
    enum class Kind { Setup, Picture, KeyPicture };
    // data: for Setup what the decoder has to know first, else a picture (H.264). time: the picture's, as it was given
    using Taker = std::function<void(Kind kind, const uint8_t* data, size_t size, int64_t time)>;

    ~LiveVideo() {
        Stop();
    }

    // The encoder has stopped working (Android may take it away while the headset is off): it needs a new Start
    bool Failed() const {
        return failed;
    }
    // It never gave a picture: the next one may divide the data between the pictures as it likes
    void AsItLikes() {
        asItLikes = true;
    }

#ifdef __ANDROID__

    // To be called with the game's OpenGL context, as Picture and Stop. wholeEvery: so many seconds after the last picture that's
    // complete in itself there's another one, also without KeyPicture. problem: what didn't work
    bool Start(int newWidth, int newHeight, int perSecond, int bitsPerSecond, int wholeEvery, Taker newTaker,
               const char** problem) {
        Stop();
        width = newWidth;
        height = newHeight;
        taker = std::move(newTaker);
        failed = false;

        display = eglGetCurrentDisplay();
        const EGLContext shared = eglGetCurrentContext();
        const EGLint wanted[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8,
                                  EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_RECORDABLE_ANDROID, EGL_TRUE, EGL_NONE };
        EGLConfig config = nullptr;
        EGLint count = 0;
        if (!eglChooseConfig(display, wanted, &config, 1, &count) || (count < 1)) {
            *problem = "no OpenGL surface for a video";
            return false;
        }
        const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
        context = eglCreateContext(display, config, shared, version);
        if (context == EGL_NO_CONTEXT) {
            *problem = "no second OpenGL context";
            return false;
        }

        // (with about the same amount of data for each picture, so that none takes much longer than the others. If there's no
        // encoder that can do that, as it likes)
        if ((asItLikes || !Open(perSecond, bitsPerSecond, wholeEvery, true)) &&
            !Open(perSecond, bitsPerSecond, wholeEvery, false)) {
            *problem = "no video encoder takes this size";
            Stop();
            return false;
        }
        surface = eglCreateWindowSurface(display, config, window, nullptr);
        if (surface == EGL_NO_SURFACE) {
            *problem = "no surface at the video encoder";
            Stop();
            return false;
        }

        GLint bound = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound); // (the interpreter counts on its textures staying bound)
        glGenFramebuffers(1, &readFbo);
        for (Slot& slot : slots) {
            glGenTextures(1, &slot.texture);
            glBindTexture(GL_TEXTURE_2D, slot.texture);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, width, height);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glGenFramebuffers(1, &slot.fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, slot.fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, slot.texture, 0);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
        stop = wantsKey = false;
        wantsBits = bitsPerSecond;
        worker = std::thread([this, bitsPerSecond] { Work(bitsPerSecond); });
        return true;
    }

    // The next picture: a texture of the size above, with colors that are multiplied with the alpha, its lowest row last
    // (as the interpreter draws them). share: how much of it is there, while it fades in or out. False: the encoder is still
    // busy with the ones before, and this one is left out
    bool Picture(uint32_t texture, float share, int64_t time) {
        Slot* free = nullptr;
        for (Slot& slot : slots) {
            if (slot.state == Slot::Free) {
                free = &slot;
                break;
            }
        }
        if ((free == nullptr) || !worker.joinable()) {
            return false;
        }
        if (free->fence != nullptr) { // (the encoder's thread has read it: the chip may still be at it)
            glWaitSync(free->fence, 0, GL_TIMEOUT_IGNORED);
            glDeleteSync(free->fence);
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, free->fbo);
        const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        glDisable(GL_SCISSOR_TEST);
        glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        if (scissor) {
            glEnable(GL_SCISSOR_TEST);
        }
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        free->fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        free->time = time;
        free->share = share;
        glFlush();
        {
            std::lock_guard<std::mutex> lock(mutex);
            free->state = Slot::Full;
            order.push_back(free);
        }
        news.notify_one();
        return true;
    }

    // The next picture has to be complete in itself: whoever watches has just begun, or has lost their way
    void KeyPicture() {
        wantsKey = true;
    }

    // From now on so much data a second
    void SetBits(int bitsPerSecond) {
        wantsBits = bitsPerSecond;
    }

    void Stop() {
        if (worker.joinable()) {
            stop = true;
            news.notify_all();
            worker.join();
            for (Slot& slot : slots) {
                if (slot.fence != nullptr) {
                    glDeleteSync(slot.fence);
                }
                glDeleteFramebuffers(1, &slot.fbo);
                glDeleteTextures(1, &slot.texture);
                slot = {};
            }
            glDeleteFramebuffers(1, &readFbo);
            readFbo = 0;
        }
        order.clear();
        if (surface != EGL_NO_SURFACE) {
            eglDestroySurface(display, surface);
            surface = EGL_NO_SURFACE;
        }
        Close();
        if (context != EGL_NO_CONTEXT) {
            eglDestroyContext(display, context);
            context = EGL_NO_CONTEXT;
        }
    }

  private:
    // The encoder, and the window that it takes its pictures from. evenly: about the same amount of data for each of them
    bool Open(int perSecond, int bitsPerSecond, int wholeEvery, bool evenly) {
        codec = AMediaCodec_createEncoderByType("video/avc");
        if (codec == nullptr) {
            return false;
        }
        AMediaFormat* format = AMediaFormat_new();
        AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, "video/avc");
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_WIDTH, width * 2);
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_HEIGHT, height);
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_COLOR_FORMAT, 0x7F000789); // (from a surface)
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_BIT_RATE, bitsPerSecond);
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_FRAME_RATE, perSecond);
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, wholeEvery);
        if (evenly) {
            AMediaFormat_setInt32(format, "bitrate-mode", 2);
        }
        // Quickly: at once, and each picture only from those before it
        AMediaFormat_setInt32(format, "priority", 0);
        AMediaFormat_setInt32(format, "latency", 1);
        AMediaFormat_setInt32(format, "max-bframes", 0);
        // BT.709, not all of the range: said here, so that the tablet reads it the same way
        AMediaFormat_setInt32(format, "color-standard", 1);
        AMediaFormat_setInt32(format, "color-range", 2);
        AMediaFormat_setInt32(format, "color-transfer", 3);
        media_status_t result = AMediaCodec_configure(codec, format, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
        AMediaFormat_delete(format);
        if (result == AMEDIA_OK) {
            result = AMediaCodec_createInputSurface(codec, &window);
        }
        if (result == AMEDIA_OK) {
            result = AMediaCodec_start(codec);
        }
        if (result != AMEDIA_OK) {
            Close();
        }
        return result == AMEDIA_OK;
    }
    void Close() {
        if (codec != nullptr) {
            AMediaCodec_stop(codec);
            AMediaCodec_delete(codec);
            codec = nullptr;
        }
        if (window != nullptr) {
            ANativeWindow_release(window);
            window = nullptr;
        }
    }

    struct Slot {
        enum State { Free, Full };
        std::atomic<int> state{ Free };
        GLuint texture = 0, fbo = 0;
        GLsync fence = nullptr;
        int64_t time = 0;
        float share = 1.0f;
        Slot& operator=(const Slot& other) {
            state = other.state.load();
            texture = other.texture;
            fbo = other.fbo;
            fence = other.fence;
            time = other.time;
            share = other.share;
            return *this;
        }
        Slot() = default;
        Slot(const Slot& other) {
            *this = other;
        }
    };

    // Tells the encoder something while it works
    void Tell(const char* what, int value) {
        AMediaFormat* wish = AMediaFormat_new();
        AMediaFormat_setInt32(wish, what, value);
        AMediaCodec_setParameters(codec, wish);
        AMediaFormat_delete(wish);
    }

    // The encoder's thread
    void Work(int bits) {
        const auto stamp =
            (PFNEGLPRESENTATIONTIMEANDROIDPROC)eglGetProcAddress("eglPresentationTimeANDROID");
        if (!eglMakeCurrent(display, surface, surface, context)) {
            failed = true;
        }
        static const char* const kVertex = "#version 300 es\n"
                                           "out vec2 at;\n"
                                           "void main() {\n"
                                           "    vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
                                           "    at = corner;\n"
                                           "    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);\n"
                                           "}\n";
        // (the interpreter's pictures are upside down for OpenGL, and a video's first row is the upper one: once each)
        static const char* const kFragment = "#version 300 es\n"
                                             "precision highp float;\n"
                                             "uniform sampler2D picture;\n"
                                             "uniform float share;\n"
                                             "in vec2 at;\n"
                                             "out vec4 color;\n"
                                             "void main() {\n"
                                             "    bool cover = at.x >= 0.5;\n"
                                             "    vec4 c = texture(picture, vec2(fract(at.x * 2.0), 1.0 - at.y));\n"
                                             "    color = vec4((cover ? vec3(c.a) : c.rgb) * share, 1.0);\n"
                                             "}\n";
        const GLuint program = glCreateProgram();
        for (const auto& [kind, source] : { std::pair<GLenum, const char*>{ GL_VERTEX_SHADER, kVertex },
                                            std::pair<GLenum, const char*>{ GL_FRAGMENT_SHADER, kFragment } }) {
            const GLuint shader = glCreateShader(kind);
            glShaderSource(shader, 1, &source, nullptr);
            glCompileShader(shader);
            glAttachShader(program, shader);
            glDeleteShader(shader);
        }
        glLinkProgram(program);
        glUseProgram(program);
        const GLint shareAt = glGetUniformLocation(program, "share");
        GLuint vertices = 0;
        glGenVertexArrays(1, &vertices);
        glBindVertexArray(vertices);
        glViewport(0, 0, width * 2, height);

        while (!stop) {
            Slot* slot = nullptr;
            {
                std::unique_lock<std::mutex> lock(mutex);
                news.wait_for(lock, std::chrono::milliseconds(4), [this] { return stop || !order.empty(); });
                if (!order.empty()) {
                    slot = order.front();
                    order.pop_front();
                }
            }
            if (slot != nullptr) {
                glWaitSync(slot->fence, 0, GL_TIMEOUT_IGNORED);
                glDeleteSync(slot->fence);
                glBindTexture(GL_TEXTURE_2D, slot->texture);
                glUniform1f(shareAt, slot->share);
                glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                slot->fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
                if (stamp != nullptr) {
                    stamp(display, surface, slot->time);
                }
                if (wantsKey.exchange(false)) {
                    Tell("request-sync", 0);
                }
                if (const int wanted = wantsBits; wanted != bits) {
                    bits = wanted;
                    Tell("video-bitrate", bits);
                }
                if (!eglSwapBuffers(display, surface)) {
                    failed = true;
                }
                slot->state = Slot::Free;
            }
            HandOut();
        }
        glDeleteVertexArrays(1, &vertices);
        glDeleteProgram(program);
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }

    // What the encoder has finished
    void HandOut() {
        AMediaCodecBufferInfo info;
        for (;;) {
            const ssize_t index = AMediaCodec_dequeueOutputBuffer(codec, &info, 0);
            if ((index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) || (index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)) {
                continue;
            }
            if (index < 0) {
                failed = failed || (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER);
                return;
            }
            size_t size = 0;
            const uint8_t* data = AMediaCodec_getOutputBuffer(codec, index, &size);
            if ((data != nullptr) && (info.size > 0)) {
                const Kind kind = (info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG) ? Kind::Setup
                                  : (info.flags & 1)                                   ? Kind::KeyPicture
                                                                                       : Kind::Picture;
                taker(kind, data + info.offset, info.size, info.presentationTimeUs * 1000);
            }
            AMediaCodec_releaseOutputBuffer(codec, index, false);
        }
    }

    int width = 0, height = 0;
    Taker taker;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext context = EGL_NO_CONTEXT;
    EGLSurface surface = EGL_NO_SURFACE;
    ANativeWindow* window = nullptr;
    AMediaCodec* codec = nullptr;
    GLuint readFbo = 0;
    Slot slots[3];
    std::deque<Slot*> order;
    std::mutex mutex;
    std::condition_variable news;
    std::thread worker;
    std::atomic<bool> stop{ false }, wantsKey{ false };
    std::atomic<int> wantsBits{ 0 };

#else

    // The stand-in on a PC: the whole picture (RGBA, the top row first), packed with zlib
    // TEST_LIVE_WIDEST: it doesn't take wider ones, like an encoder that can't. TEST_LIVE_FAILS: after so many it fails, once.
    // TEST_LIVE_SIZES: not the picture, but as much data as an encoder would make of it
    bool Start(int newWidth, int newHeight, int newPerSecond, int bitsPerSecond, int, Taker newTaker, const char** problem) {
        const char* widest = getenv("TEST_LIVE_WIDEST");
        if ((widest != nullptr) && (newWidth > atoi(widest))) {
            *problem = "the video encoder doesn't take this size";
            return false;
        }
        width = newWidth;
        height = newHeight;
        taker = std::move(newTaker);
        failed = false;
        whole = true;
        perSecond = newPerSecond;
        bits = bitsPerSecond;
        const uint8_t none = 0;
        taker(Kind::Setup, &none, 0, 0);
        return true;
    }
    bool Pixels(std::vector<uint8_t>&& pixels, float share, int64_t time) {
        for (uint8_t& one : pixels) {
            one = (uint8_t)(one * share + 0.5f);
        }
        static int left = (getenv("TEST_LIVE_FAILS") != nullptr) ? atoi(getenv("TEST_LIVE_FAILS")) : -1;
        failed = failed || (left == 0);
        left -= (left >= 0);
        if (failed) {
            return false;
        }
        const Kind kind = std::exchange(whole, false) ? Kind::KeyPicture : Kind::Picture;
        if (getenv("TEST_LIVE_SIZES") != nullptr) {
            pixels.resize((size_t)bits / 8 / perSecond * ((kind == Kind::KeyPicture) ? 5 : 1));
            taker(kind, pixels.data(), pixels.size(), time);
            return true;
        }
        uLongf size = compressBound((uLong)pixels.size());
        std::vector<uint8_t> packed(size);
        if (compress2(packed.data(), &size, pixels.data(), (uLong)pixels.size(), 1) != Z_OK) {
            return false;
        }
        taker(kind, packed.data(), size, time);
        return true;
    }
    void KeyPicture() {
        whole = true;
    }
    void SetBits(int bitsPerSecond) {
        bits = bitsPerSecond;
    }
    void Stop() {
        taker = nullptr;
    }

  private:
    int width = 0, height = 0, perSecond = 30, bits = 0;
    bool whole = true;
    Taker taker;

#endif

    std::atomic<bool> failed{ false };
    bool asItLikes = false;
};

} // namespace VR
