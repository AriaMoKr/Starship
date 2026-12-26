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
        readFbo = drawFbo = panelFbo = panel = 0;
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
        imageW = w;
        imageH = h;
        return eye != 0;
    }
    void CopyEye(Image& image) {
        // Turned over: the interpreter draws its frames upside down
        Copy(eye, eyeW, eyeH, image.image, imageW, imageH, true);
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
        Copy(panel, panelW, panelH, image.image, panelW, panelH, false);
    }

  private:
    void Copy(GLuint from, int fromW, int fromH, GLuint to, int toW, int toH, bool turnOver) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, from, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, 0);
        glDisable(GL_SCISSOR_TEST);
        // OpenGL ES encodes what it writes into an sRGB image unless it's told not to
        const GLboolean encodes = glIsEnabled(GL_FRAMEBUFFER_SRGB_EXT);
        glDisable(GL_FRAMEBUFFER_SRGB_EXT);
        glBlitFramebuffer(0, 0, fromW, fromH, 0, turnOver ? toH : 0, toW, turnOver ? 0 : toH, GL_COLOR_BUFFER_BIT,
                          GL_LINEAR);
        if (encodes) {
            glEnable(GL_FRAMEBUFFER_SRGB_EXT);
        }
        glEnable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    GLuint readFbo = 0;
    GLuint drawFbo = 0;
    GLuint eye = 0;
    int eyeW = 0, eyeH = 0, imageW = 0, imageH = 0;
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
