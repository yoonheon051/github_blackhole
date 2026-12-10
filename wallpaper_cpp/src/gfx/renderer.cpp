#include "gfx/renderer.h"

#include "common/log.h"
#include "physics/blackhole_model.h"
#include "physics/constants.h"

// 빌드할 때 fxc 가 만든 셰이더 바이트코드 (CMakeLists.txt 참고)
#include "background_ps.h"
#include "fullscreen_vs.h"
#include "fx_ps.h"
#include "fx_vs.h"
#include "hole_ps.h"

#include <DirectXPackedVector.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace bh {
namespace {

// common.hlsli 의 cbuffer HoleCB 와 같은 모양 (16바이트 단위로 맞춰야 함)
struct alignas(16) HoleConstants {
    float tau0;
    float colorRot;
    float dim;
    uint32_t count;
    int32_t originX, originY;
    uint32_t size;
    uint32_t blackBg;
    float palette[kMaxPalette][4];
    float fxGlow[4];   // 플레어 주변 빛 rgb, a: 그림 크기 비율
};
static_assert(sizeof(HoleConstants) == 48 + 16 * kMaxPalette, "HLSL cbuffer 와 크기가 달라짐");

// common.hlsli 의 cbuffer BackgroundCB 와 같은 모양
constexpr size_t kMaxSpots = 8;
struct alignas(16) BackgroundConstants {
    float tint[4];
    uint32_t spotCount;
    uint32_t pad[3];
    float spots[kMaxSpots][4];
};
static_assert(sizeof(BackgroundConstants) == 32 + 16 * kMaxSpots, "HLSL cbuffer 와 크기가 달라짐");

using DirectX::PackedVector::HALF;
using DirectX::PackedVector::XMConvertFloatToHalf;

HRESULT MakeTexture(ID3D11Device* dev, UINT w, UINT h, UINT arraySize, DXGI_FORMAT fmt, const void* data,
                    UINT rowPitch, ComPtr<ID3D11ShaderResourceView>& srv) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w;
    td.Height = h;
    td.MipLevels = 1;
    td.ArraySize = arraySize;
    td.Format = fmt;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;   // 한 번 올리면 바뀌지 않음
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    std::vector<D3D11_SUBRESOURCE_DATA> init(arraySize);
    const size_t slice = static_cast<size_t>(rowPitch) * h;
    for (UINT i = 0; i < arraySize; ++i) {
        init[i] = {static_cast<const uint8_t*>(data) + slice * i, rowPitch, static_cast<UINT>(slice)};
    }
    ComPtr<ID3D11Texture2D> tex;
    HRESULT hr = dev->CreateTexture2D(&td, init.data(), &tex);
    if (SUCCEEDED(hr)) hr = dev->CreateShaderResourceView(tex.Get(), nullptr, &srv);
    return hr;
}

}  // namespace

bool Renderer::Init(Gpu& gpu, const std::vector<HoleLayout>& holes, const SceneParams& scene, bool blackBg) {
    gpu_ = &gpu;
    holes_ = holes;
    scene_ = scene;
    blackBg_ = blackBg;
    auto* dev = gpu.device();

    HRESULT hr = dev->CreateVertexShader(g_fullscreen_vs, sizeof(g_fullscreen_vs), nullptr, &vs_);
    if (SUCCEEDED(hr)) hr = dev->CreatePixelShader(g_background_ps, sizeof(g_background_ps), nullptr, &bgPs_);
    if (SUCCEEDED(hr)) hr = dev->CreatePixelShader(g_hole_ps, sizeof(g_hole_ps), nullptr, &holePs_);
    if (FAILED(hr)) {
        LogHr(L"셰이더 만들기", hr);
        return false;
    }

    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(HoleConstants);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = dev->CreateBuffer(&cbd, nullptr, &holeCb_);
    cbd.ByteWidth = sizeof(BackgroundConstants);
    cbd.Usage = D3D11_USAGE_DEFAULT;
    cbd.CPUAccessFlags = 0;
    if (SUCCEEDED(hr)) hr = dev->CreateBuffer(&cbd, nullptr, &bgCb_);
    if (FAILED(hr)) {
        LogHr(L"상수 버퍼 만들기", hr);
        return false;
    }

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    dev->CreateRasterizerState(&rd, &raster_);

    if (!CreateDiskTexture() || !CreateBackground() || !CreateEffects()) return false;
    tint_ = PaletteAverage(scene_.palette);
    UploadBackgroundConstants();

    // 블랙홀 크기마다 한 번만 굽기 (모니터 해상도가 같으면 같이 씀)
    for (const auto& hl : holes_) {
        auto it = std::find_if(geoms_.begin(), geoms_.end(), [&](const Geometry& g) { return g.size == hl.size; });
        if (it == geoms_.end()) {
            const auto t0 = std::chrono::steady_clock::now();
            const phys::HoleGeometry baked = phys::BakeGeometry(hl.size, scene_.scale, scene_.kerr);
            Log(L"블랙홀 굽기: %dpx, 크기 %.2f, 자전 %.2f → %.0fms", hl.size, scene_.scale, scene_.kerr,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            Geometry g;
            if (!UploadGeometry(baked, hl.size, g)) return false;
            geoms_.push_back(std::move(g));
            it = geoms_.end() - 1;
        }
        holeGeom_.push_back(static_cast<int>(it - geoms_.begin()));
    }
    InvalidateAll();
    return true;
}

bool Renderer::CreateDiskTexture() {
    // 원반 무늬 2장 × (단계 5 × 반지름 256) 행 × 각도 1024. 16비트 실수로 올려서 GPU 메모리 절약 (5MB)
    const int rows = phys::TEX_LEVELS * phys::TEX_R, cols = phys::TEX_P;
    std::vector<HALF> data(static_cast<size_t>(rows) * cols * 2);
    for (int layer = 0; layer < 2; ++layer) {
        const std::vector<float> t = phys::ComputeDiskTexture(layer);
        HALF* dst = &data[static_cast<size_t>(layer) * rows * cols];
        for (size_t i = 0; i < t.size(); ++i) dst[i] = XMConvertFloatToHalf(t[i]);
    }
    HRESULT hr = MakeTexture(gpu_->device(), cols, rows, 2, DXGI_FORMAT_R16_FLOAT, data.data(), cols * sizeof(HALF),
                             diskSrv_);
    if (FAILED(hr)) LogHr(L"원반 무늬 텍스처 만들기", hr);
    return SUCCEEDED(hr);
}

bool Renderer::UploadGeometry(const phys::HoleGeometry& g, int size, Geometry& out) {
    const size_t n = static_cast<size_t>(size) * size;
    std::vector<float> a(n * 4), lens(n * 2);
    std::vector<HALF> b(n * 4);
    for (size_t i = 0; i < n; ++i) {
        a[i * 4 + 0] = g.dPhi[i];
        a[i * 4 + 1] = g.dOm[i];
        a[i * 4 + 2] = g.texRow[i];
        a[i * 4 + 3] = g.th[i];
        b[i * 4 + 0] = XMConvertFloatToHalf(g.dAmp[i]);
        b[i * 4 + 1] = XMConvertFloatToHalf(g.shadow[i]);
        b[i * 4 + 2] = XMConvertFloatToHalf(g.glow[i]);
        b[i * 4 + 3] = XMConvertFloatToHalf(0.0f);
        lens[i * 2 + 0] = g.lensX[i];
        lens[i * 2 + 1] = g.lensY[i];
    }
    auto* dev = gpu_->device();
    const UINT s = static_cast<UINT>(size);
    HRESULT hr = MakeTexture(dev, s, s, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, a.data(), s * 16, out.a);
    if (SUCCEEDED(hr)) hr = MakeTexture(dev, s, s, 1, DXGI_FORMAT_R16G16B16A16_FLOAT, b.data(), s * 8, out.b);
    if (SUCCEEDED(hr)) hr = MakeTexture(dev, s, s, 1, DXGI_FORMAT_R32G32_FLOAT, lens.data(), s * 8, out.lens);
    if (FAILED(hr)) {
        LogHr(L"블랙홀 텍스처 만들기", hr);
        return false;
    }
    out.size = size;
    return true;
}

bool Renderer::CreateEffects() {
    auto* dev = gpu_->device();
    HRESULT hr = dev->CreateVertexShader(g_fx_vs, sizeof(g_fx_vs), nullptr, &fxVs_);
    if (SUCCEEDED(hr)) hr = dev->CreatePixelShader(g_fx_ps, sizeof(g_fx_ps), nullptr, &fxPs_);
    // 빛 점 목록 (128KB). 효과가 있는 프레임에만 CPU 가 덮어씀
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = static_cast<UINT>(sizeof(FxSplat) * HoleEffects::kMaxSplats);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    bd.StructureByteStride = sizeof(FxSplat);
    if (SUCCEEDED(hr)) hr = dev->CreateBuffer(&bd, nullptr, &fxBuf_);
    if (SUCCEEDED(hr)) hr = dev->CreateShaderResourceView(fxBuf_.Get(), nullptr, &fxSrv_);
    // 빛은 더하기만 (8비트 화면이라 1 을 넘으면 1 로 잘림 = Python 의 min(… , 255) 와 같음)
    D3D11_BLEND_DESC bl{};
    auto& rt = bl.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = D3D11_BLEND_ONE;
    rt.DestBlend = D3D11_BLEND_ONE;
    rt.BlendOp = D3D11_BLEND_OP_ADD;
    rt.SrcBlendAlpha = D3D11_BLEND_ZERO;
    rt.DestBlendAlpha = D3D11_BLEND_ONE;
    rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (SUCCEEDED(hr)) hr = dev->CreateBlendState(&bl, &addBlend_);
    if (FAILED(hr)) LogHr(L"효과 준비", hr);
    return SUCCEEDED(hr);
}

void Renderer::SetEffects(const std::vector<FxSplat>& splats, const Rgb& glow) {
    fxGlow_ = glow;
    fxCount_ = static_cast<UINT>(std::min(splats.size(), HoleEffects::kMaxSplats));
    if (fxCount_ == 0) return;
    auto* ctx = gpu_->context();
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(ctx->Map(fxBuf_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        fxCount_ = 0;
        return;
    }
    std::memcpy(m.pData, splats.data(), sizeof(FxSplat) * fxCount_);
    ctx->Unmap(fxBuf_.Get(), 0);
}

std::vector<int> Renderer::GeometrySizes() const {
    std::vector<int> sizes;
    for (const auto& g : geoms_) sizes.push_back(g.size);
    return sizes;
}

bool Renderer::ReplaceGeometry(const std::vector<phys::HoleGeometry>& baked, float scale, float kerr) {
    if (baked.size() != geoms_.size()) return false;
    std::vector<Geometry> next(geoms_.size());
    for (size_t i = 0; i < geoms_.size(); ++i) {
        if (!UploadGeometry(baked[i], geoms_[i].size, next[i])) return false;   // 실패하면 지금 그림을 그대로 씀
    }
    geoms_ = std::move(next);   // 예전 텍스처는 여기서 놓아줌
    scene_.scale = scale;
    scene_.kerr = kerr;
    return true;
}

bool Renderer::SetLook(const Palette& palette, float dim) {
    bool same = dim == scene_.dim && palette.size() == scene_.palette.size();
    for (size_t i = 0; same && i < palette.size(); ++i) {
        same = palette[i].weight == scene_.palette[i].weight && palette[i].color == scene_.palette[i].color;
    }
    if (same) return false;
    scene_.palette = palette;
    scene_.dim = dim;
    return true;
}

std::vector<HoleSpot> Renderer::BackgroundSpots() const {
    std::vector<HoleSpot> spots;
    for (const auto& hl : holes_) {
        spots.push_back({static_cast<float>(hl.cx), static_cast<float>(hl.cy),
                         static_cast<float>(hl.size / 2.0 * phys::HORIZON)});
    }
    return spots;
}

void Renderer::UploadBackgroundConstants() {
    BackgroundConstants bc{};
    if (!blackBg_) {
        std::memcpy(bc.tint, tint_.data(), sizeof(float) * 3);
        const auto spots = BackgroundSpots();
        bc.spotCount = static_cast<uint32_t>(std::min(spots.size(), kMaxSpots));
        for (uint32_t k = 0; k < bc.spotCount; ++k) {
            bc.spots[k][0] = spots[k].cx;
            bc.spots[k][1] = spots[k].cy;
            bc.spots[k][2] = 1.0f / std::max(spots[k].radius * kGlowReach, 1e-3f);
        }
    }
    gpu_->context()->UpdateSubresource(bgCb_.Get(), 0, nullptr, &bc, 0, 0);
}

void Renderer::SetTint(const Rgb& tint) {
    if (tint == tint_) return;
    tint_ = tint;
    UploadBackgroundConstants();
    InvalidateAll();   // 화면 전체 배경 빛이 바뀜
}

bool Renderer::CreateBackground() {
    const int w = static_cast<int>(gpu_->width()), h = static_cast<int>(gpu_->height());
    std::vector<uint32_t> pixels;
    if (blackBg_) pixels.assign(static_cast<size_t>(w) * h, 0xFF000000u);
    else pixels = MakeSpaceBackground(w, h, BackgroundSpots());
    HRESULT hr = MakeTexture(gpu_->device(), w, h, 1, DXGI_FORMAT_B8G8R8A8_UNORM, pixels.data(), w * 4, bgSrv_);
    if (FAILED(hr)) LogHr(L"배경 텍스처 만들기", hr);
    return SUCCEEDED(hr);
}

std::vector<RECT> Renderer::Draw(double tw, const std::vector<bool>& visible) {
    auto* ctx = gpu_->context();
    ID3D11RenderTargetView* rtv = gpu_->backBufferRtv();
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(vs_.Get(), nullptr, 0);
    ctx->RSSetState(raster_.Get());

    ID3D11Buffer* bgcb = bgCb_.Get();
    ctx->PSSetConstantBuffers(1, 1, &bgcb);
    std::vector<RECT> dirty;
    const bool full = fullRedrawLeft_ > 0;

    // 1) 배경 (처음 몇 프레임만 화면 전체)
    if (full) {
        ID3D11ShaderResourceView* bg = bgSrv_.Get();
        ctx->PSSetShaderResources(4, 1, &bg);
        ctx->PSSetShader(bgPs_.Get(), nullptr, 0);
        D3D11_VIEWPORT vp{0, 0, static_cast<float>(gpu_->width()), static_cast<float>(gpu_->height()), 0, 1};
        ctx->RSSetViewports(1, &vp);
        ctx->Draw(3, 0);
        --fullRedrawLeft_;
    }

    // 2) 보이는 블랙홀: 정사각형 전체를 한 번에 (별빛 휜 배경 + 블랙홀 + 플레어 주변 빛)
    //    그 위에 사건 효과 빛 점을 더하기 블렌딩으로 (있을 때만)
    const double tau0 = tw / phys::FLOW_PERIOD - std::floor(tw / phys::FLOW_PERIOD);   // double 로 계산해서 오래 켜 둬도 정확
    const double rot = std::fmod(tw * 0.5, 2 * phys::kPi);
    for (size_t i = 0; i < holes_.size(); ++i) {
        if (i < visible.size() && !visible[i]) continue;
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs_.Get(), nullptr, 0);
        ctx->PSSetShader(holePs_.Get(), nullptr, 0);
        ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
        const HoleLayout& hl = holes_[i];
        const Geometry& g = geoms_[holeGeom_[i]];
        const int x0 = hl.cx - hl.size / 2, y0 = hl.cy - hl.size / 2;

        HoleConstants hc{};
        hc.tau0 = static_cast<float>(tau0);
        hc.colorRot = static_cast<float>(rot);
        hc.dim = scene_.dim;
        hc.count = static_cast<uint32_t>(std::min(scene_.palette.size(), kMaxPalette));
        hc.originX = x0;
        hc.originY = y0;
        hc.size = static_cast<uint32_t>(hl.size);
        hc.blackBg = blackBg_ ? 1u : 0u;
        for (uint32_t k = 0; k < hc.count; ++k) {
            std::memcpy(hc.palette[k], scene_.palette[k].color.data(), sizeof(float) * 3);
            hc.palette[k][3] = scene_.palette[k].weight;
        }
        std::memcpy(hc.fxGlow, fxGlow_.data(), sizeof(float) * 3);
        hc.fxGlow[3] = scene_.scale;
        D3D11_MAPPED_SUBRESOURCE m{};
        if (SUCCEEDED(ctx->Map(holeCb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            std::memcpy(m.pData, &hc, sizeof(hc));
            ctx->Unmap(holeCb_.Get(), 0);
        }
        ID3D11Buffer* cb = holeCb_.Get();
        ctx->PSSetConstantBuffers(0, 1, &cb);
        ID3D11ShaderResourceView* srvs[5] = {g.a.Get(), g.b.Get(), g.lens.Get(), diskSrv_.Get(), bgSrv_.Get()};
        ctx->PSSetShaderResources(0, 5, srvs);

        D3D11_VIEWPORT vp{static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(hl.size),
                          static_cast<float>(hl.size), 0, 1};
        ctx->RSSetViewports(1, &vp);
        ctx->Draw(3, 0);
        if (fxCount_ > 0) {
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            ctx->VSSetShader(fxVs_.Get(), nullptr, 0);
            ctx->VSSetConstantBuffers(0, 1, &cb);
            ID3D11ShaderResourceView* fx = fxSrv_.Get();
            ctx->VSSetShaderResources(5, 1, &fx);
            ctx->PSSetShader(fxPs_.Get(), nullptr, 0);
            ctx->OMSetBlendState(addBlend_.Get(), nullptr, 0xFFFFFFFF);
            ctx->DrawInstanced(4, fxCount_, 0, 0);
        }
        dirty.push_back({x0, y0, x0 + hl.size, y0 + hl.size});
    }
    if (full) dirty.clear();   // 비어 있으면 화면 전체
    return dirty;
}

HRESULT Renderer::DrawAndPresent(double tw, const std::vector<bool>& visible) {
    const bool full = fullRedrawLeft_ > 0;
    std::vector<RECT> dirty = Draw(tw, visible);
    if (!full && dirty.empty()) return S_OK;
    return gpu_->Present(dirty);
}

}  // namespace bh
