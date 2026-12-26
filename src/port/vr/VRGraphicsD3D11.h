#pragma once

// Direct3D 11 for VRManager.cpp, which includes this on the PC: OpenXR on the device of libultraship's renderer. The
// Quest has VRGraphicsGLES.h instead, with the same functions.
//
// Each finished picture (an eye, the menu panel) is drawn into a plain texture the size of the swapchain image, then
// copied into the image as is: an sRGB swapchain then reads the game's colours exactly as the monitor shows them. All of
// this runs in a pipeline state of its own, swapped in and out, so the renderer's own state is never disturbed.

#define NOMINMAX
#include <windows.h>
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <vector>

namespace VR {
namespace {

bool XrCheck(XrResult result, const char* what);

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

template <class T> void Release(T*& p) {
    if (p != nullptr) {
        p->Release();
        p = nullptr;
    }
}

// A texture to draw into: the copy source for a swapchain image, the menu, the monitor's copy of the left eye
struct Target {
    ID3D11Texture2D* tex = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    int w = 0, h = 0;
};

class Graphics {
  public:
    using Image = XrSwapchainImageD3D11KHR;
    static constexpr XrStructureType kImageType = XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR;
    static constexpr const char* kName = "Direct3D 11";
    static constexpr const char* kExtension = XR_KHR_D3D11_ENABLE_EXTENSION_NAME;

    // The renderer's device and immediate context. Before anything of OpenXR
    bool Open(void* d3dDevice, void* d3dContext) {
        dev = (ID3D11Device*)d3dDevice;
        ctx = (ID3D11DeviceContext*)d3dContext;
        if ((dev == nullptr) || (ctx == nullptr)) {
            VR_LOG_ERROR("VR needs the Direct3D 11 renderer");
            return false;
        }
        return true;
    }

    // Goes with XrInstanceCreateInfo
    const void* InstanceInfo() {
        return nullptr;
    }

    bool CheckRequirements(XrInstance instance, XrSystemId systemId) {
        PFN_xrGetD3D11GraphicsRequirementsKHR getRequirements = nullptr;
        xrGetInstanceProcAddr(instance, "xrGetD3D11GraphicsRequirementsKHR", (PFN_xrVoidFunction*)&getRequirements);
        XrGraphicsRequirementsD3D11KHR requirements = { XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR };
        if (getRequirements == nullptr ||
            !XrCheck(getRequirements(instance, systemId, &requirements), "GraphicsRequirements")) {
            return false;
        }
        // The headset must be on the graphics card the game draws with
        IDXGIDevice* dxgiDevice = nullptr;
        IDXGIAdapter* adapter = nullptr;
        if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDevice)) &&
            SUCCEEDED(dxgiDevice->GetAdapter(&adapter))) {
            DXGI_ADAPTER_DESC desc = {};
            adapter->GetDesc(&desc);
            if (memcmp(&desc.AdapterLuid, &requirements.adapterLuid, sizeof(LUID)) != 0) {
                VR_LOG_ERROR("The headset is on another graphics card than the game");
            }
        }
        Release(adapter);
        Release(dxgiDevice);
        return true;
    }

    // Goes with XrSessionCreateInfo
    const void* SessionInfo() {
        binding.device = dev;
        return &binding;
    }

    // Its own objects, once there is a session
    bool Start() {
        ID3D11Device1* dev1 = nullptr;
        if (FAILED(dev->QueryInterface(__uuidof(ID3D11Device1), (void**)&dev1)) ||
            FAILED(ctx->QueryInterface(__uuidof(ID3D11DeviceContext1), (void**)&ctx1))) {
            Release(dev1);
            VR_LOG_ERROR("Direct3D 11.1 is needed");
            return false;
        }
        D3D_FEATURE_LEVEL level = dev->GetFeatureLevel();
        HRESULT hr = dev1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr,
                                                    &ownState);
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
        dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &blitVs);
        dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &blitPs);
        vsb->Release();
        psb->Release();

        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = sizeof(BlitParams);
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        dev->CreateBuffer(&bd, nullptr, &blitCb);

        D3D11_SAMPLER_DESC sd = {};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        dev->CreateSamplerState(&sd, &smpLinear);
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        dev->CreateSamplerState(&sd, &smpPoint);

        D3D11_RASTERIZER_DESC rd = {};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = TRUE;
        dev->CreateRasterizerState(&rd, &raster);

        return (blitVs != nullptr) && (blitPs != nullptr) && (blitCb != nullptr) &&
               (smpLinear != nullptr) && (raster != nullptr);
    }

    void Stop() {
        TargetFree(eyeStage);
        TargetFree(panelStage);
        TargetFree(mirror);
        Release(raster);
        Release(smpPoint);
        Release(smpLinear);
        Release(blitCb);
        Release(blitPs);
        Release(blitVs);
        Release(ownState);
        Release(ctx1);
    }

    // The best of the formats the headset offers, or 0. An sRGB swapchain lets the compositor decode the game's
    // gamma-encoded colors correctly; the copy into it keeps the values unchanged
    int64_t ChooseFormat(const std::vector<int64_t>& formats) {
        int64_t format = 0;
        for (int64_t wanted : { (int64_t)DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, (int64_t)DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,
                                (int64_t)DXGI_FORMAT_R8G8B8A8_UNORM, (int64_t)DXGI_FORMAT_B8G8R8A8_UNORM }) {
            if ((format == 0) && (std::find(formats.begin(), formats.end(), wanted) != formats.end())) {
                format = wanted;
            }
        }
        if (format != 0) {
            stageFormat = PlainFormat(format);
        }
        return format;
    }

    // An eye's picture (the interpreter's frame, pictureW x pictureH) for a swapchain image of w x h
    bool PrepareEye(uintptr_t picture, int pictureW, int pictureH, int w, int h) {
        static const float kWhole[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
        if ((picture == 0) || !TargetMake(eyeStage, w, h, stageFormat)) {
            return false;
        }
        Blit((ID3D11ShaderResourceView*)picture, eyeStage.rtv, w, h, false, true, kWhole);
        return true;
    }
    void CopyEye(Image& image) {
        ctx->CopyResource(image.texture, eyeStage.tex);
    }

    // Keeps the left eye's picture (of the shape eyeAspect) for the monitor (solo VR): its middle, at the window's shape
    void KeepMirror(uintptr_t picture, float eyeAspect, float windowAspect) {
        const int mh = 720;
        const int mw = (std::clamp)((int)(mh * windowAspect), 360, 2560);
        if (!TargetMake(mirror, mw, mh, DXGI_FORMAT_R8G8B8A8_UNORM)) {
            return;
        }
        float uv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
        if (windowAspect > eyeAspect) {
            const float h = eyeAspect / windowAspect; // share of the height shown
            uv[1] = 0.5f - h * 0.5f;
            uv[3] = 0.5f + h * 0.5f;
        } else {
            const float w = windowAspect / eyeAspect;
            uv[0] = 0.5f - w * 0.5f;
            uv[2] = 0.5f + w * 0.5f;
        }
        Blit((ID3D11ShaderResourceView*)picture, mirror.rtv, mw, mh, true, true, uv);
        mirrorValid = true;
    }
    // An ID3D11ShaderResourceView* and its size, or nullptr
    void* MirrorTexture(int* width, int* height) {
        if (!mirrorValid || (mirror.srv == nullptr)) {
            return nullptr;
        }
        *width = mirror.w;
        *height = mirror.h;
        return mirror.srv;
    }

    // The menu panel is drawn between these two, by the renderer in its own state, where ImGui draws next
    bool BeginPanel(int w, int h) {
        if (!TargetMake(panelStage, w, h, stageFormat)) {
            return false;
        }
        ctx->OMSetRenderTargets(1, &panelStage.rtv, nullptr);
        D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
        ctx->RSSetViewports(1, &vp);
        const float clear[4] = { 0.05f, 0.05f, 0.08f, 0.85f };
        ctx->ClearRenderTargetView(panelStage.rtv, clear);
        return true;
    }
    void EndPanel() {
        ID3D11RenderTargetView* noRtv = nullptr;
        ctx->OMSetRenderTargets(1, &noRtv, nullptr);
    }
    void CopyPanel(Image& image) {
        ctx->CopyResource(image.texture, panelStage.tex);
    }

  private:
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
        if (FAILED(dev->CreateTexture2D(&td, nullptr, &t.tex)) ||
            FAILED(dev->CreateRenderTargetView(t.tex, nullptr, &t.rtv)) ||
            FAILED(dev->CreateShaderResourceView(t.tex, nullptr, &t.srv))) {
            VR_LOG_ERROR("couldn't make a %dx%d texture", w, h);
            TargetFree(t);
            return false;
        }
        t.w = w;
        t.h = h;
        return true;
    }

    // Draws the part uv (u0, v0, u1, v1) of src over the whole of rtv (w x h), in our own pipeline state
    void Blit(ID3D11ShaderResourceView* src, ID3D11RenderTargetView* rtv, int w, int h, bool linear, bool forceAlpha,
              const float uv[4]) {
        if ((rtv == nullptr) || (src == nullptr) || (ownState == nullptr)) {
            return;
        }
        ID3DDeviceContextState* prev = nullptr;
        ctx1->SwapDeviceContextState(ownState, &prev);
        ID3D11DeviceContext* c = ctx;

        BlitParams p = { { uv[0], uv[1], uv[2], uv[3] }, { forceAlpha ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f } };
        c->UpdateSubresource(blitCb, 0, nullptr, &p, 0, 0);
        D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
        c->RSSetViewports(1, &vp);
        c->RSSetState(raster);
        c->OMSetRenderTargets(1, &rtv, nullptr);
        c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
        c->OMSetDepthStencilState(nullptr, 0);
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->IASetInputLayout(nullptr);
        c->VSSetShader(blitVs, nullptr, 0);
        c->VSSetConstantBuffers(0, 1, &blitCb);
        c->PSSetShader(blitPs, nullptr, 0);
        c->PSSetConstantBuffers(0, 1, &blitCb);
        c->PSSetShaderResources(0, 1, &src);
        ID3D11SamplerState* smp = linear ? smpLinear : smpPoint;
        c->PSSetSamplers(0, 1, &smp);
        c->Draw(3, 0);
        ID3D11ShaderResourceView* none = nullptr;
        c->PSSetShaderResources(0, 1, &none);
        ID3D11RenderTargetView* noRtv = nullptr;
        c->OMSetRenderTargets(1, &noRtv, nullptr);

        ctx1->SwapDeviceContextState(prev, nullptr);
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
    XrGraphicsBindingD3D11KHR binding = { XR_TYPE_GRAPHICS_BINDING_D3D11_KHR };
};

} // namespace
} // namespace VR
