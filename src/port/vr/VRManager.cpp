// @vrcoop: VR the way Starship-VR draws it (SgtBilko76's Quest port, RionRage edition, tuned on the Steam Frame),
// ported from its Android VRManager (OpenGL ES) to Windows: OpenXR on libultraship's Direct3D 11 renderer, so the
// co-op game's renderer, post effects and lights draw the headset's pictures too. The headset is Player 1; the
// monitor shows the other players (Engine.cpp). Started with --vr.
#include "VRManager.h"

#if defined(_WIN32) && defined(ENABLE_VR)

#define NOMINMAX
#include <windows.h>
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <SDL2/SDL.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <thread>
#include <vector>

#include <Fast3D/interpreter.h>
#include <Context.h>
#include <window/gui/Gui.h>
#include <libultraship/bridge.h>

// The game's state (GameState in sf64thread.h); 7 is GSTATE_PLAY
extern "C" int32_t gGameState;
extern "C" int32_t VR_3DMode(void);
constexpr int32_t GSTATE_PLAY = 7;

static void VrLog(bool error, const char* format, ...) {
    char buf[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);
    if (error) {
        SPDLOG_ERROR("[VR] {}", buf);
    } else {
        SPDLOG_INFO("[VR] {}", buf);
    }
}
#define VR_LOG_INFO(...) VrLog(false, __VA_ARGS__)
#define VR_LOG_ERROR(...) VrLog(true, __VA_ARGS__)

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
constexpr int32_t kDefaultRefreshRate = 90;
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
    std::vector<XrSwapchainImageD3D11KHR> images;
};

struct Hand {
    XrPath path = XR_NULL_PATH;
};

// A texture to draw into: the copy source for a swapchain image, the menu, the monitor's copy of the left eye
struct Target {
    ID3D11Texture2D* tex = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    int w = 0, h = 0;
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
    bool menuToggleHeld = false;
    bool menuToggleRequested = false;
    bool menuCloseRequested = false; // once the pointer's button is let go
    bool menuDrawing = false;        // what is being drawn is the headset's menu, not the monitor's
    XrPosef panelPose = { { 0, 0, 0, 1 }, { 0, 0, -kPanelDistanceM } };
    bool pointerValid = false;
    float pointerX = 0.0f;
    float pointerY = 0.0f;
    bool pointerDown = false;
    float pointerWheel = 0.0f;

    // Refresh rate control (XR_FB_display_refresh_rate)
    PFN_xrRequestDisplayRefreshRateFB requestRefreshRate = nullptr;
    std::vector<float> supportedRefreshRates;
    int32_t appliedRefreshRate = 0;

    // Direct3D 11
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    ID3D11DeviceContext1* ctx1 = nullptr;
    ID3DDeviceContextState* ownState = nullptr;
    ID3D11VertexShader* blitVs = nullptr;
    ID3D11PixelShader* blitPs = nullptr;
    ID3D11Buffer* blitCb = nullptr;
    ID3D11SamplerState* smpLinear = nullptr;
    ID3D11SamplerState* smpPoint = nullptr;
    ID3D11RasterizerState* raster = nullptr;
    DXGI_FORMAT stageFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
    Target eyeStage;
    Target panelStage;
    Target mirror;
    bool mirrorValid = false;
};

State sState;

template <class T> void Release(T*& p) {
    if (p != nullptr) {
        p->Release();
        p = nullptr;
    }
}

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

// ---------------------------------------------------------------------------------------------------------------
// Direct3D 11: each finished picture (an eye, the menu panel) is drawn into a plain texture the size of the swapchain
// image, then copied into the image as is: an sRGB swapchain then reads the game's colours exactly as the monitor
// shows them. All of this runs in a pipeline state of its own, swapped in and out, so the renderer's own state is never
// disturbed.

const char kBlitHlsl[] = R"(
cbuffer P : register(b0) {
    float4 uvRect; // u0, v0, u1, v1 of the source picture
    float4 opts;   // x: 1 = alpha forced to 1
};
Texture2D src : register(t0);
SamplerState smp : register(s0);
struct V { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
V vs(uint id : SV_VertexID) {
    V o;
    float2 t = float2((id << 1) & 2, id & 2);
    o.pos = float4(t * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    o.uv = lerp(uvRect.xy, uvRect.zw, t);
    return o;
}
float4 ps(V i) : SV_Target {
    float4 c = src.Sample(smp, i.uv);
    if (opts.x > 0.5) {
        c.a = 1.0;
    }
    return c;
}
)";

struct BlitParams {
    float uvRect[4];
    float opts[4];
};

void TargetFree(Target& t) {
    Release(t.srv);
    Release(t.rtv);
    Release(t.tex);
    t.w = t.h = 0;
}

bool TargetMake(Target& t, int w, int h, DXGI_FORMAT format) {
    if ((t.tex != nullptr) && (t.w == w) && (t.h == h)) {
        return true;
    }
    TargetFree(t);
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = (UINT)w;
    td.Height = (UINT)h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = format;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(sState.dev->CreateTexture2D(&td, nullptr, &t.tex)) ||
        FAILED(sState.dev->CreateRenderTargetView(t.tex, nullptr, &t.rtv)) ||
        FAILED(sState.dev->CreateShaderResourceView(t.tex, nullptr, &t.srv))) {
        VR_LOG_ERROR("couldn't make a %dx%d texture", w, h);
        TargetFree(t);
        return false;
    }
    t.w = w;
    t.h = h;
    return true;
}

bool D3dInit() {
    ID3D11Device1* dev1 = nullptr;
    if (FAILED(sState.dev->QueryInterface(__uuidof(ID3D11Device1), (void**)&dev1)) ||
        FAILED(sState.ctx->QueryInterface(__uuidof(ID3D11DeviceContext1), (void**)&sState.ctx1))) {
        Release(dev1);
        VR_LOG_ERROR("Direct3D 11.1 is needed");
        return false;
    }
    D3D_FEATURE_LEVEL level = sState.dev->GetFeatureLevel();
    HRESULT hr = dev1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr,
                                                &sState.ownState);
    dev1->Release();
    if (FAILED(hr)) {
        VR_LOG_ERROR("couldn't make a pipeline state of its own");
        return false;
    }
    ID3DBlob* vsb = nullptr;
    ID3DBlob* psb = nullptr;
    ID3DBlob* err = nullptr;
    if (FAILED(D3DCompile(kBlitHlsl, sizeof(kBlitHlsl) - 1, "vrblit", nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vsb,
                          &err)) ||
        FAILED(D3DCompile(kBlitHlsl, sizeof(kBlitHlsl) - 1, "vrblit", nullptr, nullptr, "ps", "ps_4_0", 0, 0, &psb,
                          &err))) {
        VR_LOG_ERROR("blit shader: %s", err ? (const char*)err->GetBufferPointer() : "failed");
        Release(err);
        Release(vsb);
        Release(psb);
        return false;
    }
    sState.dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &sState.blitVs);
    sState.dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &sState.blitPs);
    vsb->Release();
    psb->Release();

    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(BlitParams);
    bd.Usage = D3D11_USAGE_DEFAULT;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    sState.dev->CreateBuffer(&bd, nullptr, &sState.blitCb);

    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    sState.dev->CreateSamplerState(&sd, &sState.smpLinear);
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sState.dev->CreateSamplerState(&sd, &sState.smpPoint);

    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    sState.dev->CreateRasterizerState(&rd, &sState.raster);

    return (sState.blitVs != nullptr) && (sState.blitPs != nullptr) && (sState.blitCb != nullptr) &&
           (sState.smpLinear != nullptr) && (sState.raster != nullptr);
}

void D3dShutdown() {
    TargetFree(sState.eyeStage);
    TargetFree(sState.panelStage);
    TargetFree(sState.mirror);
    Release(sState.raster);
    Release(sState.smpPoint);
    Release(sState.smpLinear);
    Release(sState.blitCb);
    Release(sState.blitPs);
    Release(sState.blitVs);
    Release(sState.ownState);
    Release(sState.ctx1);
}

// Draws the part uv (u0, v0, u1, v1) of src over the whole of rtv (w x h), in our own pipeline state
void Blit(ID3D11ShaderResourceView* src, ID3D11RenderTargetView* rtv, int w, int h, bool linear, bool forceAlpha,
          const float uv[4]) {
    if ((rtv == nullptr) || (src == nullptr) || (sState.ownState == nullptr)) {
        return;
    }
    ID3DDeviceContextState* prev = nullptr;
    sState.ctx1->SwapDeviceContextState(sState.ownState, &prev);
    ID3D11DeviceContext* c = sState.ctx;

    BlitParams p = { { uv[0], uv[1], uv[2], uv[3] }, { forceAlpha ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f } };
    c->UpdateSubresource(sState.blitCb, 0, nullptr, &p, 0, 0);
    D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    c->RSSetViewports(1, &vp);
    c->RSSetState(sState.raster);
    c->OMSetRenderTargets(1, &rtv, nullptr);
    c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    c->OMSetDepthStencilState(nullptr, 0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->IASetInputLayout(nullptr);
    c->VSSetShader(sState.blitVs, nullptr, 0);
    c->VSSetConstantBuffers(0, 1, &sState.blitCb);
    c->PSSetShader(sState.blitPs, nullptr, 0);
    c->PSSetConstantBuffers(0, 1, &sState.blitCb);
    c->PSSetShaderResources(0, 1, &src);
    ID3D11SamplerState* smp = linear ? sState.smpLinear : sState.smpPoint;
    c->PSSetSamplers(0, 1, &smp);
    c->Draw(3, 0);
    ID3D11ShaderResourceView* none = nullptr;
    c->PSSetShaderResources(0, 1, &none);
    ID3D11RenderTargetView* noRtv = nullptr;
    c->OMSetRenderTargets(1, &noRtv, nullptr);

    sState.ctx1->SwapDeviceContextState(prev, nullptr);
    Release(prev);
}

// The non-sRGB format of the same layout: what the copy source is drawn in
DXGI_FORMAT PlainFormat(int64_t f) {
    switch ((DXGI_FORMAT)f) {
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
            return DXGI_FORMAT_B8G8R8A8_UNORM;
        default:
            return DXGI_FORMAT_R8G8B8A8_UNORM;
    }
}

// Copies the finished stage texture into the next image of swapchain sc
void CopyToSwapchain(Swapchain& sc, Target& stage) {
    uint32_t imageIndex = 0;
    XrSwapchainImageAcquireInfo acquire = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    if (!XrCheck(xrAcquireSwapchainImage(sc.handle, &acquire, &imageIndex), "xrAcquireSwapchainImage")) {
        return;
    }
    XrSwapchainImageWaitInfo wait = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
    wait.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(sc.handle, &wait);
    sState.ctx->CopyResource(sc.images[imageIndex].texture, stage.tex);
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

void UpdateInput(XrTime time) {
    UpdateStereoSet();
    if (!sState.sessionRunning || sState.sessionState != XR_SESSION_STATE_FOCUSED) {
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

    // Left thumbstick click opens and closes the menu panel
    const bool menuToggle = GetBool(sState.thumbClickAction, left);
    if (menuToggle && !sState.menuToggleHeld) {
        sState.menuToggleRequested = true;
    }
    sState.menuToggleHeld = menuToggle;

    if (sState.menuOpen) {
        // The controllers drive the menu instead of the game
        ReleaseVirtualGamepad();
        UpdatePointer(time);
        sState.pointerDown = GetFloat(sState.triggerAction, right) > 0.5f || GetBool(sState.buttonA);
        sState.pointerWheel = fabsf(look.y) > 0.3f ? look.y * 0.5f : 0.0f;
        if (sState.menuCloseRequested && !sState.pointerDown) {
            sState.menuToggleRequested = true;
        }
        return;
    }

    // The controls of RionRage's Steam Frame edition: A: laser, B: bomb, triggers (and the Frame's bumpers): roll,
    // right / left grip: boost / brake, as well as right stick up / down, right stick click: view, D-pad right (or X
    // and Y): ROB. The virtual gamepad presses whatever gives those in the co-op game's default gamepad layout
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
    const bool rob = GetBool(sState.dpadRight) || GetBool(sState.buttonX) || GetBool(sState.buttonY);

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

void HandleSessionStateChange(const XrEventDataSessionStateChanged& event) {
    sState.sessionState = event.state;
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
            // (The headset is gone. The game carries on on the monitor)
            sState.sessionRunning = false;
            break;
        default:
            break;
    }
}

void PollEvents() {
    XrEventDataBuffer event = { XR_TYPE_EVENT_DATA_BUFFER };
    while (xrPollEvent(sState.instance, &event) == XR_SUCCESS) {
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
                sState.sessionRunning = false;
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
    sc.images.assign(imageCount, { XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR });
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

    // An sRGB swapchain lets the compositor decode the game's gamma-encoded colors correctly; the copy into it keeps
    // the values unchanged
    uint32_t formatCount = 0;
    xrEnumerateSwapchainFormats(sState.session, 0, &formatCount, nullptr);
    std::vector<int64_t> formats(formatCount);
    xrEnumerateSwapchainFormats(sState.session, formatCount, &formatCount, formats.data());
    int64_t format = 0;
    for (int64_t wanted : { (int64_t)DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, (int64_t)DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,
                            (int64_t)DXGI_FORMAT_R8G8B8A8_UNORM, (int64_t)DXGI_FORMAT_B8G8R8A8_UNORM }) {
        if ((format == 0) && (std::find(formats.begin(), formats.end(), wanted) != formats.end())) {
            format = wanted;
        }
    }
    if (format == 0) {
        VR_LOG_ERROR("No usable swapchain format");
        return false;
    }
    sState.stageFormat = PlainFormat(format);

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

// Draws the Starship menus into the panel swapchain
void RenderPanel() {
    if (!TargetMake(sState.panelStage, kPanelWidthPx, kPanelHeightPx, sState.stageFormat)) {
        return;
    }
    // In the renderer's own state, where ImGui draws next
    sState.ctx->OMSetRenderTargets(1, &sState.panelStage.rtv, nullptr);
    D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)kPanelWidthPx, (float)kPanelHeightPx, 0.0f, 1.0f };
    sState.ctx->RSSetViewports(1, &vp);
    const float clear[4] = { 0.05f, 0.05f, 0.08f, 0.85f };
    sState.ctx->ClearRenderTargetView(sState.panelStage.rtv, clear);

    auto gui = Ship::Context::GetInstance()->GetWindow()->GetGui();
    sState.menuDrawing = true;
    gui->DrawPanel((float)kPanelWidthPx, (float)kPanelHeightPx, sState.pointerValid ? sState.pointerX : -FLT_MAX,
                   sState.pointerValid ? sState.pointerY : -FLT_MAX, sState.pointerDown, sState.pointerWheel);
    sState.menuDrawing = false;

    ID3D11RenderTargetView* noRtv = nullptr;
    sState.ctx->OMSetRenderTargets(1, &noRtv, nullptr);
    CopyToSwapchain(sState.panel, sState.panelStage);
}

bool HasExtension(const std::vector<XrExtensionProperties>& extensions, const char* name) {
    return std::any_of(extensions.begin(), extensions.end(),
                       [name](const XrExtensionProperties& e) { return strcmp(e.extensionName, name) == 0; });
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

bool Init(void* d3dDevice, void* d3dContext) {
    sState.dev = (ID3D11Device*)d3dDevice;
    sState.ctx = (ID3D11DeviceContext*)d3dContext;
    if ((sState.dev == nullptr) || (sState.ctx == nullptr)) {
        VR_LOG_ERROR("VR needs the Direct3D 11 renderer");
        return false;
    }

    uint32_t extensionCount = 0;
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &extensionCount, nullptr))) {
        VR_LOG_ERROR("No OpenXR runtime (is SteamVR installed?)");
        return false;
    }
    std::vector<XrExtensionProperties> extensions(extensionCount, { XR_TYPE_EXTENSION_PROPERTIES });
    xrEnumerateInstanceExtensionProperties(nullptr, extensionCount, &extensionCount, extensions.data());
    if (!HasExtension(extensions, XR_KHR_D3D11_ENABLE_EXTENSION_NAME)) {
        VR_LOG_ERROR("The OpenXR runtime has no Direct3D 11 support");
        return false;
    }

    std::vector<const char*> enabled = { XR_KHR_D3D11_ENABLE_EXTENSION_NAME };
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

    XrInstanceCreateInfo instanceInfo = { XR_TYPE_INSTANCE_CREATE_INFO };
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

    PFN_xrGetD3D11GraphicsRequirementsKHR getRequirements = nullptr;
    xrGetInstanceProcAddr(sState.instance, "xrGetD3D11GraphicsRequirementsKHR", (PFN_xrVoidFunction*)&getRequirements);
    XrGraphicsRequirementsD3D11KHR requirements = { XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR };
    if (getRequirements == nullptr ||
        !XrCheck(getRequirements(sState.instance, sState.systemId, &requirements), "GraphicsRequirements")) {
        Shutdown();
        return false;
    }
    // The headset must be on the graphics card the game draws with
    IDXGIDevice* dxgiDevice = nullptr;
    IDXGIAdapter* adapter = nullptr;
    if (SUCCEEDED(sState.dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDevice)) &&
        SUCCEEDED(dxgiDevice->GetAdapter(&adapter))) {
        DXGI_ADAPTER_DESC desc = {};
        adapter->GetDesc(&desc);
        if (memcmp(&desc.AdapterLuid, &requirements.adapterLuid, sizeof(LUID)) != 0) {
            VR_LOG_ERROR("The headset is on another graphics card than the game");
        }
    }
    Release(adapter);
    Release(dxgiDevice);

    XrGraphicsBindingD3D11KHR binding = { XR_TYPE_GRAPHICS_BINDING_D3D11_KHR };
    binding.device = sState.dev;
    XrSessionCreateInfo sessionInfo = { XR_TYPE_SESSION_CREATE_INFO };
    sessionInfo.next = &binding;
    sessionInfo.systemId = sState.systemId;
    if (!XrCheck(xrCreateSession(sState.instance, &sessionInfo, &sState.session), "xrCreateSession")) {
        Shutdown();
        return false;
    }

    XrReferenceSpaceCreateInfo spaceInfo = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    spaceInfo.poseInReferenceSpace.orientation.w = 1.0f;
    if (!XrCheck(xrCreateReferenceSpace(sState.session, &spaceInfo, &sState.localSpace), "xrCreateReferenceSpace") ||
        !D3dInit() || !CreateSwapchains() || !CreateActions()) {
        Shutdown();
        return false;
    }
    QueryRefreshRate();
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
    if (sState.localSpace != XR_NULL_HANDLE) {
        xrDestroySpace(sState.localSpace);
    }
    if (sState.session != XR_NULL_HANDLE) {
        xrDestroySession(sState.session);
    }
    if (sState.instance != XR_NULL_HANDLE) {
        xrDestroyInstance(sState.instance);
    }
    if (sState.ctx1 != nullptr || sState.ownState != nullptr) {
        D3dShutdown();
    }
    sState = State{};
}

bool IsActive() {
    return sState.initialized;
}

void EndGameFrame() {
    sState.cameraRollDeg = 0.0f;
}

uint32_t GetRefreshRate() {
    return (uint32_t)(std::max)(30L, std::lround(sState.refreshRate));
}

bool MenuOpen() {
    return sState.initialized && sState.menuOpen;
}

void CloseMenu() {
    // (not when a question is answered on the monitor)
    if (sState.menuDrawing) {
        sState.menuCloseRequested = true;
    }
}

int32_t VirtualGamepadId() {
    return sState.initialized ? (int32_t)sState.virtualJoystickId : -1;
}

void SetAutoResolutionScale(float scale) {
    sAutoResolutionScale = (std::clamp)(scale, 0.5f, 1.0f);
}

void* GetMirrorTexture(int* width, int* height) {
    if (!sState.mirrorValid || (sState.mirror.srv == nullptr)) {
        return nullptr;
    }
    *width = sState.mirror.w;
    *height = sState.mirror.h;
    return sState.mirror.srv;
}

bool RenderFrame(Fast::Interpreter* interpreter, Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtxReplacements) {
    PollEvents();

    if (!sState.sessionRunning) {
        // Keep the game ticking at a sane rate while the headset is not displaying us
        std::this_thread::sleep_for(std::chrono::milliseconds(1000 / 60));
        return false;
    }

    XrFrameWaitInfo waitInfo = { XR_TYPE_FRAME_WAIT_INFO };
    XrFrameState frameState = { XR_TYPE_FRAME_STATE };
    if (!XrCheck(xrWaitFrame(sState.session, &waitInfo, &frameState), "xrWaitFrame")) {
        return false;
    }
    XrFrameBeginInfo beginInfo = { XR_TYPE_FRAME_BEGIN_INFO };
    if (!XrCheck(xrBeginFrame(sState.session, &beginInfo), "xrBeginFrame")) {
        return false;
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

    const bool poseValid = (viewState.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT) != 0;
    const bool render = frameState.shouldRender && poseValid && viewCount == kEyeCount;

    UpdateInput(frameState.predictedDisplayTime);
    if (sState.menuToggleRequested) {
        sState.menuToggleRequested = false;
        sState.menuCloseRequested = false;
        sState.menuOpen = !sState.menuOpen;
        if (sState.menuOpen) {
            PlacePanel();
        } else {
            Ship::Context::GetInstance()->GetWindow()->GetGui()->ClosePanel();
        }
        VR_LOG_INFO("Menu %s", sState.menuOpen ? "opened" : "closed");
    }

    std::array<XrCompositionLayerProjectionView, kEyeCount> projectionViews;
    if (render) {
        // The window's sizes come back for the monitor afterwards
        const auto savedViewport = interpreter->mGameWindowViewport;
        const auto savedDimensions = interpreter->mCurDimensions;
        for (uint32_t eye = 0; eye < kEyeCount; eye++) {
            Swapchain& sc = sState.swapchains[eye];
            Fast::VREyeParams params = MakeEyeParams(sState.views[eye]);

            // Render the eye through the interpreter's offscreen game framebuffer
            interpreter->SetVREye(&params);
            interpreter->mGameWindowViewport = { 0, 0, 1, 1 };
            // (@vrcoop: Auto resolution can render the eyes smaller; the copy to the headset scales them up)
            interpreter->mCurDimensions.width = (std::max)(16u, (uint32_t)(sc.width * sAutoResolutionScale));
            interpreter->mCurDimensions.height = (std::max)(16u, (uint32_t)(sc.height * sAutoResolutionScale));
            interpreter->mCurDimensions.internal_mul = 1.0f;
            interpreter->StartFrame();
            interpreter->Run(commands, mtxReplacements);

            ID3D11ShaderResourceView* picture = (ID3D11ShaderResourceView*)interpreter->mGfxFrameBuffer;
            static const float kWhole[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
            if ((picture != nullptr) && TargetMake(sState.eyeStage, sc.width, sc.height, sState.stageFormat)) {
                Blit(picture, sState.eyeStage.rtv, sc.width, sc.height, false, true, kWhole);
                CopyToSwapchain(sc, sState.eyeStage);
                if (eye == 0) {
                    // The left eye, for the monitor (solo VR): its middle, at the window's shape
                    const float wa = (std::max)(0.5f, (float)interpreter->mGfxCurrentWindowDimensions.width /
                                                        (std::max)(1u, interpreter->mGfxCurrentWindowDimensions.height));
                    const int mh = 720;
                    const int mw = (std::clamp)((int)(mh * wa), 360, 2560);
                    if (TargetMake(sState.mirror, mw, mh, DXGI_FORMAT_R8G8B8A8_UNORM)) {
                        const float ea = (float)sc.width / (float)sc.height;
                        float uv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
                        if (wa > ea) {
                            const float h = ea / wa; // share of the height shown
                            uv[1] = 0.5f - h * 0.5f;
                            uv[3] = 0.5f + h * 0.5f;
                        } else {
                            const float w = wa / ea;
                            uv[0] = 0.5f - w * 0.5f;
                            uv[2] = 0.5f + w * 0.5f;
                        }
                        Blit(picture, sState.mirror.rtv, mw, mh, true, true, uv);
                        sState.mirrorValid = true;
                    }
                }
            }
            interpreter->SetVREye(nullptr);

            projectionViews[eye] = { XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW };
            projectionViews[eye].pose = sState.views[eye].pose;
            projectionViews[eye].fov = sState.views[eye].fov;
            projectionViews[eye].subImage.swapchain = sc.handle;
            projectionViews[eye].subImage.imageRect = { { 0, 0 }, { sc.width, sc.height } };
        }
        interpreter->mGameWindowViewport = savedViewport;
        interpreter->mCurDimensions = savedDimensions;
        if (sState.menuOpen) {
            RenderPanel();
        }
    }

    XrCompositionLayerProjection layer = { XR_TYPE_COMPOSITION_LAYER_PROJECTION };
    layer.space = sState.localSpace;
    layer.viewCount = kEyeCount;
    layer.views = projectionViews.data();

    XrCompositionLayerQuad panelLayer = { XR_TYPE_COMPOSITION_LAYER_QUAD };
    panelLayer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    panelLayer.space = sState.localSpace;
    panelLayer.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    panelLayer.subImage.swapchain = sState.panel.handle;
    panelLayer.subImage.imageRect = { { 0, 0 }, { sState.panel.width, sState.panel.height } };
    panelLayer.pose = sState.panelPose;
    panelLayer.size = { kPanelWidthM, kPanelHeightM };

    const XrCompositionLayerBaseHeader* layers[] = { (XrCompositionLayerBaseHeader*)&layer,
                                                     (XrCompositionLayerBaseHeader*)&panelLayer };

    XrFrameEndInfo endInfo = { XR_TYPE_FRAME_END_INFO };
    endInfo.displayTime = frameState.predictedDisplayTime;
    endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    endInfo.layerCount = render ? (sState.menuOpen ? 2 : 1) : 0;
    endInfo.layers = layers;
    XrCheck(xrEndFrame(sState.session, &endInfo), "xrEndFrame");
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

#else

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

namespace VR {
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
bool RenderFrame(Fast::Interpreter*, Gfx*, const std::unordered_map<Mtx*, MtxF>&) {
    return false;
}
void EndGameFrame() {
}
void* GetMirrorTexture(int*, int*) {
    return nullptr;
}
bool MenuOpen() {
    return false;
}
void CloseMenu() {
}
int32_t VirtualGamepadId() {
    return -1;
}

void SetAutoResolutionScale(float) {
}
} // namespace VR

#endif
