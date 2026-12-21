#include "gfx/renderer.h"

#include "common/log.h"
#include "physics/blackhole_model.h"
#include "physics/constants.h"

// 빌드할 때 fxc 가 만든 셰이더 바이트코드 (CMakeLists.txt 참고)
#include "background_ps.h"
#include "band_vs.h"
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
constexpr size_t kMaxBands = 4;
struct alignas(16) BackgroundConstants {
    float tint[4];
    uint32_t spotCount;
    uint32_t bandCount;
    uint32_t pad[2];
    float spots[kMaxSpots][4];
    float bands[kMaxBands][4];       // 왼쪽 위 끝 x, y, 길이 방향 cos, sin
    int32_t bandRow[kMaxBands][4];   // gBandTex 시작 줄, 길이, 두께
    int32_t bandClip[kMaxBands][4];  // 띠를 그릴 수 있는 곳 (왼쪽, 위, 오른쪽, 아래)
    float lensHoles[kMaxSpots][4];   // 화면 전체 렌즈: 블랙홀 중심 x, y (픽셀 번호), 1/(충돌 변수 1 의 px), 켜짐 1
    int32_t holeArea[kMaxSpots][4];  // 블랙홀마다 자기 모니터 (왼쪽, 위, 오른쪽, 아래)
};
static_assert(sizeof(BackgroundConstants) == 32 + 48 * kMaxSpots + 48 * kMaxBands, "HLSL cbuffer 와 크기가 달라짐");
constexpr int kLensTableSize = 2048;   // gLensTable 칸 수 (u = B_CRIT / b 를 0~1 에 고르게)

// band.hlsl 의 cbuffer BandCB
struct alignas(16) BandConstants {
    float viewSize[2];
    float unit;
    float bandHU;
    float origin[2];
    float axis[2];
    uint32_t first;
    uint32_t pad[3];
};
static_assert(sizeof(BandConstants) == 48, "HLSL cbuffer 와 크기가 달라짐");

// 띠를 그릴 수 있는 곳: 자기 모니터 (정해져 있지 않으면 그림판 전체)
RECT BandClip(const BandLayout& b, int cw, int ch) {
    if (!b.HasClip()) return {0, 0, cw, ch};
    return {std::max(0, b.clipL), std::max(0, b.clipT), std::min(cw, b.clipR), std::min(ch, b.clipB)};
}

// 띠의 움직이는 빛 점들이 덮는 곳 (band.hlsl 과 같은 계산, 띠를 그릴 수 있는 곳 밖은 자름). 없으면 빈 사각형
constexpr float kSplatReach = 3.0f;   // band.hlsl 의 REACH
bool Empty(const RECT& r) { return r.right <= r.left || r.bottom <= r.top; }
RECT Union(const RECT& a, const RECT& b) {
    if (Empty(a)) return b;
    if (Empty(b)) return a;
    return {std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom)};
}
// 겹치거나 가까운(kNear px 안) 사각형을 합침. 너무 많으면 하나로 (다시 그리는 횟수가 늘지 않게)
std::vector<RECT> MergeRects(std::vector<RECT> rs) {
    constexpr LONG kNear = 8;
    constexpr size_t kMaxRects = 24;
    std::erase_if(rs, [](const RECT& r) { return Empty(r); });
    for (bool merged = true; merged;) {
        merged = false;
        for (size_t i = 0; i < rs.size() && !merged; ++i) {
            for (size_t j = i + 1; j < rs.size(); ++j) {
                const RECT& a = rs[i];
                const RECT& b = rs[j];
                if (a.left - kNear < b.right && b.left - kNear < a.right && a.top - kNear < b.bottom && b.top - kNear < a.bottom) {
                    rs[i] = Union(a, b);
                    rs.erase(rs.begin() + static_cast<std::ptrdiff_t>(j));
                    merged = true;
                    break;
                }
            }
        }
    }
    if (rs.size() > kMaxRects) {
        RECT all{0, 0, 0, 0};
        for (const RECT& r : rs) all = Union(all, r);
        rs.assign(1, all);
    }
    return rs;
}
// 빛 점들이 덮는 곳 (그림판 좌표, 이 띠의 모니터로 자름). 떨어진 무리는 따로
std::vector<RECT> SplatRects(const BandLayout& b, const std::vector<FxSplat>& splats, size_t n, int cw, int ch) {
    const float u = static_cast<float>(b.FxUnit()), c = std::cos(b.angle), s = std::sin(b.angle);
    const RECT clip = BandClip(b, cw, ch);
    std::vector<RECT> rs;
    rs.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const FxSplat& p = splats[i];
        const float lx = p.x * u, ly = p.y * u;
        const float X = b.x + lx * c - ly * s, Y = b.y + lx * s + ly * c, r = kSplatReach * p.sigma * u + 1;
        rs.push_back({std::max(clip.left, static_cast<LONG>(std::floor(X - r))),
                      std::max(clip.top, static_cast<LONG>(std::floor(Y - r))),
                      std::min(clip.right, static_cast<LONG>(std::ceil(X + r))),
                      std::min(clip.bottom, static_cast<LONG>(std::ceil(Y + r)))});
    }
    return MergeRects(std::move(rs));
}
D3D11_VIEWPORT RectViewport(const RECT& r) {
    return {static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right - r.left),
            static_cast<float>(r.bottom - r.top), 0, 1};
}
constexpr size_t kMaxBandSplats = 2048;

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

bool Renderer::Init(Gpu& gpu, const std::vector<HoleLayout>& holes, const SceneParams& scene, bool blackBg,
                    const std::vector<BandLayout>& bands) {
    gpu_ = &gpu;
    holes_ = holes;
    bands_.assign(bands.begin(), bands.begin() + std::min(bands.size(), kMaxBands));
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

    if (!CreateDiskTexture() || !CreateBackground() || !CreateEffects() || !CreateBand() || !CreateLensTable()) return false;
    tint_ = PaletteAverage(scene_.palette);
    UploadBackgroundConstants();

    // 블랙홀 크기마다 한 번만 굽기 (모니터 해상도가 같으면 같이 씀)
    for (const auto& hl : holes_) {
        auto it = std::find_if(geoms_.begin(), geoms_.end(), [&](const Geometry& g) { return g.size == hl.size; });
        if (it == geoms_.end()) {
            const auto t0 = std::chrono::steady_clock::now();
            const phys::HoleGeometry baked = phys::BakeGeometry(hl.size, scene_.scale, scene_.kerr, nullptr, scene_.fullLens);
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

bool Renderer::CreateLensTable() {
    if (!scene_.fullLens || blackBg_) return true;
    skyLens_ = std::make_unique<phys::SkyLens>();
    const std::vector<float> t = skyLens_->FactorTable(kLensTableSize);
    HRESULT hr = MakeTexture(gpu_->device(), kLensTableSize, 1, 1, DXGI_FORMAT_R32_FLOAT, t.data(),
                             kLensTableSize * sizeof(float), lensTableSrv_);
    if (FAILED(hr)) LogHr(L"렌즈 표 만들기", hr);
    return SUCCEEDED(hr);
}

double Renderer::LensPxPerB(const HoleLayout& hl) const {
    return (hl.size - 1) / 2.0 * scene_.scale * (phys::HORIZON / phys::B_CRIT);   // BakeGeometry 와 같은 눈금
}

void Renderer::LensSplats(std::vector<std::vector<FxSplat>>& perBand) const {
    if (!skyLens_ || holes_.empty()) return;
    for (size_t k = 0; k < perBand.size() && k < bands_.size(); ++k) {
        const BandLayout& b = bands_[k];
        const float unit = static_cast<float>(b.FxUnit()), c = std::cos(b.angle), s = std::sin(b.angle);
        for (FxSplat& sp : perBand[k]) {
            // 띠 자기 좌표(움직이는 빛 단위) → 그림판 px → 가장 가까운 블랙홀의 렌즈로 옮김 → 다시 띠 좌표
            const double lx = sp.x * unit, ly = sp.y * unit;
            const double px = b.x + lx * c - ly * s, py = b.y + lx * s + ly * c;
            const HoleLayout* best = nullptr;   // 이 점이 있는 모니터의 블랙홀 (배경 셰이더 SpaceLensed 와 같은 규칙)
            double bd = 1e300;
            for (const auto& hl : holes_) {
                const double d = std::hypot(px - (hl.cx - 0.5), py - (hl.cy - 0.5));
                if (hl.Contains(px + 0.5, py + 0.5) && d < bd) { bd = d; best = &hl; }
            }
            if (!best) continue;
            const double ppb = LensPxPerB(*best), beta = bd / ppb;
            if (beta < 1e-9) continue;
            const double kk = skyLens_->ImageB(beta) / beta;
            const double qx = (best->cx - 0.5) + (px - (best->cx - 0.5)) * kk - b.x;
            const double qy = (best->cy - 0.5) + (py - (best->cy - 0.5)) * kk - b.y;
            sp.x = static_cast<float>((qx * c + qy * s) / unit);
            sp.y = static_cast<float>((-qx * s + qy * c) / unit);
        }
    }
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
    // 빛은 더하기만 (8비트 화면이라 1 을 넘으면 1 로 잘림)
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

bool Renderer::CreateBand() {
    auto* dev = gpu_->device();
    // 띠들을 위아래로 이어 붙인 텍스처 하나 (1080p 모니터 하나면 1920×80, 0.6MB). 띠가 없으면 1×1 검정
    int tw = 1, th = 0;
    bandRow_.clear();
    for (const auto& b : bands_) {
        bandRow_.push_back(th);
        tw = std::max(tw, b.w);
        th += b.h;
    }
    th = std::max(th, 1);
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(tw);
    td.Height = static_cast<UINT>(th);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;   // 깃허브 값이 바뀔 때만 UpdateSubresource
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    std::vector<uint32_t> black(static_cast<size_t>(tw) * th, 0xFF000000u);
    D3D11_SUBRESOURCE_DATA init{black.data(), static_cast<UINT>(tw * 4), 0};
    HRESULT hr = dev->CreateTexture2D(&td, &init, &bandTex_);
    if (SUCCEEDED(hr)) hr = dev->CreateShaderResourceView(bandTex_.Get(), nullptr, &bandSrv_);
    if (SUCCEEDED(hr)) hr = dev->CreateVertexShader(g_band_vs, sizeof(g_band_vs), nullptr, &bandVs_);
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = static_cast<UINT>(sizeof(FxSplat) * kMaxBandSplats);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    bd.StructureByteStride = sizeof(FxSplat);
    if (SUCCEEDED(hr)) hr = dev->CreateBuffer(&bd, nullptr, &bandBuf_);
    if (SUCCEEDED(hr)) hr = dev->CreateShaderResourceView(bandBuf_.Get(), nullptr, &bandFxSrv_);
    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(BandConstants);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (SUCCEEDED(hr)) hr = dev->CreateBuffer(&cbd, nullptr, &bandCb_);
    if (FAILED(hr)) LogHr(L"은하수 띠 준비", hr);
    bandFirst_.assign(bands_.size(), 0);
    bandCount_.assign(bands_.size(), 0);
    bandPrev_.assign(bands_.size(), {});
    bandDirty_.assign(bands_.size(), {});
    return SUCCEEDED(hr);
}

void Renderer::SetBandLook(const BandLook& look) {
    if (bands_.empty() || blackBg_) return;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t k = 0; k < bands_.size(); ++k) {
        const BandLayout& b = bands_[k];
        std::vector<uint32_t> px(static_cast<size_t>(b.w) * b.h);
        PaintBand(look, b.w, b.h, px.data(), static_cast<size_t>(b.w), b.gapU0, b.gapU1);
        D3D11_BOX box{0, static_cast<UINT>(bandRow_[k]), 0, static_cast<UINT>(b.w), static_cast<UINT>(bandRow_[k] + b.h), 1};
        gpu_->context()->UpdateSubresource(bandTex_.Get(), 0, &box, px.data(), static_cast<UINT>(b.w * 4), 0);
    }
    Log(L"은하수 띠 그림: %zu일, 띠 %zu개 → %.1fms", look.calendar.size(), bands_.size(),
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    InvalidateAll();
}

void Renderer::SetBandEffects(const std::vector<std::vector<FxSplat>>& perBandIn, bool redraw) {
    bandRedraw_ = redraw && !bands_.empty();
    if (!bandRedraw_) return;
    std::vector<std::vector<FxSplat>> lensed;
    if (skyLens_) {
        lensed = perBandIn;
        LensSplats(lensed);
    }
    const auto& perBand = skyLens_ ? lensed : perBandIn;
    size_t total = 0;
    for (size_t k = 0; k < bands_.size(); ++k) {
        bandFirst_[k] = static_cast<UINT>(total);
        const size_t n = k < perBand.size() ? std::min(perBand[k].size(), kMaxBandSplats - total) : 0;
        bandCount_[k] = static_cast<UINT>(n);
        total += n;
    }
    if (total == 0) return;
    auto* ctx = gpu_->context();
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(ctx->Map(bandBuf_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        std::fill(bandCount_.begin(), bandCount_.end(), 0u);
        for (size_t k = 0; k < bands_.size(); ++k) {   // 지난번 빛 점만 지움
            bandDirty_[k] = bandPrev_[k];
            bandPrev_[k].clear();
        }
        return;
    }
    for (size_t k = 0; k < bands_.size(); ++k) {
        if (bandCount_[k]) {
            std::memcpy(static_cast<FxSplat*>(m.pData) + bandFirst_[k], perBand[k].data(), sizeof(FxSplat) * bandCount_[k]);
        }
    }
    ctx->Unmap(bandBuf_.Get(), 0);
    // 다시 그릴 곳: 지난번 빛 점 자리(지우기) + 이번 빛 점 자리. 자리 잡은 행성만 있을 때는 작은 사각형 하나라 가벼움
    const int cw = static_cast<int>(gpu_->width()), ch = static_cast<int>(gpu_->height());
    for (size_t k = 0; k < bands_.size(); ++k) {
        std::vector<RECT> cur = k < perBand.size() ? SplatRects(bands_[k], perBand[k], bandCount_[k], cw, ch)
                                                   : std::vector<RECT>{};
        std::vector<RECT> both = bandPrev_[k];
        both.insert(both.end(), cur.begin(), cur.end());
        bandDirty_[k] = MergeRects(std::move(both));
        bandPrev_[k] = std::move(cur);
    }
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
    if (scene_.fullLens) {   // 화면 전체 렌즈도 새 크기로
        UploadBackgroundConstants();
        InvalidateAll();
    }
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
        const int cw = static_cast<int>(gpu_->width()), ch = static_cast<int>(gpu_->height());
        for (uint32_t k = 0; k < bc.spotCount; ++k) {
            const HoleLayout& hl = holes_[k];
            bc.holeArea[k][0] = hl.HasArea() ? hl.areaL : 0;
            bc.holeArea[k][1] = hl.HasArea() ? hl.areaT : 0;
            bc.holeArea[k][2] = hl.HasArea() ? hl.areaR : cw;
            bc.holeArea[k][3] = hl.HasArea() ? hl.areaB : ch;
            bc.spots[k][0] = spots[k].cx;
            bc.spots[k][1] = spots[k].cy;
            bc.spots[k][2] = 1.0f / std::max(spots[k].radius * kGlowReach, 1e-3f);
            if (skyLens_ && k < holes_.size()) {
                bc.lensHoles[k][0] = holes_[k].cx - 0.5f;   // 정사각형 가운데 = 왼쪽 위 + (한 변 − 1)/2
                bc.lensHoles[k][1] = holes_[k].cy - 0.5f;
                bc.lensHoles[k][2] = static_cast<float>(1.0 / LensPxPerB(holes_[k]));
                bc.lensHoles[k][3] = 1.0f;
            }
        }
        bc.bandCount = static_cast<uint32_t>(bands_.size());
        for (uint32_t k = 0; k < bc.bandCount; ++k) {
            bc.bands[k][0] = static_cast<float>(bands_[k].x);
            bc.bands[k][1] = static_cast<float>(bands_[k].y);
            bc.bands[k][2] = std::cos(bands_[k].angle);
            bc.bands[k][3] = std::sin(bands_[k].angle);
            bc.bandRow[k][0] = bandRow_[k];
            bc.bandRow[k][1] = bands_[k].w;
            bc.bandRow[k][2] = bands_[k].h;
            const RECT clip = BandClip(bands_[k], static_cast<int>(gpu_->width()), static_cast<int>(gpu_->height()));
            bc.bandClip[k][0] = clip.left;
            bc.bandClip[k][1] = clip.top;
            bc.bandClip[k][2] = clip.right;
            bc.bandClip[k][3] = clip.bottom;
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
    ID3D11ShaderResourceView* bandTex = bandSrv_.Get();
    ctx->PSSetShaderResources(6, 1, &bandTex);
    ID3D11ShaderResourceView* lensTable = lensTableSrv_.Get();   // 없으면 null (셰이더가 읽지 않음)
    ctx->PSSetShaderResources(8, 1, &lensTable);
    std::vector<RECT> dirty;
    const bool full = fullRedrawLeft_ > 0;
    auto bandVisible = [&](size_t k) { return k >= visible.size() || visible[k]; };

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

    // 1.5) 은하수 띠가 움직이는 프레임: 띠 자리의 배경(멈춰 있는 띠 포함)을 먼저 다시 깔고, 빛 점은 블랙홀 다음에 더함
    //      (블랙홀 정사각형과 겹치는 몇 줄은 블랙홀 그림이 위에 오게. 매 프레임 같은 순서라 깜빡이지 않음)
    if (bandRedraw_) {
        ID3D11ShaderResourceView* bg = bgSrv_.Get();
        ctx->PSSetShaderResources(4, 1, &bg);
        ctx->PSSetShader(bgPs_.Get(), nullptr, 0);
        for (size_t k = 0; k < bands_.size(); ++k) {
            if (!bandVisible(k)) continue;
            for (const RECT& r : bandDirty_[k]) {
                const D3D11_VIEWPORT vp = RectViewport(r);
                ctx->RSSetViewports(1, &vp);
                ctx->Draw(3, 0);
            }
        }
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
        hc.blackBg = (blackBg_ ? 1u : 0u) | (skyLens_ ? 2u : 0u);   // 2: 화면 전체 렌즈 (정사각형 밖 하늘도 읽음)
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
    // 3) 은하수 띠의 움직이는 빛
    if (bandRedraw_) {
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->VSSetShader(bandVs_.Get(), nullptr, 0);
        ID3D11ShaderResourceView* fx = bandFxSrv_.Get();
        ctx->VSSetShaderResources(7, 1, &fx);
        ID3D11Buffer* bcb = bandCb_.Get();
        ctx->VSSetConstantBuffers(2, 1, &bcb);
        ctx->PSSetShader(fxPs_.Get(), nullptr, 0);
        ctx->OMSetBlendState(addBlend_.Get(), nullptr, 0xFFFFFFFF);
        const int cw = static_cast<int>(gpu_->width()), ch = static_cast<int>(gpu_->height());
        for (size_t k = 0; k < bands_.size(); ++k) {
            if (!bandVisible(k) || bandDirty_[k].empty()) continue;
            const BandLayout& b = bands_[k];
            if (bandCount_[k] > 0) {
                // 뷰포트 = 이 띠의 모니터: 옆 모니터로 넘어가는 빛은 잘림. 좌표는 뷰포트 왼쪽 위 기준으로
                const RECT clip = BandClip(b, cw, ch);
                const D3D11_VIEWPORT vp = RectViewport(clip);
                const float unit = static_cast<float>(b.FxUnit());
                BandConstants bc{{vp.Width, vp.Height}, unit, b.h / unit,
                                 {static_cast<float>(b.x - clip.left), static_cast<float>(b.y - clip.top)},
                                 {std::cos(b.angle), std::sin(b.angle)}, bandFirst_[k], {}};
                D3D11_MAPPED_SUBRESOURCE m{};
                if (SUCCEEDED(ctx->Map(bandCb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
                    std::memcpy(m.pData, &bc, sizeof(bc));
                    ctx->Unmap(bandCb_.Get(), 0);
                }
                ctx->RSSetViewports(1, &vp);
                ctx->DrawInstanced(4, bandCount_[k], 0, 0);
            }
            dirty.insert(dirty.end(), bandDirty_[k].begin(), bandDirty_[k].end());
        }
        bandRedraw_ = false;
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
