// PC implementation of the Motion Blur module.
//
// The Android build intercepts GLES clears and composites its own shader
// pipeline into the game's swap chain. The Windows client renders through
// D3D11, so the PC port hooks IDXGISwapChain::Present and composites a
// blurred copy of the previous frame over the current one (persistence blur)
// before the frame is submitted. If the game presents through D3D12/GL, the
// module stays inert instead of crashing.

#include "modules/visual/motionblur.hpp"
#include "modules/ModuleRegistry.hpp"

#include "pl/memory/Hook.hpp"
#include "pl/log/Logger.hpp"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>

namespace {

constexpr int kPresentVtableIndex = 8;

const char* kBlurShader = R"HLSL(
Texture2D prevFrame : register(t0);
SamplerState samplerState : register(s0);

cbuffer BlurConstants : register(b0) {
    float2 texelSize;
    float strength;
    float opacity;
};

float4 main(float4 position : SV_POSITION, float2 uv : TEXCOORD) : SV_TARGET {
    float3 color = 0.0f;
    float total = 0.0f;
    const int taps = 4;
    for (int x = -taps; x <= taps; ++x) {
        for (int y = -taps; y <= taps; ++y) {
            float2 offset = float2(float(x), float(y)) * texelSize * strength;
            float weight = (x == 0 && y == 0) ? 2.0f : 1.0f;
            color += prevFrame.Sample(samplerState, uv + offset).rgb * weight;
            total += weight;
        }
    }
    return float4(color / total, opacity);
}
)HLSL";

const char* kVertexShader = R"HLSL(
struct VSOutput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD;
};

VSOutput main(uint vertexId : SV_VertexID) {
    VSOutput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.position = float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    output.uv = uv;
    return output;
}
)HLSL";

struct BlurResources {
    ~BlurResources() { release(); }

    void release() {
        for (auto** p : {&vertexShader, &pixelShader, &sampler, &blendState, &constantBuffer}) {
            if (*p) { (*p)->Release(); *p = nullptr; }
        }
        releaseTargets();
        if (context) { context->Release(); context = nullptr; }
        if (device) { device->Release(); device = nullptr; }
    }

    void releaseTargets() {
        if (prevFrameTexture) { prevFrameTexture->Release(); prevFrameTexture = nullptr; }
        if (prevFrameSrv) { prevFrameSrv->Release(); prevFrameSrv = nullptr; }
        if (prevFrameRtv) { prevFrameRtv->Release(); prevFrameRtv = nullptr; }
        if (backBuffer) { backBuffer->Release(); backBuffer = nullptr; }
        if (backBufferRtv) { backBufferRtv->Release(); backBufferRtv = nullptr; }
        width = height = 0;
    }

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    ID3D11VertexShader* vertexShader = nullptr;
    ID3D11PixelShader* pixelShader = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    ID3D11BlendState* blendState = nullptr;
    ID3D11Buffer* constantBuffer = nullptr;
    ID3D11Texture2D* prevFrameTexture = nullptr;
    ID3D11ShaderResourceView* prevFrameSrv = nullptr;
    ID3D11RenderTargetView* prevFrameRtv = nullptr;
    ID3D11Texture2D* backBuffer = nullptr;
    ID3D11RenderTargetView* backBufferRtv = nullptr;
    UINT width = 0;
    UINT height = 0;
    void* swapChain = nullptr;
    bool ready = false;
};

BlurResources* gResources = nullptr;
std::mutex gResourcesMutex;

void* gPresentOriginal = nullptr;
void* gPresentTarget = nullptr;
std::atomic_bool gHookInstalled{false};

bool compileShaders(ID3D11Device* device, BlurResources& resources) {
    ID3DBlob* vsBlob = nullptr;
    ID3DBlob* psBlob = nullptr;
    ID3DBlob* errorBlob = nullptr;
    if (FAILED(D3DCompile(kVertexShader, std::strlen(kVertexShader), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &vsBlob, &errorBlob))) {
        if (errorBlob) errorBlob->Release();
        return false;
    }
    if (FAILED(D3DCompile(kBlurShader, std::strlen(kBlurShader), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &psBlob, &errorBlob))) {
        if (errorBlob) errorBlob->Release();
        vsBlob->Release();
        return false;
    }
    const bool ok =
        SUCCEEDED(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &resources.vertexShader)) &&
        SUCCEEDED(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &resources.pixelShader));
    vsBlob->Release();
    psBlob->Release();
    if (!ok) return false;

    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&samplerDesc, &resources.sampler))) return false;

    D3D11_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&blendDesc, &resources.blendState))) return false;

    D3D11_BUFFER_DESC constantDesc{};
    constantDesc.ByteWidth = 16;
    constantDesc.Usage = D3D11_USAGE_DYNAMIC;
    constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    constantDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&constantDesc, nullptr, &resources.constantBuffer))) return false;

    return true;
}

bool ensureResources(IDXGISwapChain* swapChain) {
    if (gResources && gResources->swapChain == swapChain && gResources->ready) {
        DXGI_SWAP_CHAIN_DESC desc{};
        if (FAILED(swapChain->GetDesc(&desc))) return false;
        if (desc.BufferDesc.Width != gResources->width || desc.BufferDesc.Height != gResources->height) {
            // Resize: rebuild the frame targets.
            gResources->releaseTargets();
            gResources->ready = false;
        }
        if (gResources->ready) return true;
    } else if (gResources && gResources->swapChain != swapChain) {
        delete gResources;
        gResources = nullptr;
    }

    if (!gResources) {
        gResources = new BlurResources();
        gResources->swapChain = swapChain;
    }
    auto& resources = *gResources;

    if (!resources.device) {
        if (FAILED(swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&resources.device)))) return false;
        resources.device->GetImmediateContext(&resources.context);
        if (!resources.context) return false;
        if (!compileShaders(resources.device, resources)) return false;
    }

    if (!resources.backBuffer) {
        ID3D11Texture2D* backBuffer = nullptr;
        if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer)))) return false;
        resources.backBuffer = backBuffer;
        resources.device->CreateRenderTargetView(backBuffer, nullptr, &resources.backBufferRtv);
        DXGI_SWAP_CHAIN_DESC desc{};
        swapChain->GetDesc(&desc);
        resources.width  = desc.BufferDesc.Width;
        resources.height = desc.BufferDesc.Height;

        D3D11_TEXTURE2D_DESC textureDesc{};
        backBuffer->GetDesc(&textureDesc);
        textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        textureDesc.MiscFlags = 0;
        if (FAILED(resources.device->CreateTexture2D(&textureDesc, nullptr, &resources.prevFrameTexture))) return false;
        resources.device->CreateShaderResourceView(resources.prevFrameTexture, nullptr, &resources.prevFrameSrv);
        resources.device->CreateRenderTargetView(resources.prevFrameTexture, nullptr, &resources.prevFrameRtv);
    }
    resources.ready = resources.prevFrameSrv && resources.backBufferRtv;
    return resources.ready;
}

void compositeFrame(float intensity, float opacity) {
    auto& resources = *gResources;
    auto* context = resources.context;
    if (!resources.prevFrameSrv || !resources.backBufferRtv || !resources.prevFrameTexture) return;

    const float blend = std::clamp(opacity, 0.0f, 0.95f);
    if (blend <= 0.01f) {
        context->CopyResource(resources.prevFrameTexture, resources.backBuffer);
        return;
    }

    ID3D11RenderTargetView* target = resources.backBufferRtv;
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetBlendState(resources.blendState, nullptr, 0xFFFFFFFFu);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(resources.vertexShader, nullptr, 0);
    context->PSSetShader(resources.pixelShader, nullptr, 0);
    context->PSSetShaderResources(0, 1, &resources.prevFrameSrv);
    context->PSSetSamplers(0, 1, &resources.sampler);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(resources.constantBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        struct Constants { float texelWidth; float texelHeight; float strength; float opacityValue; };
        auto* constants = static_cast<Constants*>(mapped.pData);
        constants->texelWidth   = 1.0f / static_cast<float>(resources.width);
        constants->texelHeight  = 1.0f / static_cast<float>(resources.height);
        constants->strength     = std::clamp(intensity, 0.0f, 5.0f);
        constants->opacityValue = blend;
        context->Unmap(resources.constantBuffer, 0);
    }
    ID3D11Buffer* constant = resources.constantBuffer;
    context->PSSetConstantBuffers(0, 1, &constant);
    context->Draw(3, 0);

    // Save the composited frame for the next present (persistence trail).
    context->CopyResource(resources.prevFrameTexture, resources.backBuffer);
    context->ClearState();
}

HRESULT STDMETHODCALLTYPE presentDetour(IDXGISwapChain* self, UINT syncInterval, UINT flags) {
    if (gHookInstalled.load(std::memory_order_acquire)) {
        try {
            std::lock_guard lock(gResourcesMutex);
            auto* module = ModuleRegistry::get().find("bedrocktools.Motion Blur");
            const bool active = module && module->enabled;
            if (active && ensureResources(self)) {
                auto* motionBlur = static_cast<MotionBlurModule*>(module);
                compositeFrame(motionBlur->intensity(), motionBlur->opacity());
            }
        } catch (...) {
        }
    }
    using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
    return reinterpret_cast<PresentFn>(gPresentOriginal)(self, syncInterval, flags);
}

bool installPresentHook() {
    // Create a throwaway D3D11 swap chain to discover the Present vtable entry.
    IDXGISwapChain* probe = nullptr;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Width = 16;
    desc.BufferDesc.Height = 16;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.OutputWindow = GetDesktopWindow();
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &desc, &probe, &device, nullptr, &context
    );
    if (FAILED(hr) || !probe) {
        if (context) context->Release();
        if (device) device->Release();
        return false;
    }
    void** vtable = *reinterpret_cast<void***>(probe);
    gPresentTarget = vtable[kPresentVtableIndex];
    probe->Release();
    context->Release();
    device->Release();

    if (!gPresentTarget) return false;
    const int result = pl::memory::hook(gPresentTarget, reinterpret_cast<void*>(&presentDetour), &gPresentOriginal);
    gHookInstalled.store(result == 0, std::memory_order_release);
    return result == 0;
}

} // namespace

struct MotionBlurModule::State {};

MotionBlurModule::MotionBlurModule()
    : Module("Motion Blur", "Blurs camera motion in the world while keeping the hand and HUD sharp."), m_state(std::make_unique<State>()) {
}

MotionBlurModule::~MotionBlurModule() = default;

void MotionBlurModule::onInit() {
    if (!installPresentHook()) {
        pl::log::Logger::getOrCreate("BedrockTools").warn("Motion Blur: D3D11 present hook unavailable; module stays inert");
    }
}

void MotionBlurModule::onEnable() {}
void MotionBlurModule::onDisable() {
    std::lock_guard lock(gResourcesMutex);
    if (gResources) {
        gResources->releaseTargets();
        gResources->ready = false;
    }
}
void MotionBlurModule::onFrame() {}
void MotionBlurModule::onMenuRegistered() {}

void MotionBlurModule::captureCamera(void*, void*) {}
void MotionBlurModule::captureWorld(void*) {}
void MotionBlurModule::beforeClear(unsigned int) {}

void MotionBlurModule::loadConfig(const nlohmann::json& j) {
    Module::loadConfig(j);
    m_intensity.store(j.value("intensity", m_intensity.load()), std::memory_order_relaxed);
    m_opacity.store(j.value("opacity", m_opacity.load()), std::memory_order_relaxed);
    m_samples.store(j.value("samples", m_samples.load()), std::memory_order_relaxed);
    m_resolutionScale.store(j.value("resolutionScale", m_resolutionScale.load()), std::memory_order_relaxed);
    m_depthBlur.store(j.value("depthBlur", m_depthBlur.load()), std::memory_order_relaxed);
}

void MotionBlurModule::saveConfig(nlohmann::json& j) {
    Module::saveConfig(j);
    j["intensity"]       = m_intensity.load();
    j["opacity"]         = m_opacity.load();
    j["samples"]         = m_samples.load();
    j["resolutionScale"] = m_resolutionScale.load();
    j["depthBlur"]       = m_depthBlur.load();
}
