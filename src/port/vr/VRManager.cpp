// @vrcoop: VR the way Starship-VR draws it (SgtBilko76's Quest port, RionRage edition, tuned on the Steam Frame): OpenXR
// on libultraship's renderer, so the co-op game's renderer draws the headset's pictures too. On a PC that's Direct3D 11
// with all the post effects; the headset is Player 1 and the monitor shows the other players (Engine.cpp). On the Quest
// itself it's OpenGL ES, and there is no monitor. What differs between the two is in VRGraphicsD3D11.h and
// VRGraphicsGLES.h; everything else is here.
#include "VRManager.h"

#ifdef ENABLE_VR

#include <SDL2/SDL.h>
#include <spdlog/spdlog.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <thread>
#include <utility>
#include <vector>

// The game's state (GameState in sf64thread.h); 7 is GSTATE_PLAY
extern "C" int32_t gGameState;
extern "C" int32_t VR_3DMode(void);
extern "C" int32_t VR_CanPause(void);
constexpr int32_t GSTATE_PLAY = 7;

static void VrLog(bool error, const char* format, ...) {
    char buf[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);
#ifdef __ANDROID__
    // Straight to Android's log as well: the game's own log is written in large pieces
    __android_log_write(error ? ANDROID_LOG_ERROR : ANDROID_LOG_INFO, "StarshipVR", buf);
#endif
    if (error) {
        SPDLOG_ERROR("[VR] {}", buf);
    } else {
        SPDLOG_INFO("[VR] {}", buf);
    }
}
#define VR_LOG_INFO(...) VrLog(false, __VA_ARGS__)
#define VR_LOG_ERROR(...) VrLog(true, __VA_ARGS__)

#ifdef VR_STANDALONE
#include "VRGraphicsGLES.h"
#else
#include "VRGraphicsD3D11.h"
#endif

#include <Fast3D/interpreter.h>
#include <Context.h>
#include <window/gui/Gui.h>
#include "port/interpolation/FrameInterpolation.h"
#include "port/net/CoopNet.h"
#include <libultraship/bridge.h>

namespace VR {

namespace {

constexpr uint32_t kEyeCount = 2;
constexpr float kPi = 3.14159265358979f;

// The 3D, tuned in the headset (Steam Frame): depth (game units per meter) and eye spacing (1 = your real eye
// spacing), separately for flying, inside the cockpit and cutscenes
struct Stereo3DSet {
    const char* name;
    float worldScale;
    float eyeSpacing;
};
constexpr Stereo3DSet kStereo3DSets[4] = {
    { "flying", 36.4f, 3.03f },
    { "cockpit", 33.6f, 1.78f },
    { "cutscene", 32.4f, 0.55f },
    // @vrcoop: the title intro's Great Fox shot: the cutscene depth with more eye spacing
    { "title Great Fox", 32.4f, 1.6f },
};
// @vrcoop: Auto resolution's share of the headset resolution
float sAutoResolutionScale = 1.0f;
// The 3D in use: eases towards the settings of the current mode (flying, cockpit, cutscene)
float sCurWorldScale = 0.0f;
float sCurEyeSpacing = 0.0f;
// Distance of the virtual screen holding 2D content, in meters: the HUD in play, and menus and briefings
constexpr float kHudDistance = 7.5f;
constexpr float kScreenDistance = 4.2f;
// The distance at which the screen is gVR.ScreenHeight tall (it keeps its apparent size at any distance)
constexpr float kScreenSizeDistance = 2.5f;
constexpr const char* kCvarScreenHeight = "gVR.ScreenHeight";
constexpr float kDefaultScreenHeight = 2.0f;
constexpr const char* kCvarResolutionScale = "gVR.ResolutionScale";
// Removes the gameplay camera's roll so the horizon stays level in the headset (comfort)
constexpr const char* kCvarLevelHorizon = "gVR.LevelHorizon";
// Requested display refresh rate in Hz (headsets that let apps choose)
constexpr const char* kCvarRefreshRate = "gVR.RefreshRate";
#ifdef VR_STANDALONE
constexpr int32_t kDefaultRefreshRate = 72; // the Quest's own processor has to keep up
#else
constexpr int32_t kDefaultRefreshRate = 90;
#endif
constexpr const char* kFrameControllerExtension = "XR_VALVE_frame_controller_interaction";

// Floating panel showing the Starship menus
constexpr int32_t kPanelWidthPx = 1600;
constexpr int32_t kPanelHeightPx = 1000;
constexpr float kPanelWidthM = 1.6f;
constexpr float kPanelHeightM = 1.0f;
constexpr float kPanelDistanceM = 1.4f;

struct Swapchain {
    XrSwapchain handle = XR_NULL_HANDLE;
    int32_t width = 0;
    int32_t height = 0;
    std::vector<Graphics::Image> images;
};

struct Hand {
    XrPath path = XR_NULL_PATH;
};

struct State {
    bool initialized = false;
    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId systemId = XR_NULL_SYSTEM_ID;
    XrSession session = XR_NULL_HANDLE;
    XrSessionState sessionState = XR_SESSION_STATE_UNKNOWN;
    bool sessionRunning = false;
    XrSpace localSpace = XR_NULL_HANDLE;
    std::array<Swapchain, kEyeCount> swapchains;
    std::array<XrView, kEyeCount> views;
    float refreshRate = 90.0f;
    bool refreshRateTold = false; // the runtime says it itself (XR_FB_display_refresh_rate)

    // Input
    XrActionSet actionSet = XR_NULL_HANDLE;
    XrAction moveAction = XR_NULL_HANDLE;    // left thumbstick
    XrAction lookAction = XR_NULL_HANDLE;    // right thumbstick
    XrAction triggerAction = XR_NULL_HANDLE; // per hand
    XrAction gripAction = XR_NULL_HANDLE;    // per hand
    XrAction buttonA = XR_NULL_HANDLE;
    XrAction buttonB = XR_NULL_HANDLE;
    XrAction buttonX = XR_NULL_HANDLE;
    XrAction buttonY = XR_NULL_HANDLE;
    XrAction bumperAction = XR_NULL_HANDLE; // per hand (Steam Frame controllers)
    XrAction dpadUp = XR_NULL_HANDLE;       // the D-pad of the left Steam Frame controller
    XrAction dpadDown = XR_NULL_HANDLE;
    XrAction dpadLeft = XR_NULL_HANDLE;
    XrAction dpadRight = XR_NULL_HANDLE;
    XrAction menuAction = XR_NULL_HANDLE;
    XrAction thumbClickAction = XR_NULL_HANDLE; // per hand
    XrAction hapticAction = XR_NULL_HANDLE;     // per hand
    XrAction aimAction = XR_NULL_HANDLE;        // right hand pointer
    XrSpace aimSpace = XR_NULL_HANDLE;
    XrAction holdAction = XR_NULL_HANDLE; // @ar: per hand: where it is
    std::array<XrSpace, 2> holdSpaces = {};
    std::array<Hand, 2> hands; // 0 = left, 1 = right

    SDL_JoystickID virtualJoystickId = -1;
    SDL_Joystick* virtualJoystick = nullptr;
    float pendingRumble = 0.0f;
    bool rumbleActive = false;

    bool frameControllers = false; // the runtime knows the Steam Frame controllers

    float cameraRollDeg = 0.0f;

    // Menu panel
    Swapchain panel;
    bool menuOpen = false;
    enum class MenuButton { Up, Down, Done } menuButton = MenuButton::Up; // Done: this press has done its work
    XrTime menuButtonSince = 0;
    bool menuButtonPushed = false; // and the stick was pushed meanwhile
    bool photoButton = false, photoButtonDown = false; // @ar: the photo pause's was pressed, or is held down
    bool xDown = false, xHides = false; // @ar: X is held down, and was pressed to hide the miniature, not to call ROB
    bool menuToggleRequested = false;
    bool menuCloseRequested = false; // once the pointer's button is let go
    bool menuDrawing = false;        // what is being drawn is the headset's menu, not the monitor's
    bool menuForNote = false;        // it's only open to show a note, until then
    std::chrono::steady_clock::time_point noteUntil;
    bool menuHovers = false; // the pointer is on something in it that can be pressed
    XrPosef panelPose = { { 0, 0, 0, 1 }, { 0, 0, -kPanelDistanceM } };
    bool pointerValid = false;
    float pointerX = 0.0f;
    float pointerY = 0.0f;
    bool pointerDown = false;
    bool pointerCounts = true; // its button's presses count
    std::chrono::steady_clock::time_point pointerUpSince;
    float pointerWheel = 0.0f;

    // Refresh rate control (XR_FB_display_refresh_rate)
    PFN_xrRequestDisplayRefreshRateFB requestRefreshRate = nullptr;
    std::vector<float> supportedRefreshRates;
    int32_t appliedRefreshRate = 0;

    Graphics gfx;
};

State sState;

bool XrCheck(XrResult result, const char* what) {
    if (XR_FAILED(result)) {
        char buf[XR_MAX_RESULT_STRING_SIZE] = {};
        if (sState.instance != XR_NULL_HANDLE) {
            xrResultToString(sState.instance, result, buf);
        }
        VR_LOG_ERROR("%s failed: %s (%d)", what, buf, (int)result);
        return false;
    }
    return true;
}

XrPath ToPath(const char* str) {
    XrPath path = XR_NULL_PATH;
    xrStringToPath(sState.instance, str, &path);
    return path;
}

bool HasExtension(const std::vector<XrExtensionProperties>& extensions, const char* name) {
    return std::any_of(extensions.begin(), extensions.end(),
                       [name](const XrExtensionProperties& e) { return strcmp(e.extensionName, name) == 0; });
}

// Fills the next image of swapchain sc with draw(image)
template <class Draw> void DrawToSwapchain(Swapchain& sc, Draw draw) {
    uint32_t imageIndex = 0;
    XrSwapchainImageAcquireInfo acquire = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    if (!XrCheck(xrAcquireSwapchainImage(sc.handle, &acquire, &imageIndex), "xrAcquireSwapchainImage")) {
        return;
    }
    XrSwapchainImageWaitInfo wait = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
    wait.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(sc.handle, &wait);
    draw(sc.images[imageIndex]);
    XrSwapchainImageReleaseInfo release = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    xrReleaseSwapchainImage(sc.handle, &release);
}

// ---------------------------------------------------------------------------------------------------------------
// Math helpers (row-vector convention, matching the Fast3D interpreter)

void QuatToRows(const XrQuaternionf& q, float r[3][3]) {
    // Column-vector rotation matrix R; stored so that r[i][j] = R_ij
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    r[0][0] = 1 - 2 * (y * y + z * z);
    r[0][1] = 2 * (x * y - z * w);
    r[0][2] = 2 * (x * z + y * w);
    r[1][0] = 2 * (x * y + z * w);
    r[1][1] = 1 - 2 * (x * x + z * z);
    r[1][2] = 2 * (y * z - x * w);
    r[2][0] = 2 * (x * z - y * w);
    r[2][1] = 2 * (y * z + x * w);
    r[2][2] = 1 - 2 * (x * x + y * y);
}

bool InGameplay() {
    return gGameState == GSTATE_PLAY;
}

// View matrix for a pose, as a row-vector matrix: v_eye = v_world * M, with translation scaled by `scale`
void PoseToViewMatrix(const XrPosef& pose, float scale, float m[4][4]) {
    float r[3][3];
    QuatToRows(pose.orientation, r);
    const float p[3] = { pose.position.x * scale, pose.position.y * scale, pose.position.z * scale };
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            m[i][j] = r[i][j];
        }
        m[i][3] = 0.0f;
    }
    for (int j = 0; j < 3; j++) {
        m[3][j] = -(p[0] * r[0][j] + p[1] * r[1][j] + p[2] * r[2][j]);
    }
    m[3][3] = 1.0f;
}

XrVector3f Rotate(const XrQuaternionf& q, const XrVector3f& v) {
    float r[3][3];
    QuatToRows(q, r);
    return { r[0][0] * v.x + r[0][1] * v.y + r[0][2] * v.z, r[1][0] * v.x + r[1][1] * v.y + r[1][2] * v.z,
             r[2][0] * v.x + r[2][1] * v.y + r[2][2] * v.z };
}

XrQuaternionf Conjugate(const XrQuaternionf& q) {
    return { -q.x, -q.y, -q.z, q.w };
}

} // namespace
} // namespace VR

#ifdef VR_STANDALONE
#include "VRRoom.h" // @ar
#include "VROutside.h"
#include "VREyes.h"
#include "VRLive.h"
#endif

namespace VR {
namespace {

// ---------------------------------------------------------------------------------------------------------------
// Virtual gamepad fed by the headset's controllers

int SDLCALL VirtualRumble(void* userdata, Uint16 low, Uint16 high) {
    sState.pendingRumble = (std::max)(low, high) / 65535.0f;
    return 0;
}

void CreateVirtualGamepad() {
    SDL_VirtualJoystickDesc desc = {};
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    desc.naxes = SDL_CONTROLLER_AXIS_MAX;
    desc.nbuttons = SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1;
    desc.button_mask = (1u << (SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1)) - 1;
    desc.axis_mask = (1u << SDL_CONTROLLER_AXIS_MAX) - 1;
    desc.name = "Starship VR Controllers";
    desc.Rumble = VirtualRumble;

    sState.virtualJoystickId = SDL_JoystickAttachVirtualEx(&desc);
    if (sState.virtualJoystickId < 0) {
        VR_LOG_ERROR("Could not create virtual gamepad: %s", SDL_GetError());
        return;
    }
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_JoystickGetDeviceInstanceID(i) == sState.virtualJoystickId) {
            sState.virtualJoystick = SDL_JoystickOpen(i);
            sState.virtualJoystickId = SDL_JoystickInstanceID(sState.virtualJoystick);
            VR_LOG_INFO("Virtual gamepad attached (id %d, game controller: %d)", (int)sState.virtualJoystickId,
                        SDL_IsGameController(i));
        }
    }
}

bool CreateActions() {
    XrActionSetCreateInfo setInfo = { XR_TYPE_ACTION_SET_CREATE_INFO };
    strcpy(setInfo.actionSetName, "gameplay");
    strcpy(setInfo.localizedActionSetName, "Gameplay");
    if (!XrCheck(xrCreateActionSet(sState.instance, &setInfo, &sState.actionSet), "xrCreateActionSet")) {
        return false;
    }

    sState.hands[0].path = ToPath("/user/hand/left");
    sState.hands[1].path = ToPath("/user/hand/right");

    auto makeAction = [](XrAction* action, const char* name, XrActionType type, bool perHand) {
        XrActionCreateInfo info = { XR_TYPE_ACTION_CREATE_INFO };
        info.actionType = type;
        strcpy(info.actionName, name);
        strcpy(info.localizedActionName, name);
        XrPath handPaths[2] = { sState.hands[0].path, sState.hands[1].path };
        if (perHand) {
            info.countSubactionPaths = 2;
            info.subactionPaths = handPaths;
        }
        return XrCheck(xrCreateAction(sState.actionSet, &info, action), name);
    };

    bool ok = makeAction(&sState.moveAction, "move", XR_ACTION_TYPE_VECTOR2F_INPUT, false) &&
              makeAction(&sState.lookAction, "look", XR_ACTION_TYPE_VECTOR2F_INPUT, false) &&
              makeAction(&sState.triggerAction, "trigger", XR_ACTION_TYPE_FLOAT_INPUT, true) &&
              makeAction(&sState.gripAction, "grip", XR_ACTION_TYPE_FLOAT_INPUT, true) &&
              makeAction(&sState.buttonA, "button_a", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.buttonB, "button_b", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.buttonX, "button_x", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.buttonY, "button_y", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.bumperAction, "bumper", XR_ACTION_TYPE_BOOLEAN_INPUT, true) &&
              makeAction(&sState.dpadUp, "dpad_up", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.dpadDown, "dpad_down", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.dpadLeft, "dpad_left", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.dpadRight, "dpad_right", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.menuAction, "menu", XR_ACTION_TYPE_BOOLEAN_INPUT, false) &&
              makeAction(&sState.thumbClickAction, "thumb_click", XR_ACTION_TYPE_BOOLEAN_INPUT, true) &&
              makeAction(&sState.hapticAction, "haptic", XR_ACTION_TYPE_VIBRATION_OUTPUT, true) &&
              makeAction(&sState.aimAction, "aim", XR_ACTION_TYPE_POSE_INPUT, false);
#ifdef VR_STANDALONE
    ok = ok && makeAction(&sState.holdAction, "hold", XR_ACTION_TYPE_POSE_INPUT, true);
#endif
    if (!ok) {
        return false;
    }

    std::vector<XrActionSuggestedBinding> bindings = {
        { sState.moveAction, ToPath("/user/hand/left/input/thumbstick") },
        { sState.lookAction, ToPath("/user/hand/right/input/thumbstick") },
        { sState.triggerAction, ToPath("/user/hand/left/input/trigger/value") },
        { sState.triggerAction, ToPath("/user/hand/right/input/trigger/value") },
        { sState.gripAction, ToPath("/user/hand/left/input/squeeze/value") },
        { sState.gripAction, ToPath("/user/hand/right/input/squeeze/value") },
        { sState.buttonA, ToPath("/user/hand/right/input/a/click") },
        { sState.buttonB, ToPath("/user/hand/right/input/b/click") },
        { sState.buttonX, ToPath("/user/hand/left/input/x/click") },
        { sState.buttonY, ToPath("/user/hand/left/input/y/click") },
        { sState.menuAction, ToPath("/user/hand/left/input/menu/click") },
        { sState.thumbClickAction, ToPath("/user/hand/left/input/thumbstick/click") },
        { sState.thumbClickAction, ToPath("/user/hand/right/input/thumbstick/click") },
        { sState.hapticAction, ToPath("/user/hand/left/output/haptic") },
        { sState.hapticAction, ToPath("/user/hand/right/output/haptic") },
        { sState.aimAction, ToPath("/user/hand/right/input/aim/pose") },
    };
#ifdef VR_STANDALONE
    bindings.push_back({ sState.holdAction, ToPath("/user/hand/left/input/grip/pose") });
    bindings.push_back({ sState.holdAction, ToPath("/user/hand/right/input/grip/pose") });
#endif
    bool anyProfileAccepted = false;
    // The Steam Frame's own controllers have a D-pad and bumpers, and all four face buttons on the right
    if (sState.frameControllers) {
        std::vector<XrActionSuggestedBinding> frameBindings = {
            { sState.moveAction, ToPath("/user/hand/left/input/thumbstick") },
            { sState.lookAction, ToPath("/user/hand/right/input/thumbstick") },
            { sState.triggerAction, ToPath("/user/hand/left/input/trigger/value") },
            { sState.triggerAction, ToPath("/user/hand/right/input/trigger/value") },
            { sState.bumperAction, ToPath("/user/hand/left/input/bumper/click") },
            { sState.bumperAction, ToPath("/user/hand/right/input/bumper/click") },
            { sState.buttonA, ToPath("/user/hand/right/input/a/click") },
            { sState.buttonB, ToPath("/user/hand/right/input/b/click") },
            { sState.dpadUp, ToPath("/user/hand/left/input/dpad_up/click") },
            { sState.dpadDown, ToPath("/user/hand/left/input/dpad_down/click") },
            { sState.dpadLeft, ToPath("/user/hand/left/input/dpad_left/click") },
            { sState.dpadRight, ToPath("/user/hand/left/input/dpad_right/click") },
            { sState.menuAction, ToPath("/user/hand/left/input/view/click") },
            { sState.menuAction, ToPath("/user/hand/right/input/menu/click") },
            { sState.thumbClickAction, ToPath("/user/hand/left/input/thumbstick/click") },
            { sState.thumbClickAction, ToPath("/user/hand/right/input/thumbstick/click") },
            { sState.hapticAction, ToPath("/user/hand/left/output/haptic") },
            { sState.hapticAction, ToPath("/user/hand/right/output/haptic") },
            { sState.aimAction, ToPath("/user/hand/right/input/aim/pose") },
        };
        // @vrcoop: the grips (right: boost, left: brake). If the runtime turns them down, the rest still goes in
        const size_t withoutGrips = frameBindings.size();
        frameBindings.push_back({ sState.gripAction, ToPath("/user/hand/left/input/squeeze/value") });
        frameBindings.push_back({ sState.gripAction, ToPath("/user/hand/right/input/squeeze/value") });
        XrInteractionProfileSuggestedBinding suggested = { XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
        suggested.interactionProfile = ToPath("/interaction_profiles/valve/frame_controller_valve");
        suggested.countSuggestedBindings = (uint32_t)frameBindings.size();
        suggested.suggestedBindings = frameBindings.data();
        if (XR_SUCCEEDED(xrSuggestInteractionProfileBindings(sState.instance, &suggested))) {
            VR_LOG_INFO("Controller bindings suggested for the Steam Frame controllers (grips: boost / brake)");
            anyProfileAccepted = true;
        } else {
            frameBindings.resize(withoutGrips);
            suggested.countSuggestedBindings = (uint32_t)frameBindings.size();
            suggested.suggestedBindings = frameBindings.data();
            if (XrCheck(xrSuggestInteractionProfileBindings(sState.instance, &suggested), "Steam Frame bindings")) {
                VR_LOG_INFO("Controller bindings suggested for the Steam Frame controllers (without the grips)");
                anyProfileAccepted = true;
            }
        }
    }
    // Meta Quest (Touch) controllers and the like share this layout, which SteamVR also maps other controllers to.
    // Profiles the runtime does not know are rejected, which is expected.
    const char* profiles[] = {
        "/interaction_profiles/oculus/touch_controller",
        "/interaction_profiles/bytedance/pico4_controller",
        "/interaction_profiles/bytedance/pico_neo3_controller",
    };
    for (const char* profile : profiles) {
        XrInteractionProfileSuggestedBinding suggested = { XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
        suggested.interactionProfile = ToPath(profile);
        suggested.countSuggestedBindings = (uint32_t)bindings.size();
        suggested.suggestedBindings = bindings.data();
        if (XR_SUCCEEDED(xrSuggestInteractionProfileBindings(sState.instance, &suggested))) {
            VR_LOG_INFO("Controller bindings suggested for %s", profile);
            anyProfileAccepted = true;
        }
    }
    if (!anyProfileAccepted) {
        VR_LOG_ERROR("No controller profile accepted our bindings");
        return false;
    }

    XrSessionActionSetsAttachInfo attach = { XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO };
    attach.countActionSets = 1;
    attach.actionSets = &sState.actionSet;
    if (!XrCheck(xrAttachSessionActionSets(sState.session, &attach), "xrAttachSessionActionSets")) {
        return false;
    }

#ifdef VR_STANDALONE
    for (size_t i = 0; i < sState.hands.size(); i++) {
        XrActionSpaceCreateInfo info = { XR_TYPE_ACTION_SPACE_CREATE_INFO };
        info.action = sState.holdAction;
        info.subactionPath = sState.hands[i].path;
        info.poseInActionSpace.orientation.w = 1.0f;
        if (!XrCheck(xrCreateActionSpace(sState.session, &info, &sState.holdSpaces[i]), "xrCreateActionSpace")) {
            return false;
        }
    }
#endif
    XrActionSpaceCreateInfo aimSpaceInfo = { XR_TYPE_ACTION_SPACE_CREATE_INFO };
    aimSpaceInfo.action = sState.aimAction;
    aimSpaceInfo.poseInActionSpace.orientation.w = 1.0f;
    return XrCheck(xrCreateActionSpace(sState.session, &aimSpaceInfo, &sState.aimSpace), "xrCreateActionSpace");
}

bool GetBool(XrAction action, XrPath subaction = XR_NULL_PATH) {
    XrActionStateGetInfo info = { XR_TYPE_ACTION_STATE_GET_INFO };
    info.action = action;
    info.subactionPath = subaction;
    XrActionStateBoolean state = { XR_TYPE_ACTION_STATE_BOOLEAN };
    xrGetActionStateBoolean(sState.session, &info, &state);
    return state.isActive && state.currentState;
}

float GetFloat(XrAction action, XrPath subaction) {
    XrActionStateGetInfo info = { XR_TYPE_ACTION_STATE_GET_INFO };
    info.action = action;
    info.subactionPath = subaction;
    XrActionStateFloat state = { XR_TYPE_ACTION_STATE_FLOAT };
    xrGetActionStateFloat(sState.session, &info, &state);
    return state.isActive ? state.currentState : 0.0f;
}

XrVector2f GetVector(XrAction action) {
    XrActionStateGetInfo info = { XR_TYPE_ACTION_STATE_GET_INFO };
    info.action = action;
    XrActionStateVector2f state = { XR_TYPE_ACTION_STATE_VECTOR2F };
    xrGetActionStateVector2f(sState.session, &info, &state);
    return state.isActive ? state.currentState : XrVector2f{ 0.0f, 0.0f };
}

Sint16 ToAxis(float v) {
    return (Sint16)(std::clamp)(v * 32767.0f, -32768.0f, 32767.0f);
}

// Points the right controller's aim ray at the menu panel and converts the hit into panel pixels
void UpdatePointer(XrTime time) {
    sState.pointerValid = false;
    XrSpaceLocation aim = { XR_TYPE_SPACE_LOCATION };
    if (XR_FAILED(xrLocateSpace(sState.aimSpace, sState.localSpace, time, &aim)) ||
        !(aim.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
        !(aim.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
        return;
    }

    // Ray in the panel's local space, where the panel lies in the z = 0 plane facing +z
    const XrQuaternionf toPanel = Conjugate(sState.panelPose.orientation);
    const XrVector3f rel = { aim.pose.position.x - sState.panelPose.position.x,
                             aim.pose.position.y - sState.panelPose.position.y,
                             aim.pose.position.z - sState.panelPose.position.z };
    const XrVector3f origin = Rotate(toPanel, rel);
    const XrVector3f dir = Rotate(toPanel, Rotate(aim.pose.orientation, { 0.0f, 0.0f, -1.0f }));
    if (dir.z >= -1e-4f || origin.z <= 0.0f) {
        return;
    }
    const float t = -origin.z / dir.z;
    const float hitX = origin.x + dir.x * t;
    const float hitY = origin.y + dir.y * t;
    sState.pointerX = (hitX / kPanelWidthM + 0.5f) * kPanelWidthPx;
    sState.pointerY = (0.5f - hitY / kPanelHeightM) * kPanelHeightPx;
    sState.pointerValid = sState.pointerX >= 0 && sState.pointerX < kPanelWidthPx && sState.pointerY >= 0 &&
                          sState.pointerY < kPanelHeightPx;
}

void SetAxis(SDL_GameControllerAxis axis, Sint16 value) {
    SDL_JoystickSetVirtualAxis(sState.virtualJoystick, axis, value);
}

// Closes the monitor's own menu (F1). The headset's is another one: opening it changes nothing on the monitor, which
// goes on showing the other players' picture
void HideMonitorMenu() {
    auto window = Ship::Context::GetInstance()->GetWindow();
    auto bar = window->GetGui()->GetMenuBar();
    if ((bar == nullptr) || !bar->IsVisible()) {
        return;
    }
    bar->Hide();
    if (window->IsFullscreen()) {
        window->SetMouseCapture(!(window->GetGui()->GetMenuOrMenubarVisible() || window->ShouldForceCursorVisibility()));
    }
}

void ReleaseVirtualGamepad() {
    for (int b = 0; b <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT; b++) {
        SDL_JoystickSetVirtualButton(sState.virtualJoystick, b, SDL_RELEASED);
    }
    for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) {
        // A released trigger is at the bottom of its range (at 0 it reads as half pressed)
        const bool trigger = a == SDL_CONTROLLER_AXIS_TRIGGERLEFT || a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
        SetAxis((SDL_GameControllerAxis)a, trigger ? SDL_JOYSTICK_AXIS_MIN : 0);
    }
}

// While the headset's own menu has the controllers, or the headset is off: on the headset itself there is only this
// player, so the game pauses as with the menu button, as soon as it lets them. (On a PC the others fly on)
void PauseWhileAway() {
#ifdef VR_STANDALONE
    if (sState.virtualJoystick != nullptr) {
        SDL_JoystickSetVirtualButton(sState.virtualJoystick, SDL_CONTROLLER_BUTTON_START,
                                     VR_CanPause() ? SDL_PRESSED : SDL_RELEASED);
    }
#endif
}

// Ease into the 3D of the current mode (flying, cockpit, cutscene)
void UpdateStereoSet() {
    static int sLastMode = -1;
    const int mode = (std::clamp)((int)VR_3DMode(), 0, 3);
    const Stereo3DSet& set = kStereo3DSets[mode];
    if (sCurWorldScale <= 0.0f) {
        sCurWorldScale = set.worldScale;
        sCurEyeSpacing = set.eyeSpacing;
    }
    sCurWorldScale += (set.worldScale - sCurWorldScale) * 0.08f;
    sCurEyeSpacing += (set.eyeSpacing - sCurEyeSpacing) * 0.08f;
    if (mode != sLastMode) {
        VR_LOG_INFO("3D settings: %s", set.name);
        sLastMode = mode;
    }
}

// The left thumbstick opens the menu when it's held down for a moment, and closes it with a click. While steering hard the
// thumb easily presses it in, so a click alone doesn't open it, and the stick has to stay away from its edge
// True: it was only clicked, too shortly for that, and without steering
bool UpdateMenuButton(bool pressed, const XrVector2f& stick, XrTime time) {
    constexpr XrDuration kHold = 500000000; // half a second
    constexpr float kEdge = 0.7f;
    using Button = State::MenuButton;
    if (!pressed) {
        const bool clicked = (sState.menuButton == Button::Down) && !sState.menuButtonPushed && !sState.menuOpen;
        sState.menuButton = Button::Up;
        return clicked;
    }
    if (sState.menuButton == Button::Up) {
        sState.menuButton = sState.menuOpen ? Button::Done : Button::Down;
        sState.menuButtonSince = time;
        sState.menuButtonPushed = false;
        sState.menuToggleRequested |= sState.menuOpen;
    } else if (sState.menuButton == Button::Down) {
        if (sState.menuOpen) { // (something else has opened it)
            sState.menuButton = Button::Done;
        } else if ((stick.x * stick.x + stick.y * stick.y) > (kEdge * kEdge)) {
            sState.menuButtonSince = time;
            sState.menuButtonPushed = true;
        } else if (time - sState.menuButtonSince >= kHold) {
            sState.menuButton = Button::Done;
            sState.menuToggleRequested = true;
        }
    }
    return false;
}

#ifdef VR_STANDALONE
// @ar: Both controllers buzz for so long (nanoseconds)
void Buzz(XrDuration duration) {
    for (const auto& hand : sState.hands) {
        XrHapticActionInfo info = { XR_TYPE_HAPTIC_ACTION_INFO };
        info.action = sState.hapticAction;
        info.subactionPath = hand.path;
        XrHapticVibration vibration = { XR_TYPE_HAPTIC_VIBRATION };
        vibration.amplitude = 0.7f;
        vibration.duration = duration;
        vibration.frequency = XR_FREQUENCY_UNSPECIFIED;
        xrApplyHapticFeedback(sState.session, &info, (XrHapticBaseHeader*)&vibration);
    }
}

// @ar: Where the player's hands are, for the live view: some belong in front of the miniature there
void TellBody(XrTime time) {
    if ((sRoom.Showing() != Fast::VRShow::Miniature) || !sLive.WantsBody()) {
        return;
    }
    std::array<XrVector3f, 2> hands = {};
    std::array<const XrVector3f*, 2> known = {};
    for (int i = 0; i < 2; i++) {
        XrSpaceLocation at = { XR_TYPE_SPACE_LOCATION };
        if ((sState.holdSpaces[i] != XR_NULL_HANDLE) &&
            XR_SUCCEEDED(xrLocateSpace(sState.holdSpaces[i], sState.localSpace, time, &at)) &&
            ((at.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0)) {
            hands[i] = sOutside.InRoom(at.pose.position);
            known[i] = &hands[i];
        }
    }
    sLive.Body(sOutside.InRoom(sRoom.Ship()), sOutside.InRoom(Between(sState.views[0].pose, sState.views[1].pose)), known[0],
               known[1]);
}
#endif

void UpdateInput(XrTime time) {
    UpdateStereoSet();
    if (!sState.sessionRunning || sState.sessionState != XR_SESSION_STATE_FOCUSED) {
        sState.menuButton = State::MenuButton::Up;
        PauseWhileAway();
        return;
    }

    XrActiveActionSet active = { sState.actionSet, XR_NULL_PATH };
    XrActionsSyncInfo sync = { XR_TYPE_ACTIONS_SYNC_INFO };
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    if (XR_FAILED(xrSyncActions(sState.session, &sync)) || sState.virtualJoystick == nullptr) {
        return;
    }

    const XrPath left = sState.hands[0].path;
    const XrPath right = sState.hands[1].path;
    const XrVector2f move = GetVector(sState.moveAction);
    const XrVector2f look = GetVector(sState.lookAction);

    const bool clicked = UpdateMenuButton(GetBool(sState.thumbClickAction, left), move, time);

#ifdef VR_STANDALONE
    if (clicked) {
        sOutside.Click(time, sLive.Watching());
    }
    if (const int soon = sLive.Soon(); soon >= 0) {
        sOutside.Expect(time, soon);
    }
    if (const XrDuration duration = sOutside.Count(time); duration > 0) {
        Buzz(duration);
    }
    if (sOutside.Now()) {
        sLive.Snap();
    }
    sOutside.Locate(sState.localSpace, time);
    const float grips[2] = { GetFloat(sState.gripAction, left), GetFloat(sState.gripAction, right) };
    sRoom.Move(sState.localSpace, time, sState.holdSpaces, grips, sState.menuOpen || VR_Paused() || VR_PhotoPause());
    TellBody(time);
#endif

    if (sState.menuOpen) {
        // The controllers drive the menu instead of the game
        ReleaseVirtualGamepad();
        UpdatePointer(time);
        const bool pressed = GetFloat(sState.triggerAction, right) > 0.5f || GetBool(sState.buttonA);
        // @lan: a note can open the menu in the middle of a flight, and the player may be firing just then. So their presses only
        // count once they've let go for a moment
        const auto clock = std::chrono::steady_clock::now();
        if (!sState.pointerCounts) {
            if (pressed) {
                sState.pointerUpSince = clock;
            } else if (clock - sState.pointerUpSince > std::chrono::milliseconds(400)) {
                sState.pointerCounts = true;
            }
        }
        sState.pointerDown = pressed && sState.pointerCounts;
#ifdef VR_STANDALONE
        if (sOutside.TakesTrigger()) {
            if (sOutside.Show(sState.aimSpace, time, GetFloat(sState.triggerAction, right) > 0.5f)) {
                Buzz(100000000);
            }
            sState.pointerDown = false;
        }
#endif
        sState.pointerWheel = fabsf(look.y) > 0.3f ? look.y * 0.5f : 0.0f;
        if (sState.pointerDown && sState.menuHovers) {
            sState.menuForNote = false; // (they use it, so it stays open)
        }
        if (sState.menuForNote && (clock > sState.noteUntil)) {
            sState.menuCloseRequested = true;
        }
        if (sState.menuCloseRequested && !sState.pointerDown) {
            sState.menuToggleRequested = true;
        }
        return;
    }

    // The controls of RionRage's Steam Frame edition: A: laser, B: bomb, triggers (and the Frame's bumpers): roll,
    // right / left grip: boost / brake, as well as right stick up / down, right stick click: view, D-pad right (or X,
    // and on a PC Y): ROB. The virtual gamepad presses whatever gives those in the co-op game's default gamepad layout
    // (Engine.cpp), so the physical gamepads keep that layout: A = A, X = B, right / left shoulder = R / Z, right /
    // left trigger = C-left / C-down (boost / brake), right stick up = C-up (view), right stick right = C-right (ROB)
    auto setButton = [](SDL_GameControllerButton button, bool pressed) {
        SDL_JoystickSetVirtualButton(sState.virtualJoystick, button, pressed ? SDL_PRESSED : SDL_RELEASED);
    };
    auto rollHeld = [](XrPath hand) {
        return GetFloat(sState.triggerAction, hand) > 0.5f || GetBool(sState.bumperAction, hand);
    };
    // Boost and brake on the stick need a clear push, so clicking it for the cockpit view does not set them off
    const bool stickBoost = (look.y > 0.5f) && (fabsf(look.y) > fabsf(look.x));
    const bool stickBrake = (look.y < -0.5f) && (fabsf(look.y) > fabsf(look.x));
    const bool boost = (GetFloat(sState.gripAction, right) > 0.5f) || stickBoost;
    const bool brake = (GetFloat(sState.gripAction, left) > 0.5f) || stickBrake;
    const bool view = GetBool(sState.thumbClickAction, right);
    const bool x = GetBool(sState.buttonX), y = GetBool(sState.buttonY);
#ifdef VR_STANDALONE
    // @ar: Y stops the game exactly as it is, for pictures, and lets it go on (VR_PhotoPauses in fox_vrstate.c). While it
    // stands still, X hides the miniature from the player. It stays hidden when the game goes on (EndGameFrame), and X brings
    // it back at any time
    sState.photoButton |= y && !sState.photoButtonDown;
    sState.photoButtonDown = y;
    if (x && !sState.xDown && (VR_PhotoPause() || sRoom.Hidden())) {
        sState.xHides = true;
        sRoom.Hide(!sRoom.Hidden());
    }
    sState.xDown = x;
    sState.xHides &= x; // (until it's let go, also when the game goes on before that)
    const bool rob = GetBool(sState.dpadRight) || (x && !sState.xHides);
#else
    const bool rob = GetBool(sState.dpadRight) || x || y;
#endif

    setButton(SDL_CONTROLLER_BUTTON_A, GetBool(sState.buttonA));
    setButton(SDL_CONTROLLER_BUTTON_X, GetBool(sState.buttonB));
    setButton(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, rollHeld(left));
    setButton(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, rollHeld(right));
    SetAxis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, boost ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN);
    SetAxis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, brake ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN);
    SetAxis(SDL_CONTROLLER_AXIS_RIGHTY, view ? SDL_JOYSTICK_AXIS_MIN : 0);
    SetAxis(SDL_CONTROLLER_AXIS_RIGHTX, rob ? SDL_JOYSTICK_AXIS_MAX : 0);
    setButton(SDL_CONTROLLER_BUTTON_DPAD_UP, GetBool(sState.dpadUp));
    setButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, GetBool(sState.dpadDown));
    setButton(SDL_CONTROLLER_BUTTON_DPAD_LEFT, GetBool(sState.dpadLeft));
    setButton(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, rob);
    setButton(SDL_CONTROLLER_BUTTON_START, GetBool(sState.menuAction));

    // OpenXR's Y axis points up, SDL's points down
    SetAxis(SDL_CONTROLLER_AXIS_LEFTX, ToAxis(move.x));
    SetAxis(SDL_CONTROLLER_AXIS_LEFTY, ToAxis(-move.y));

    // Forward rumble to both controllers
    for (const auto& hand : sState.hands) {
        XrHapticActionInfo info = { XR_TYPE_HAPTIC_ACTION_INFO };
        info.action = sState.hapticAction;
        info.subactionPath = hand.path;
        if (sState.pendingRumble > 0.0f) {
            XrHapticVibration vibration = { XR_TYPE_HAPTIC_VIBRATION };
            vibration.amplitude = sState.pendingRumble;
            vibration.duration = XR_MIN_HAPTIC_DURATION;
            vibration.frequency = XR_FREQUENCY_UNSPECIFIED;
            xrApplyHapticFeedback(sState.session, &info, (XrHapticBaseHeader*)&vibration);
        } else if (sState.rumbleActive) {
            xrStopHapticFeedback(sState.session, &info);
        }
    }
    sState.rumbleActive = sState.pendingRumble > 0.0f;
}

// ---------------------------------------------------------------------------------------------------------------
// Session lifecycle

// The headset or its software is gone for good. The game carries on on the monitor, if there is one
void HeadsetGone() {
    sState.sessionRunning = false;
#ifdef VR_STANDALONE
    Ship::Context::GetInstance()->GetWindow()->Close();
#endif
}

#ifdef VR_STANDALONE
// @ar: The player wears the headset, and the game is running in front of them
bool Worn() {
    return sState.sessionRunning && ((sState.sessionState == XR_SESSION_STATE_VISIBLE) ||
                                     (sState.sessionState == XR_SESSION_STATE_FOCUSED));
}

// @ar: The live view: what it needs of the headset's cameras, and what the tablet should know. (In each of the game's steps,
// and at once when the headset is taken off: then the game may stand still)
void UpdateLive() {
    const bool worn = Worn(), focused = worn && (sState.sessionState == XR_SESSION_STATE_FOCUSED);
    const Fast::VRShow show = sRoom.Showing();
    sEyes.Want(sLive.WantsEyes(show != Fast::VRShow::Around, worn, focused, sEyes.Wanted()));
    if (!worn) {
        sLive.Nothing();
    }
    sLive.State(worn, worn && (show == Fast::VRShow::Miniature), VR_PhotoPause(), sRoom.Hidden(), sEyes.Now(),
                sEyes.Room());
}
#endif

void HandleSessionStateChange(const XrEventDataSessionStateChanged& event) {
    sState.sessionState = event.state;
    if ((event.state != XR_SESSION_STATE_FOCUSED) && (sState.virtualJoystick != nullptr)) {
        // The controllers belong to the headset's own menu now, or the headset is off: let go of everything, or the ship
        // would keep turning and firing until the player is back
        ReleaseVirtualGamepad();
        PauseWhileAway();
    }
    // Request the refresh rate again once the session regains focus
    sState.appliedRefreshRate = 0;
    VR_LOG_INFO("Session state %d", (int)event.state);

    switch (event.state) {
        case XR_SESSION_STATE_READY: {
            XrSessionBeginInfo begin = { XR_TYPE_SESSION_BEGIN_INFO };
            begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            if (XrCheck(xrBeginSession(sState.session, &begin), "xrBeginSession")) {
                sState.sessionRunning = true;
            }
            break;
        }
        case XR_SESSION_STATE_STOPPING:
            xrEndSession(sState.session);
            sState.sessionRunning = false;
            break;
        case XR_SESSION_STATE_EXITING:
            // The player quit from the headset's own menu (Meta's Quit), or its software was closed. Close the game too,
            // like the menu's Quit: it would carry on on the monitor, unseen
            sState.sessionRunning = false;
            VR_LOG_INFO("Quit from the headset's own menu: closing the game");
            Ship::Context::GetInstance()->GetWindow()->Close();
            break;
        case XR_SESSION_STATE_LOSS_PENDING:
            HeadsetGone();
            break;
        default:
            break;
    }
#ifdef VR_STANDALONE
    UpdateLive();
#endif
}

void PollEvents() {
    XrEventDataBuffer event = { XR_TYPE_EVENT_DATA_BUFFER };
    while (xrPollEvent(sState.instance, &event) == XR_SUCCESS) {
#ifdef VR_STANDALONE
        sRoom.HandleEvent(event);
        if (sEyes.HandleEvent(event)) {
            sOutside.RoomMoved();
        }
#endif
        switch (event.type) {
            case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED:
                HandleSessionStateChange(*reinterpret_cast<XrEventDataSessionStateChanged*>(&event));
                break;
            case XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB:
                sState.refreshRate =
                    reinterpret_cast<XrEventDataDisplayRefreshRateChangedFB*>(&event)->toDisplayRefreshRate;
                VR_LOG_INFO("Display refresh rate now %.1f", sState.refreshRate);
                break;
            case XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED:
                for (const auto& hand : sState.hands) {
                    XrInteractionProfileState profile = { XR_TYPE_INTERACTION_PROFILE_STATE };
                    if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(sState.session, hand.path, &profile)) &&
                        profile.interactionProfile != XR_NULL_PATH) {
                        char name[XR_MAX_PATH_LENGTH] = {};
                        uint32_t length = 0;
                        xrPathToString(sState.instance, profile.interactionProfile, sizeof(name), &length, name);
                        VR_LOG_INFO("Controller in use: %s", name);
                    }
                }
                break;
            case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING:
                HeadsetGone();
                break;
            default:
                break;
        }
        event = { XR_TYPE_EVENT_DATA_BUFFER };
    }
}

bool MakeSwapchain(Swapchain& sc, int64_t format, int32_t width, int32_t height, const char* what) {
    sc.width = width;
    sc.height = height;
    XrSwapchainCreateInfo info = { XR_TYPE_SWAPCHAIN_CREATE_INFO };
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    info.format = format;
    info.sampleCount = 1;
    info.width = width;
    info.height = height;
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    if (!XrCheck(xrCreateSwapchain(sState.session, &info, &sc.handle), what)) {
        return false;
    }
    uint32_t imageCount = 0;
    xrEnumerateSwapchainImages(sc.handle, 0, &imageCount, nullptr);
    sc.images.assign(imageCount, { Graphics::kImageType });
    xrEnumerateSwapchainImages(sc.handle, imageCount, &imageCount,
                               reinterpret_cast<XrSwapchainImageBaseHeader*>(sc.images.data()));
    VR_LOG_INFO("%s: %dx%d, %u images", what, width, height, imageCount);
    return true;
}

bool CreateSwapchains() {
    uint32_t viewCount = 0;
    xrEnumerateViewConfigurationViews(sState.instance, sState.systemId, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0,
                                      &viewCount, nullptr);
    if (viewCount != kEyeCount) {
        VR_LOG_ERROR("Unexpected view count %u", viewCount);
        return false;
    }
    std::array<XrViewConfigurationView, kEyeCount> configViews;
    configViews.fill({ XR_TYPE_VIEW_CONFIGURATION_VIEW });
    xrEnumerateViewConfigurationViews(sState.instance, sState.systemId, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
                                      kEyeCount, &viewCount, configViews.data());

    uint32_t formatCount = 0;
    xrEnumerateSwapchainFormats(sState.session, 0, &formatCount, nullptr);
    std::vector<int64_t> formats(formatCount);
    xrEnumerateSwapchainFormats(sState.session, formatCount, &formatCount, formats.data());
    const int64_t format = sState.gfx.ChooseFormat(formats);
    if (format == 0) {
        VR_LOG_ERROR("No usable swapchain format");
        return false;
    }

    const float resolutionScale = (std::clamp)(CVarGetFloat(kCvarResolutionScale, 1.0f), 0.5f, 1.5f);
    for (uint32_t eye = 0; eye < kEyeCount; eye++) {
        if (!MakeSwapchain(sState.swapchains[eye], format,
                           (int32_t)(configViews[eye].recommendedImageRectWidth * resolutionScale),
                           (int32_t)(configViews[eye].recommendedImageRectHeight * resolutionScale),
                           eye == 0 ? "Left eye swapchain" : "Right eye swapchain")) {
            return false;
        }
    }
    return MakeSwapchain(sState.panel, format, kPanelWidthPx, kPanelHeightPx, "Menu panel swapchain");
}

void QueryRefreshRate() {
    PFN_xrGetDisplayRefreshRateFB getRefreshRate = nullptr;
    xrGetInstanceProcAddr(sState.instance, "xrGetDisplayRefreshRateFB", (PFN_xrVoidFunction*)&getRefreshRate);
    if (getRefreshRate != nullptr) {
        float rate = 0.0f;
        if (XR_SUCCEEDED(getRefreshRate(sState.session, &rate)) && rate > 0.0f) {
            sState.refreshRate = rate;
            sState.refreshRateTold = true;
        }
    }

    PFN_xrEnumerateDisplayRefreshRatesFB enumerateRates = nullptr;
    xrGetInstanceProcAddr(sState.instance, "xrEnumerateDisplayRefreshRatesFB", (PFN_xrVoidFunction*)&enumerateRates);
    xrGetInstanceProcAddr(sState.instance, "xrRequestDisplayRefreshRateFB",
                          (PFN_xrVoidFunction*)&sState.requestRefreshRate);
    if (enumerateRates != nullptr) {
        uint32_t count = 0;
        enumerateRates(sState.session, 0, &count, nullptr);
        sState.supportedRefreshRates.resize(count);
        enumerateRates(sState.session, count, &count, sState.supportedRefreshRates.data());
    }
    VR_LOG_INFO("Display refresh rate %.1f, %zu rates to choose from", sState.refreshRate,
                sState.supportedRefreshRates.size());
}

// Requests the refresh rate chosen in the menu, picking the closest one the headset supports
void ApplyRefreshRate() {
    const int32_t wanted = CVarGetInteger(kCvarRefreshRate, kDefaultRefreshRate);
    // The runtime ignores requests made before the session has focus
    if (sState.sessionState != XR_SESSION_STATE_FOCUSED || wanted == sState.appliedRefreshRate ||
        sState.requestRefreshRate == nullptr || sState.supportedRefreshRates.empty()) {
        return;
    }
    sState.appliedRefreshRate = wanted;
    float best = sState.supportedRefreshRates.front();
    for (float rate : sState.supportedRefreshRates) {
        if (fabsf(rate - wanted) < fabsf(best - wanted)) {
            best = rate;
        }
    }
    if (XrCheck(sState.requestRefreshRate(sState.session, best), "xrRequestDisplayRefreshRateFB")) {
        VR_LOG_INFO("Requested %.0f Hz", best);
    }
}

// Places the menu panel in front of the player, upright and facing them
void PlacePanel() {
    const XrPosef& a = sState.views[0].pose;
    const XrPosef& b = sState.views[1].pose;
    const XrVector3f head = { (a.position.x + b.position.x) * 0.5f, (a.position.y + b.position.y) * 0.5f,
                              (a.position.z + b.position.z) * 0.5f };
    const XrVector3f forward = Rotate(a.orientation, { 0.0f, 0.0f, -1.0f });
    const float yaw = atan2f(-forward.x, -forward.z);
    sState.panelPose.orientation = { 0.0f, sinf(yaw * 0.5f), 0.0f, cosf(yaw * 0.5f) };
    sState.panelPose.position = { head.x - sinf(yaw) * kPanelDistanceM, head.y - 0.15f,
                                  head.z - cosf(yaw) * kPanelDistanceM };
}

// For tests with nobody in the headset: puts the eyes where they are when a head looks straight ahead
void LookAhead() {
    const XrVector3f& left = sState.views[0].pose.position;
    const XrVector3f& right = sState.views[1].pose.position;
    const float x = right.x - left.x, y = right.y - left.y, z = right.z - left.z;
    const float half = sqrtf(x * x + y * y + z * z) * 0.5f;
    sState.views[0].pose = { { 0.0f, 0.0f, 0.0f, 1.0f }, { -half, 0.0f, 0.0f } };
    sState.views[1].pose = { { 0.0f, 0.0f, 0.0f, 1.0f }, { half, 0.0f, 0.0f } };
}

// Draws the Starship menus into the panel swapchain
void RenderPanel() {
    if (!sState.gfx.BeginPanel(kPanelWidthPx, kPanelHeightPx)) {
        return;
    }
    auto gui = Ship::Context::GetInstance()->GetWindow()->GetGui();
    sState.menuDrawing = true;
    gui->DrawPanel((float)kPanelWidthPx, (float)kPanelHeightPx, sState.pointerValid ? sState.pointerX : -FLT_MAX,
                   sState.pointerValid ? sState.pointerY : -FLT_MAX, sState.pointerDown, sState.pointerWheel);
    sState.menuDrawing = false;

    sState.gfx.EndPanel();
    DrawToSwapchain(sState.panel, [](Graphics::Image& image) { sState.gfx.CopyPanel(image); });
}

Fast::VREyeParams MakeEyeParams(const XrView& view) {
    const float worldScale = (std::max)(1.0f, sCurWorldScale);
    // The screen keeps the same apparent size at any distance
    const float screenHeight = CVarGetFloat(kCvarScreenHeight, kDefaultScreenHeight);

    const bool hud = InGameplay();
    const float screenDistance = hud ? kHudDistance : kScreenDistance;

    // Move each eye towards or away from the middle of the two
    const float spacing = sCurEyeSpacing;
    XrPosef pose = view.pose;
    const XrVector3f& a = sState.views[0].pose.position;
    const XrVector3f& b = sState.views[1].pose.position;
    const XrVector3f mid = { (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f };
    pose.position = { mid.x + (pose.position.x - mid.x) * spacing, mid.y + (pose.position.y - mid.y) * spacing,
                      mid.z + (pose.position.z - mid.z) * spacing };

    // In the game world, head movement goes at the same scale as the eye spacing: with the eyes 3x apart the world
    // looks 3x smaller, so a step moves you 3x as far through it. (The HUD and menus keep the room's own scale)
    XrPosef worldPose = view.pose;
    worldPose.position = { view.pose.position.x * spacing, view.pose.position.y * spacing,
                           view.pose.position.z * spacing };

    Fast::VREyeParams params = {};
    PoseToViewMatrix(worldPose, worldScale, params.view);
    if (sState.cameraRollDeg != 0.0f && CVarGetInteger(kCvarLevelHorizon, 1)) {
        // Rotate the game's view back around its forward axis before applying the head pose
        const float phi = -sState.cameraRollDeg * kPi / 180.0f;
        const float c = cosf(phi), s = sinf(phi);
        float unroll[4][4] = { { c, s, 0, 0 }, { -s, c, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
        float eyeView[4][4];
        memcpy(eyeView, params.view, sizeof(eyeView));
        Fast::Interpreter::MatrixMul(params.view, unroll, eyeView);
    }
    // The 2D screen is fixed in the room, straight ahead of where the player faced when recentering
    PoseToViewMatrix(pose, 1.0f, params.screenView);
    params.tanLeft = tanf(view.fov.angleLeft);
    params.tanRight = tanf(view.fov.angleRight);
    params.tanUp = tanf(view.fov.angleUp);
    params.tanDown = tanf(view.fov.angleDown);
    params.screenHalfHeight = screenHeight * 0.5f * screenDistance / kScreenSizeDistance;
    params.screenHalfWidth = params.screenHalfHeight * 4.0f / 3.0f;
    params.screenDistance = screenDistance;
    params.screenDepth = 0.02f;
    return params;
}

} // namespace

bool Init(void* device, void* context) {
    if (!sState.gfx.Open(device, context)) {
        return false;
    }

    uint32_t extensionCount = 0;
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &extensionCount, nullptr))) {
        VR_LOG_ERROR("No OpenXR runtime (is SteamVR installed?)");
        return false;
    }
    std::vector<XrExtensionProperties> extensions(extensionCount, { XR_TYPE_EXTENSION_PROPERTIES });
    xrEnumerateInstanceExtensionProperties(nullptr, extensionCount, &extensionCount, extensions.data());
    if (!HasExtension(extensions, Graphics::kExtension)) {
        VR_LOG_ERROR("The OpenXR runtime has no %s support", Graphics::kName);
        return false;
    }

    std::vector<const char*> enabled = { Graphics::kExtension };
    if (HasExtension(extensions, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME)) {
        enabled.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    }
    if (HasExtension(extensions, XR_BD_CONTROLLER_INTERACTION_EXTENSION_NAME)) {
        enabled.push_back(XR_BD_CONTROLLER_INTERACTION_EXTENSION_NAME);
    }
    if (HasExtension(extensions, kFrameControllerExtension)) {
        enabled.push_back(kFrameControllerExtension);
        sState.frameControllers = true;
    }
#ifdef VR_STANDALONE
    sRoom.AddExtensions(extensions, enabled);
#endif
#ifdef __ANDROID__
    enabled.push_back(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME);
    if (HasExtension(extensions, "XR_KHR_convert_timespec_time")) { // @ar: for the times of the headset's cameras
        enabled.push_back("XR_KHR_convert_timespec_time");
    }
    const bool hasPerfSettings = HasExtension(extensions, XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    if (hasPerfSettings) {
        enabled.push_back(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    }
#endif

    XrInstanceCreateInfo instanceInfo = { XR_TYPE_INSTANCE_CREATE_INFO };
    instanceInfo.next = sState.gfx.InstanceInfo();
    strcpy(instanceInfo.applicationInfo.applicationName, "Starship Co-op VR");
    strcpy(instanceInfo.applicationInfo.engineName, "libultraship");
    instanceInfo.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    instanceInfo.enabledExtensionCount = (uint32_t)enabled.size();
    instanceInfo.enabledExtensionNames = enabled.data();
    if (!XrCheck(xrCreateInstance(&instanceInfo, &sState.instance), "xrCreateInstance")) {
        return false;
    }

    XrSystemGetInfo systemInfo = { XR_TYPE_SYSTEM_GET_INFO };
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (!XrCheck(xrGetSystem(sState.instance, &systemInfo, &sState.systemId), "xrGetSystem")) {
        Shutdown();
        return false;
    }

    if (!sState.gfx.CheckRequirements(sState.instance, sState.systemId)) {
        Shutdown();
        return false;
    }

    XrSessionCreateInfo sessionInfo = { XR_TYPE_SESSION_CREATE_INFO };
    sessionInfo.next = sState.gfx.SessionInfo();
    sessionInfo.systemId = sState.systemId;
    if (!XrCheck(xrCreateSession(sState.instance, &sessionInfo, &sState.session), "xrCreateSession")) {
        Shutdown();
        return false;
    }

    XrReferenceSpaceCreateInfo spaceInfo = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    spaceInfo.poseInReferenceSpace.orientation.w = 1.0f;
    if (!XrCheck(xrCreateReferenceSpace(sState.session, &spaceInfo, &sState.localSpace), "xrCreateReferenceSpace") ||
        !sState.gfx.Start() || !CreateSwapchains() || !CreateActions()) {
        Shutdown();
        return false;
    }
    QueryRefreshRate();
#ifdef VR_STANDALONE
    sRoom.Start(sState.instance, sState.systemId, sState.session, sState.frameControllers);
    sOutside.Start(sState.session);
    sEyes.Start(sState.instance, sState.session);
#endif
#ifdef __ANDROID__
    if (hasPerfSettings) {
        // The game and its audio run on the processor: keep the clocks up, so neither stalls
        PFN_xrPerfSettingsSetPerformanceLevelEXT setLevel = nullptr;
        xrGetInstanceProcAddr(sState.instance, "xrPerfSettingsSetPerformanceLevelEXT", (PFN_xrVoidFunction*)&setLevel);
        if (setLevel != nullptr) {
            setLevel(sState.session, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
            setLevel(sState.session, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
        }
    }
#endif
    CreateVirtualGamepad();

    sState.views.fill({ XR_TYPE_VIEW });
    sState.initialized = true;
    HideMonitorMenu(); // always starts closed, even if it was open when the game was last closed
    // "Menubar Controller Navigation" lets a gamepad open the monitor's menu, and takes all gamepads away from the game
    // while it's open: one press of another player's View button would stop everybody, the headset's player included. In
    // VR it does nothing
    Ship::Context::GetInstance()->GetWindow()->GetGui()->TurnOffGamepadMenu();
    VR_LOG_INFO("OpenXR started%s", sState.frameControllers ? " (Steam Frame controllers known)" : "");
    return true;
}

void Shutdown() {
    if (sState.menuOpen) {
        Ship::Context::GetInstance()->GetWindow()->GetGui()->ClosePanel();
    }
    if (sState.virtualJoystick != nullptr) {
        SDL_JoystickClose(sState.virtualJoystick);
        SDL_JoystickDetachVirtual(sState.virtualJoystickId);
    }
    for (auto& sc : sState.swapchains) {
        if (sc.handle != XR_NULL_HANDLE) {
            xrDestroySwapchain(sc.handle);
        }
    }
    if (sState.panel.handle != XR_NULL_HANDLE) {
        xrDestroySwapchain(sState.panel.handle);
    }
    if (sState.aimSpace != XR_NULL_HANDLE) {
        xrDestroySpace(sState.aimSpace);
    }
    for (XrSpace space : sState.holdSpaces) {
        if (space != XR_NULL_HANDLE) {
            xrDestroySpace(space);
        }
    }
#ifdef VR_STANDALONE
    sLive.Stop();
    sEyes.Stop();
    sOutside.Stop();
    sRoom.Stop();
#endif
    if (sState.localSpace != XR_NULL_HANDLE) {
        xrDestroySpace(sState.localSpace);
    }
    if (sState.session != XR_NULL_HANDLE) {
        xrDestroySession(sState.session);
    }
    if (sState.instance != XR_NULL_HANDLE) {
        xrDestroyInstance(sState.instance);
    }
    sState.gfx.Stop();
    sState = State{};
}

bool IsActive() {
    return sState.initialized;
}

void BeginGameFrame() {
    sState.cameraRollDeg = 0.0f;
}

void EndGameFrame() {
#ifdef VR_STANDALONE
    // While the game goes on, the miniature only stays hidden from the player as long as they can see it on a tablet. And in the
    // next level it's there again
    if (sRoom.Hidden() && !VR_PhotoPause() && !(VR_InLevel() && sLive.Shown())) {
        sRoom.Hide(false);
    }
    sRoom.Step();
    sOutside.Step(sRoom.Showing() == Fast::VRShow::Miniature);
    sLive.Step(sOutside.Places());
    UpdateLive();
#endif
}

bool OutsideReady() {
#ifdef VR_STANDALONE
    return sOutside.Ready();
#else
    return false;
#endif
}

void SetUpOutside() {
#ifdef VR_STANDALONE
    if (sOutside.Available()) {
        sOutside.SetUp();
    }
#endif
}

bool OutsideUseful() {
#ifdef VR_STANDALONE
    // (the live view needs the places only when the headset's cameras can't find the markers)
    return !sLive.On() || (sEyes.Now() == Eyes::State::Denied) || (sEyes.Now() == Eyes::State::None);
#else
    return false;
#endif
}

const char* OutsideText() {
#ifdef VR_STANDALONE
    return sOutside.Text();
#else
    return "";
#endif
}

bool HasRoom() {
#ifdef VR_STANDALONE
    return sState.initialized && sRoom.Available();
#else
    return false;
#endif
}

void PutRoomBack() {
#ifdef VR_STANDALONE
    Room::PutBack();
#endif
}

uint32_t GetRefreshRate() {
    return (uint32_t)(std::max)(30L, std::lround(sState.refreshRate));
}

bool MenuOpen() {
    return sState.initialized && sState.menuOpen;
}

void OpenMenu() {
    if (sState.initialized && !sState.menuOpen) {
        sState.menuToggleRequested = true;
    }
}

void CloseMenu() {
    // (not when a question is answered on the monitor)
    if (sState.menuDrawing) {
        sState.menuCloseRequested = true;
    }
}

void MenuHovers(bool something) {
    if (sState.menuDrawing) {
        sState.menuHovers = something;
    }
}

void ShowNote(double seconds) {
    using Clock = std::chrono::steady_clock;
    if (!sState.initialized || (sState.menuOpen && !sState.menuForNote)) {
        return;
    }
    sState.noteUntil = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
    if (!sState.menuOpen && (seconds > 0.0)) {
        sState.menuForNote = true;
        sState.menuToggleRequested = true;
    }
}

int32_t VirtualGamepadId() {
    return sState.initialized ? (int32_t)sState.virtualJoystickId : -1;
}

void SetAutoResolutionScale(float scale) {
    sAutoResolutionScale = (std::clamp)(scale, 0.5f, 1.0f);
}

void* GetMirrorTexture(int* width, int* height) {
    return sState.gfx.MirrorTexture(width, height);
}

// How long the processor has really worked on this thread so far, in milliseconds
static double ThreadWork() {
#ifdef __ANDROID__
    timespec cpu = {};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu);
    return cpu.tv_sec * 1000.0 + cpu.tv_nsec / 1.0e6;
#else
    return 0.0;
#endif
}

void TimePart(Part part) {
    using Clock = std::chrono::steady_clock;
    static const bool sOn = getenv("STARSHIP_COOP_TEST_TIMES") != nullptr;
    if (!sOn) {
        return;
    }
    constexpr int kParts = (int)Part::Count;
    static Clock::time_point sLast, sSecond;
    static double sSum[kParts], sMost[kParts], sWork = 0.0;
    static int sPictures = 0;
    static bool sIsShown = false;
    const auto now = Clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - sLast).count();
    sLast = now;
    sSum[(int)part] += ms;
    sMost[(int)part] = (std::max)(sMost[(int)part], ms);
    if (part == Part::Finish) {
        sPictures += sIsShown;
        sIsShown = false;
    } else if (part == Part::RightEye) {
        sIsShown = true; // (the eyes are only drawn if the headset shows the picture)
    }
    const double second = std::chrono::duration<double>(now - sSecond).count();
    if ((part != Part::Finish) || (second < 1.0)) {
        return;
    }
    const double work = ThreadWork();
    if (second < 2.0) { // (otherwise there was a pause, or it's the first picture)
        VR_LOG_INFO("[cooptimes] %.0f pictures/s; ms a second (longest): step %.0f (%.1f) between %.0f (%.1f) "
                    "wait %.0f (%.1f) left %.0f (%.1f) right %.0f (%.1f) finish %.0f (%.1f); working %.0f",
                    sPictures / second, sSum[0] / second, sMost[0], sSum[1] / second, sMost[1], sSum[2] / second,
                    sMost[2], sSum[3] / second, sMost[3], sSum[4] / second, sMost[4], sSum[5] / second, sMost[5],
                    (work - sWork) / second);
    }
    sWork = work;
    sSecond = now;
    sPictures = 0;
    std::fill(std::begin(sSum), std::end(sSum), 0.0);
    std::fill(std::begin(sMost), std::end(sMost), 0.0);
}

#ifdef VR_STANDALONE
// @ar: The miniature as the camera beside the table sees it, for a picture with the player and their room (VROutside.h)
static void DrawFromOutside(Fast::Interpreter* interpreter, Gfx* commands,
                            const std::unordered_map<Mtx*, MtxF>& mtxReplacements, XrTime time) {
    const Fast::VREyeParams params = sRoom.Eye(sOutside.View(), true);
    const uint32_t msaaLevel = interpreter->mMsaaLevel;
    interpreter->SetVREye(&params);
    interpreter->mGameWindowViewport = { 0, 0, 1, 1 };
    interpreter->mCurDimensions.width = Outside::kWidth;
    interpreter->mCurDimensions.height = Outside::kHeight;
    interpreter->mCurDimensions.internal_mul = 1.0f;
    // (it's so large that its edges get smooth when the tool makes it smaller. With anti-aliasing it would need a lot
    // of memory)
    interpreter->SetMsaaLevel(1);
    interpreter->StartFrame();
    std::unordered_map<Mtx*, MtxF> matrices = mtxReplacements;
    FrameInterpolation_LeaveOut(matrices);
    interpreter->Run(commands, matrices);
    std::vector<uint8_t> pixels =
        sState.gfx.ReadPicture(interpreter->mGfxFrameBuffer, Outside::kWidth, Outside::kHeight);
    interpreter->SetVREye(nullptr);
    interpreter->SetMsaaLevel(msaaLevel);

    // For the tool, to check with: where the player's head and hands are
    nlohmann::json facts = { { "miniature", sRoom.Facts() }, { "hands", nlohmann::json::array() } };
    const XrVector3f head = Between(sState.views[0].pose, sState.views[1].pose);
    facts["head"] = { head.x, head.y, head.z };
    for (XrSpace hand : sState.holdSpaces) {
        XrSpaceLocation at = { XR_TYPE_SPACE_LOCATION };
        if ((hand != XR_NULL_HANDLE) && XR_SUCCEEDED(xrLocateSpace(hand, sState.localSpace, time, &at)) &&
            (at.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
            facts["hands"].push_back({ at.pose.position.x, at.pose.position.y, at.pose.position.z });
        }
    }
    sOutside.Save(std::move(pixels), std::move(facts));
}
#endif

void GameSound(const int16_t* samples, int frames, int channels) {
#ifdef VR_STANDALONE
    sLive.Sound(samples, frames, channels);
#endif
}

void DrawLive(Fast::Interpreter* interpreter, Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtxReplacements,
              std::chrono::steady_clock::time_point time) {
#ifdef VR_STANDALONE
    sLive.Listen(); // (the tablet may have moved since the step began)
    const float share = sRoom.Share();
    if (!Worn() || !sLive.Watching() || (sRoom.Showing() != Fast::VRShow::Miniature) || (share <= 0.0f)) {
        sLive.Nothing();
        return;
    }
    if (!sLive.Next() || !sLive.Ready()) {
        return;
    }
    const auto began = std::chrono::steady_clock::now();
    XrView view = { XR_TYPE_VIEW };
    view.pose = sOutside.InLocal(sLive.Camera());
    view.fov = sLive.Fov();
    const Fast::VREyeParams params = sRoom.Eye(view, true);
    const int64_t when = std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count();

    Fast::GfxRenderingAPI* const api = interpreter->GetCurrentRenderingAPI();
    if (sLive.pictures == 0) {
        sLive.pictures = api->CreateFramebuffer();
        sLive.picturesResolved = api->CreateFramebuffer();
    }
    const auto useItsOwn = [&] {
        std::swap(interpreter->mVrGameFb, sLive.pictures);
        std::swap(interpreter->mVrGameFbMsaaResolved, sLive.picturesResolved);
    };
    const auto savedViewport = interpreter->mGameWindowViewport;
    const auto savedDimensions = interpreter->mCurDimensions;
    useItsOwn();
    interpreter->SetVREye(&params);
    interpreter->mGameWindowViewport = { 0, 0, 1, 1 };
    interpreter->mCurDimensions.width = sLive.Width();
    interpreter->mCurDimensions.height = sLive.Height();
    interpreter->mCurDimensions.internal_mul = 1.0f;
    interpreter->StartFrame();
    interpreter->Run(commands, mtxReplacements);
    sLive.Mark(when);
#ifdef __ANDROID__
    if (!sLive.Video().Picture((uint32_t)interpreter->mGfxFrameBuffer, share, when)) {
        sLive.LeftOut();
    }
#else
    sLive.Video().Pixels(sState.gfx.ReadPicture(interpreter->mGfxFrameBuffer, sLive.Width(), sLive.Height()), share, when);
#endif
    interpreter->SetVREye(nullptr);
    useItsOwn();
    interpreter->mGameWindowViewport = savedViewport;
    interpreter->mCurDimensions = savedDimensions;
    api->EndFrame();
    sLive.Count(std::chrono::steady_clock::now() - began);
#endif
}

std::string LiveText() {
#ifdef VR_STANDALONE
    return sLive.Text(sEyes.Now(), sOutside.Ready());
#else
    return "";
#endif
}

bool RenderFrame(Fast::Interpreter* interpreter, Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtxReplacements) {
    PollEvents();

    // Keep the game ticking at a sane rate while the headset is not displaying us
    auto notShown = [](XrResult result) {
        if ((result == XR_ERROR_SESSION_LOST) || (result == XR_ERROR_INSTANCE_LOST)) {
            HeadsetGone();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1000 / 60));
        return false;
    };
    if (!sState.sessionRunning) {
        PauseWhileAway();
        return notShown(XR_SUCCESS);
    }

    XrFrameWaitInfo waitInfo = { XR_TYPE_FRAME_WAIT_INFO };
    XrFrameState frameState = { XR_TYPE_FRAME_STATE };
    XrResult result = xrWaitFrame(sState.session, &waitInfo, &frameState);
    TimePart(Part::Wait);
    if (!XrCheck(result, "xrWaitFrame")) {
        return notShown(result);
    }
    XrFrameBeginInfo beginInfo = { XR_TYPE_FRAME_BEGIN_INFO };
    result = xrBeginFrame(sState.session, &beginInfo);
    if (!XrCheck(result, "xrBeginFrame")) {
        return notShown(result);
    }

    ApplyRefreshRate();
    if (!sState.refreshRateTold && (frameState.predictedDisplayPeriod > 0)) {
        // @vrcoop: not every headset has 90 Hz. If the runtime doesn't tell, the time between its frames does
        sState.refreshRate = 1.0e9f / (float)frameState.predictedDisplayPeriod;
    }

    XrViewState viewState = { XR_TYPE_VIEW_STATE };
    XrViewLocateInfo locateInfo = { XR_TYPE_VIEW_LOCATE_INFO };
    locateInfo.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    locateInfo.displayTime = frameState.predictedDisplayTime;
    locateInfo.space = sState.localSpace;
    uint32_t viewCount = 0;
    xrLocateViews(sState.session, &locateInfo, &viewState, kEyeCount, &viewCount, sState.views.data());
    const auto headset = sState.views;
    // STARSHIP_COOP_TEST_VIEW=1 (see CoopTest.c): the game is drawn for a head that looks straight ahead, however the
    // headset lies. The pictures themselves stay in front of the headset
    static const bool sTestView = getenv("STARSHIP_COOP_TEST_VIEW") != nullptr;
    if (sTestView) {
        LookAhead();
    }

    const bool poseValid = (viewState.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT) != 0;
    const bool render = frameState.shouldRender && poseValid && viewCount == kEyeCount;

    UpdateInput(frameState.predictedDisplayTime);
    if (sState.menuToggleRequested) {
        sState.menuToggleRequested = false;
        sState.menuCloseRequested = false;
        sState.menuOpen = !sState.menuOpen;
        if (sState.menuOpen) {
            PlacePanel();
            sState.menuHovers = false;
            sState.pointerCounts = !sState.menuForNote;
            sState.pointerUpSince = std::chrono::steady_clock::now();
        } else {
            sState.menuForNote = false;
            Ship::Context::GetInstance()->GetWindow()->GetGui()->ClosePanel();
#ifdef VR_STANDALONE
            sOutside.MenuClosed();
            // While the button mapping's window waits for a button it keeps the controls from the game. It gives them back
            // when it's drawn again, and that doesn't happen here until the menu opens the next time
            constexpr int32_t kInputEditorBlock = 95237929; // (InputEditorWindow.cpp)
            Ship::Context::GetInstance()->GetControlDeck()->UnblockGameInput(kInputEditorBlock);
#endif
        }
        VR_LOG_INFO("Menu %s", sState.menuOpen ? "opened" : "closed");
    }

    // @ar: around the player (VR), or in their room (AR)
    using Fast::VRShow;
    VRShow show = VRShow::Around;
#ifdef VR_STANDALONE
    if (render) {
        sRoom.Picture(Between(sState.views[0].pose, sState.views[1].pose));
    }
    show = sRoom.Showing();
    sEyes.Step(sOutside.Stage(), frameState.predictedDisplayTime,
               [](const nlohmann::json& seen) { sLive.Seen(seen); });
#endif

    std::array<XrCompositionLayerProjectionView, kEyeCount> projectionViews;
    std::array<XrRect2Di, kEyeCount> parts; // of the swapchains' images that get the pictures
    if (render) {
        // The window's sizes come back for the monitor afterwards
        const auto savedViewport = interpreter->mGameWindowViewport;
        const auto savedDimensions = interpreter->mCurDimensions;
        for (uint32_t eye = 0; eye < kEyeCount; eye++) {
            Swapchain& sc = sState.swapchains[eye];
            Fast::VREyeParams params;
            XrExtent2Di size = { sc.width, sc.height };
            if (show == VRShow::Around) {
                params = MakeEyeParams(sState.views[eye]);
            }
#ifdef VR_STANDALONE
            else {
                params = sRoom.Eye(sState.views[eye]);
                if (show == VRShow::Window) { // (4:3, and never all of the image: see below)
                    size.width = (std::min)(sc.width, sc.height * 4 / 3 - 8) & ~7;
                    size.height = size.width * 3 / 4;
                }
            }
#endif
            // (in the middle of the image, so it makes no difference which of its ends is the upper one)
            parts[eye] = { { (sc.width - size.width) / 2, (sc.height - size.height) / 2 }, size };

            // Render the eye through the interpreter's offscreen game framebuffer
            interpreter->SetVREye(&params);
            interpreter->mGameWindowViewport = { 0, 0, 1, 1 };
            // (@vrcoop: Auto resolution can render the eyes smaller; the copy to the headset scales them up)
            interpreter->mCurDimensions.width = (std::max)(16u, (uint32_t)(size.width * sAutoResolutionScale));
            interpreter->mCurDimensions.height = (std::max)(16u, (uint32_t)(size.height * sAutoResolutionScale));
            interpreter->mCurDimensions.internal_mul = 1.0f;
            interpreter->StartFrame();
            interpreter->Run(commands, mtxReplacements);

            const uintptr_t picture = interpreter->mGfxFrameBuffer;
            if (sState.gfx.PrepareEye(picture, (int)interpreter->mCurDimensions.width,
                                      (int)interpreter->mCurDimensions.height, sc.width, sc.height)) {
#ifdef VR_STANDALONE
                if (show != VRShow::Around) {
                    sState.gfx.PlaceEye(parts[eye], show == VRShow::Miniature, sRoom.PlayersShare());
                }
#endif
                DrawToSwapchain(sc, [](Graphics::Image& image) { sState.gfx.CopyEye(image); });
                if (eye == 0) {
                    const float windowAspect =
                        (std::max)(0.5f, (float)interpreter->mGfxCurrentWindowDimensions.width /
                                             (std::max)(1u, interpreter->mGfxCurrentWindowDimensions.height));
                    sState.gfx.KeepMirror(picture, (float)sc.width / (float)sc.height, windowAspect);
                }
            }
            interpreter->SetVREye(nullptr);
#ifdef VR_STANDALONE
            if (eye == 0) {
                interpreter->GetCurrentRenderingAPI()->EndFrame(); // (the chip can start while the right eye is prepared)
            }
#endif

            projectionViews[eye] = { XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW };
            projectionViews[eye].pose = headset[eye].pose;
            projectionViews[eye].fov = headset[eye].fov;
            projectionViews[eye].subImage.swapchain = sc.handle;
            projectionViews[eye].subImage.imageRect = { { 0, 0 }, { sc.width, sc.height } };
            TimePart((eye == 0) ? Part::LeftEye : Part::RightEye);
        }
#ifdef VR_STANDALONE
        if (sOutside.Due()) {
            DrawFromOutside(interpreter, commands, mtxReplacements, frameState.predictedDisplayTime);
        }
#endif
        interpreter->mGameWindowViewport = savedViewport;
        interpreter->mCurDimensions = savedDimensions;
        if (sState.menuOpen) {
            RenderPanel();
        }
#ifdef VR_STANDALONE
        interpreter->GetCurrentRenderingAPI()->EndFrame(); // (with a monitor, its own frame does this)
#endif
    }

    // What the headset shows, from the back to the front
    std::array<const XrCompositionLayerBaseHeader*, 5> layers;
    uint32_t layerCount = 0;
    auto addLayer = [&](const void* layer) { layers[layerCount++] = (const XrCompositionLayerBaseHeader*)layer; };

    XrCompositionLayerProjection layer = { XR_TYPE_COMPOSITION_LAYER_PROJECTION };
    layer.space = sState.localSpace;
    layer.viewCount = kEyeCount;
    layer.views = projectionViews.data();
#ifdef VR_STANDALONE
    if (sRoom.Layer() != nullptr) {
        addLayer(sRoom.Layer());
    }
#endif
    std::array<XrCompositionLayerQuad, kEyeCount> windowLayers;
    if (show != VRShow::Window) {
        if (show == VRShow::Miniature) {
            layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        }
        addLayer(&layer);
    }
#ifdef VR_STANDALONE
    else if (render) {
        if (sRoom.BlendMode() != XR_ENVIRONMENT_BLEND_MODE_OPAQUE) {
            // A picture of the whole view with nothing in it, so that the room shows: from the part of the eyes' images that
            // the window leaves empty
            for (uint32_t eye = 0; eye < kEyeCount; eye++) {
                const XrOffset2Di free = parts[eye].offset; // (as much on the other side)
                XrRect2Di& rect = projectionViews[eye].subImage.imageRect;
                if (free.y >= free.x) {
                    rect.extent.height = (std::max)(free.y / 2, 1);
                } else {
                    rect.extent.width = (std::max)(free.x / 2, 1);
                }
            }
            layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            addLayer(&layer);
        }
        for (uint32_t eye = 0; eye < kEyeCount; eye++) {
            XrCompositionLayerQuad& quad = windowLayers[eye];
            quad = { XR_TYPE_COMPOSITION_LAYER_QUAD };
            quad.space = sState.localSpace;
            quad.eyeVisibility = (eye == 0) ? XR_EYE_VISIBILITY_LEFT : XR_EYE_VISIBILITY_RIGHT;
            quad.subImage.swapchain = sState.swapchains[eye].handle;
            quad.subImage.imageRect = parts[eye];
            if (sRoom.Window(quad, parts[eye].extent.height)) {
                addLayer(&quad);
            }
        }
    }
#endif

    XrCompositionLayerQuad panelLayer = { XR_TYPE_COMPOSITION_LAYER_QUAD };
    panelLayer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    panelLayer.space = sState.localSpace;
    panelLayer.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    panelLayer.subImage.swapchain = sState.panel.handle;
    panelLayer.subImage.imageRect = { { 0, 0 }, { sState.panel.width, sState.panel.height } };
    panelLayer.pose = sState.panelPose;
    panelLayer.size = { kPanelWidthM, kPanelHeightM };

    if (sState.menuOpen) {
        addLayer(&panelLayer);
    }

    XrFrameEndInfo endInfo = { XR_TYPE_FRAME_END_INFO };
    endInfo.displayTime = frameState.predictedDisplayTime;
    endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
#ifdef VR_STANDALONE
    endInfo.environmentBlendMode = sRoom.BlendMode();
#endif
    endInfo.layerCount = render ? layerCount : 0;
    endInfo.layers = layers.data();
    XrCheck(xrEndFrame(sState.session, &endInfo), "xrEndFrame");
    TimePart(Part::Finish);
    return render;
}

} // namespace VR

// The game asks while it draws: true while it draws for the headset (not for the monitor's players)
extern "C" bool gVrBuildingMonitor;
extern "C" bool VR_IsActive(void) {
    return VR::IsActive() && !gVrBuildingMonitor;
}

extern "C" void VR_SetCameraRoll(float degrees) {
    if (!gVrBuildingMonitor) {
        VR::sState.cameraRollDeg = degrees;
    }
}

// Tangent of the angle from the middle of the 2D screen to its top edge
extern "C" float VR_ScreenHalfHeightTan(void) {
    return CVarGetFloat(VR::kCvarScreenHeight, VR::kDefaultScreenHeight) * 0.5f / VR::kScreenSizeDistance;
}

extern "C" int32_t VR_VirtualGamepadId(void) {
    return VR::VirtualGamepadId();
}

extern "C" bool VR_MenuOpen(void) {
    return VR::MenuOpen();
}

extern "C" bool VR_PhotoButton(void) {
    return std::exchange(VR::sState.photoButton, false);
}

extern "C" bool VR_MiniatureCamera(float* x, float* y, float* z) {
#ifdef VR_STANDALONE
    if (VR::sLive.Watching()) {
        const XrVector3f at = VR::sRoom.InMiniature(VR::sOutside.InLocal(VR::sLive.Camera()).position);
        *x = at.x;
        *y = at.y;
        *z = at.z;
        return true;
    }
#endif
    return false;
}

extern "C" int32_t VR_Showing(void) {
#ifdef VR_STANDALONE
    return (int32_t)VR::sRoom.Showing();
#else
    return VR_SHOWS_AROUND;
#endif
}

extern "C" void VR_SetMiniatureShare(float share) {
#ifdef VR_STANDALONE
    VR::sRoom.SetGameShare(share);
#endif
}

extern "C" void VR_MiniatureViewer(float* x, float* y, float* z) {
    XrVector3f at = {};
#ifdef VR_STANDALONE
    // (while a picture from outside is drawn, that's what everything faces)
    at = VR::sOutside.SeenByCamera() ? VR::sRoom.InMiniature(VR::sOutside.View().pose.position) : VR::sRoom.Viewer();
#endif
    *x = at.x;
    *y = at.y;
    *z = at.z;
}

#else

#include "port/handheld/Handheld.h"

extern "C" bool VR_IsActive(void) {
    return false;
}

extern "C" void VR_SetCameraRoll(float degrees) {
}

extern "C" float VR_ScreenHalfHeightTan(void) {
    return 1.0f;
}

extern "C" int32_t VR_VirtualGamepadId(void) {
    return -1;
}

// (@mobile: on a phone or tablet the game pauses while the menu is open, as in the headset)
extern "C" bool VR_MenuOpen(void) {
#ifdef HANDHELD
    return Handheld::MenuOpen();
#else
    return false;
#endif
}

extern "C" bool VR_PhotoButton(void) {
    return false;
}

extern "C" int32_t VR_Showing(void) {
    return VR_SHOWS_AROUND;
}

extern "C" void VR_SetMiniatureShare(float) {
}

extern "C" bool VR_MiniatureCamera(float*, float*, float*) {
    return false;
}

extern "C" void VR_MiniatureViewer(float* x, float* y, float* z) {
    *x = *y = *z = 0.0f;
}

namespace VR {
bool HasRoom() {
    return false;
}
void PutRoomBack() {
}
bool Init(void*, void*) {
    return false;
}
void Shutdown() {
}
bool IsActive() {
    return false;
}
uint32_t GetRefreshRate() {
    return 60;
}
void TimePart(Part) {
}
bool RenderFrame(Fast::Interpreter*, Gfx*, const std::unordered_map<Mtx*, MtxF>&) {
    return false;
}
void DrawLive(Fast::Interpreter*, Gfx*, const std::unordered_map<Mtx*, MtxF>&, std::chrono::steady_clock::time_point) {
}
void BeginGameFrame() {
}
void EndGameFrame() {
}
void* GetMirrorTexture(int*, int*) {
    return nullptr;
}
bool MenuOpen() {
    return VR_MenuOpen();
}
void OpenMenu() {
}
void CloseMenu() {
#ifdef HANDHELD
    Handheld::CloseMenu();
#endif
}
void ShowNote(double) {
}

void MenuHovers(bool) {
}
int32_t VirtualGamepadId() {
    return -1;
}

void SetAutoResolutionScale(float) {
}
} // namespace VR

#endif
