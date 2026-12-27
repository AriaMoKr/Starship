#pragma once

// OpenGL ES for VRManager.cpp, which includes this on the Quest: OpenXR on the context SDL made for libultraship's
// renderer, after Starship-VR (SgtBilko76, RionRage edition). The PC has VRGraphicsD3D11.h instead, with the same
// functions. A PC can use this one too, with its own OpenGL, to try the Quest's drawing there (CMake: VR_OPENGL).

#ifdef __ANDROID__

#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <SDL2/SDL.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES

#else

#define NOMINMAX
#include <windows.h>
#include <GL/glew.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_OPENGL

#endif

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <iterator>
#include <vector>

#ifndef GL_FRAMEBUFFER_SRGB_EXT
#define GL_FRAMEBUFFER_SRGB_EXT 0x8DB9
#endif

namespace VR {
namespace {

bool XrCheck(XrResult result, const char* what);

// What the two kinds of OpenGL have different names for in OpenXR
#ifdef __ANDROID__
using GlImage = XrSwapchainImageOpenGLESKHR;
using GlBinding = XrGraphicsBindingOpenGLESAndroidKHR;
constexpr XrStructureType kGlImageType = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR;
constexpr XrStructureType kGlBindingType = XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR;
constexpr const char* kGlName = "OpenGL ES";
constexpr const char* kGlExtension = XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME;
#else
using GlImage = XrSwapchainImageOpenGLKHR;
using GlBinding = XrGraphicsBindingOpenGLWin32KHR;
constexpr XrStructureType kGlImageType = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
constexpr XrStructureType kGlBindingType = XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR;
constexpr const char* kGlName = "OpenGL";
constexpr const char* kGlExtension = XR_KHR_OPENGL_ENABLE_EXTENSION_NAME;
#endif

// @ar: Copies a picture that is seen in front of the player's room. The game's colors are encoded, and multiplied with the
// alpha as they are; the headset mixes with linear ones. (Written into an sRGB image they get encoded again)
constexpr const char* kSeeThroughVs = R"(#version 300 es
out vec2 vPlace;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vPlace = vec2(p.x, 1.0 - p.y); // (turned over: the interpreter draws its frames upside down)
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";
constexpr const char* kSeeThroughFs = R"(#version 300 es
precision highp float;
uniform sampler2D uPicture;
uniform float uShare;
in vec2 vPlace;
out vec4 fragColor;
void main() {
    vec4 p = texture(uPicture, vPlace);
    vec3 c = min(p.rgb / max(p.a, 0.002), 1.0);
    c = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
    fragColor = vec4(c, 1.0) * (p.a * uShare);
}
)";

class Graphics {
  public:
    using Image = GlImage;
    static constexpr XrStructureType kImageType = kGlImageType;
    static constexpr const char* kName = kGlName;
    static constexpr const char* kExtension = kGlExtension;

    // Before anything of OpenXR. (The parameters are Direct3D's)
    bool Open(void*, void*) {
#ifdef __ANDROID__
        // On Android the OpenXR loader has to know the app before it can do anything
        PFN_xrInitializeLoaderKHR initializeLoader = nullptr;
        if (XR_FAILED(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR",
                                            (PFN_xrVoidFunction*)&initializeLoader)) ||
            initializeLoader == nullptr) {
            VR_LOG_ERROR("xrInitializeLoaderKHR unavailable");
            return false;
        }
        JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
        JavaVM* vm = nullptr;
        env->GetJavaVM(&vm);
        jobject local = (jobject)SDL_AndroidGetActivity();
        jobject activity = env->NewGlobalRef(local); // (for as long as the app runs)
        env->DeleteLocalRef(local);

        XrLoaderInitInfoAndroidKHR loaderInfo = { XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR };
        loaderInfo.applicationVM = vm;
        loaderInfo.applicationContext = activity;
        if (!XrCheck(initializeLoader((XrLoaderInitInfoBaseHeaderKHR*)&loaderInfo), "xrInitializeLoaderKHR")) {
            return false;
        }
        androidInfo.applicationVM = vm;
        androidInfo.applicationActivity = activity;
#endif
        return true;
    }

    // Goes with XrInstanceCreateInfo
    const void* InstanceInfo() {
#ifdef __ANDROID__
        return &androidInfo;
#else
        return nullptr;
#endif
    }

    bool CheckRequirements(XrInstance instance, XrSystemId systemId) {
#ifdef __ANDROID__
        PFN_xrGetOpenGLESGraphicsRequirementsKHR getRequirements = nullptr;
        xrGetInstanceProcAddr(instance, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction*)&getRequirements);
        XrGraphicsRequirementsOpenGLESKHR requirements = { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR };
#else
        PFN_xrGetOpenGLGraphicsRequirementsKHR getRequirements = nullptr;
        xrGetInstanceProcAddr(instance, "xrGetOpenGLGraphicsRequirementsKHR", (PFN_xrVoidFunction*)&getRequirements);
        XrGraphicsRequirementsOpenGLKHR requirements = { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR };
#endif
        return (getRequirements != nullptr) &&
               XrCheck(getRequirements(instance, systemId, &requirements), "GraphicsRequirements");
    }

    // Goes with XrSessionCreateInfo: the context SDL made for the game
    const void* SessionInfo() {
#ifdef __ANDROID__
        binding.display = eglGetCurrentDisplay();
        binding.context = eglGetCurrentContext();
        EGLint configId = 0;
        eglQueryContext(binding.display, binding.context, EGL_CONFIG_ID, &configId);
        const EGLint attributes[] = { EGL_CONFIG_ID, configId, EGL_NONE };
        EGLint count = 0;
        eglChooseConfig(binding.display, attributes, &binding.config, 1, &count);
        if (binding.context == EGL_NO_CONTEXT || count == 0) {
            VR_LOG_ERROR("No current EGL context");
        }
#else
        binding.hDC = wglGetCurrentDC();
        binding.hGLRC = wglGetCurrentContext();
#endif
        return &binding;
    }

    // Its own objects, once there is a session
    bool Start() {
        glGenFramebuffers(1, &readFbo);
        glGenFramebuffers(1, &drawFbo);
        glGenFramebuffers(1, &panelFbo);
        VR_LOG_INFO("%s: %s", kName, (const char*)glGetString(GL_VERSION));
        return true;
    }
    void Stop() {
        // (0 is ignored)
        glDeleteFramebuffers(1, &readFbo);
        glDeleteFramebuffers(1, &drawFbo);
        glDeleteFramebuffers(1, &panelFbo);
        glDeleteTextures(1, &panel);
        glDeleteProgram(seeThrough);
        glDeleteVertexArrays(1, &nothing);
        readFbo = drawFbo = panelFbo = panel = seeThrough = nothing = 0;
    }

    // The best of the formats the headset offers, or 0. An sRGB swapchain lets the compositor decode the game's
    // gamma-encoded colors correctly; sRGB encoding is off while copying into it, so the values stay unchanged
    int64_t ChooseFormat(const std::vector<int64_t>& formats) {
        for (int64_t wanted : { (int64_t)GL_SRGB8_ALPHA8, (int64_t)GL_RGBA8 }) {
            if (std::find(formats.begin(), formats.end(), wanted) != formats.end()) {
                return wanted;
            }
        }
        return 0;
    }

    // An eye's picture (the interpreter's frame, pictureW x pictureH) for a swapchain image of w x h
    bool PrepareEye(uintptr_t picture, int pictureW, int pictureH, int w, int h) {
        eye = (GLuint)picture;
        eyeW = pictureW;
        eyeH = pictureH;
        part = { { 0, 0 }, { w, h } };
        whole = part.extent;
        eyeShare = -1.0f;
        return eye != 0;
    }
    // @ar: It gets only this part of the image. If the room shows through the picture where it's empty, share is how much of
    // it is there at all
    void PlaceEye(const XrRect2Di& place, bool showsThrough, float share) {
        part = place;
        eyeShare = showsThrough ? share : -1.0f;
    }
    void CopyEye(Image& image) {
        if (eyeShare >= 0.0f) {
            CopySeeThrough(image.image);
        } else {
            // Turned over: the interpreter draws its frames upside down
            Copy(eye, eyeW, eyeH, image.image, part, true);
        }
    }

    // @ar: A picture of the interpreter's as it is, RGBA, the top row first (it draws its frames upside down)
    std::vector<uint8_t> ReadPicture(uintptr_t picture, int w, int h) {
        std::vector<uint8_t> pixels((size_t)w * h * 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, (GLuint)picture, 0);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return pixels;
    }

    // The monitor's copy of the left eye: the Quest has no monitor
    void KeepMirror(uintptr_t, float, float) {
    }
    void* MirrorTexture(int*, int*) {
        return nullptr;
    }

    // The menu panel is drawn between these two
    bool BeginPanel(int w, int h) {
        if (panel == 0) {
            GLint bound = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
            glGenTextures(1, &panel);
            glBindTexture(GL_TEXTURE_2D, panel);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, bound);
            panelW = w;
            panelH = h;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, panelFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, panel, 0);
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, w, h);
        glClearColor(0.05f, 0.05f, 0.08f, 0.85f);
        glClear(GL_COLOR_BUFFER_BIT);
        return true;
    }
    void EndPanel() {
        glEnable(GL_SCISSOR_TEST); // (as the renderer expects it)
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    void CopyPanel(Image& image) {
        whole = { panelW, panelH };
        Copy(panel, panelW, panelH, image.image, { { 0, 0 }, whole }, false);
    }

  private:
    void Copy(GLuint from, int fromW, int fromH, GLuint to, const XrRect2Di& place, bool turnOver) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, from, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, 0);
        glDisable(GL_SCISSOR_TEST);
        // OpenGL ES encodes what it writes into an sRGB image unless it's told not to
        const GLboolean encodes = glIsEnabled(GL_FRAMEBUFFER_SRGB_EXT);
        glDisable(GL_FRAMEBUFFER_SRGB_EXT);
        if ((place.extent.width != whole.width) || (place.extent.height != whole.height)) {
            // @ar: (nothing of an older picture around it, the headset may take a trace of that into the picture's edges.
            // Empty, because VRManager.cpp also uses it as a picture with nothing in it)
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        const GLint left = place.offset.x, bottom = place.offset.y;
        const GLint right = left + place.extent.width, top = bottom + place.extent.height;
        glBlitFramebuffer(0, 0, fromW, fromH, left, turnOver ? top : bottom, right, turnOver ? bottom : top,
                          GL_COLOR_BUFFER_BIT, GL_LINEAR);
        if (encodes) {
            glEnable(GL_FRAMEBUFFER_SRGB_EXT);
        }
        glEnable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // @ar: the eye's picture, to be seen in front of the room
    void CopySeeThrough(GLuint to) {
        // The renderer relies on its settings
        GLint program, vertices, active, texture, viewport[4];
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertices);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        constexpr GLenum kOff[] = { GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_STENCIL_TEST };
        GLboolean on[std::size(kOff)];
        for (size_t i = 0; i < std::size(kOff); i++) {
            on[i] = glIsEnabled(kOff[i]);
            glDisable(kOff[i]);
        }
        const GLboolean encodes = glIsEnabled(GL_FRAMEBUFFER_SRGB_EXT);
        glEnable(GL_FRAMEBUFFER_SRGB_EXT);

        if (seeThrough == 0) {
            seeThrough = MakeProgram(kSeeThroughVs, kSeeThroughFs);
            shareLocation = glGetUniformLocation(seeThrough, "uShare");
            glGenVertexArrays(1, &nothing);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, drawFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, 0);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f); // (so the headset's chip needn't fetch what was in the image before)
        glClear(GL_COLOR_BUFFER_BIT);
        glViewport(part.offset.x, part.offset.y, part.extent.width, part.extent.height);
        glUseProgram(seeThrough);
        glUniform1f(shareLocation, eyeShare);
        glBindTexture(GL_TEXTURE_2D, eye);
        glBindVertexArray(nothing);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        if (!encodes) {
            glDisable(GL_FRAMEBUFFER_SRGB_EXT);
        }
        for (size_t i = 0; i < std::size(kOff); i++) {
            if (on[i]) {
                glEnable(kOff[i]);
            }
        }
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(active);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glBindVertexArray(vertices);
        glUseProgram(program);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    static GLuint MakeProgram(const char* vs, const char* fs) {
        const GLuint program = glCreateProgram();
        for (GLenum kind : { GL_VERTEX_SHADER, GL_FRAGMENT_SHADER }) {
            const GLuint shader = glCreateShader(kind);
            glShaderSource(shader, 1, (kind == GL_VERTEX_SHADER) ? &vs : &fs, nullptr);
            glCompileShader(shader);
            glAttachShader(program, shader);
            glDeleteShader(shader); // (with the program)
        }
        glLinkProgram(program);
        GLint ok = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char text[400] = {};
            glGetProgramInfoLog(program, sizeof(text), nullptr, text);
            VR_LOG_ERROR("Shader: %s", text);
        }
        return program;
    }

    GLuint readFbo = 0;
    GLuint drawFbo = 0;
    GLuint eye = 0;
    int eyeW = 0, eyeH = 0;
    XrExtent2Di whole = {}; // the image the picture goes to, and which part of it
    XrRect2Di part = {};
    float eyeShare = -1.0f;
    GLuint seeThrough = 0; // @ar: the program and its (no) vertices
    GLint shareLocation = -1;
    GLuint nothing = 0;
    GLuint panel = 0;
    GLuint panelFbo = 0;
    int panelW = 0, panelH = 0;
    GlBinding binding = { kGlBindingType };
#ifdef __ANDROID__
    XrInstanceCreateInfoAndroidKHR androidInfo = { XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR };
#endif
};

} // namespace
} // namespace VR
