#include "gfx/gpu.h"

#include "common/log.h"

#include <algorithm>

namespace bh {
namespace {

constexpr D3D_FEATURE_LEVEL kLevels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                         D3D_FEATURE_LEVEL_10_0};

HRESULT CreateOn(IDXGIAdapter* adapter, D3D_DRIVER_TYPE type, ComPtr<ID3D11Device>& dev,
                 ComPtr<ID3D11DeviceContext>& ctx) {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    HRESULT hr = D3D11CreateDevice(adapter, type, nullptr, flags, kLevels, static_cast<UINT>(std::size(kLevels)),
                                   D3D11_SDK_VERSION, &dev, nullptr, &ctx);
#ifdef _DEBUG
    if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING) {   // 디버그 레이어가 없는 PC
        flags &= ~D3D11_CREATE_DEVICE_DEBUG;
        hr = D3D11CreateDevice(adapter, type, nullptr, flags, kLevels, static_cast<UINT>(std::size(kLevels)),
                               D3D11_SDK_VERSION, &dev, nullptr, &ctx);
    }
#endif
    return hr;
}

}  // namespace

bool Gpu::CreateDevice(bool forceWarp) {
    if (!forceWarp) {
        // 1순위: 전력을 가장 적게 쓰는 하드웨어 GPU (내장 + 외장 노트북에서 내장 쪽)
        ComPtr<IDXGIFactory6> factory;
        if (SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)))) {
            ComPtr<IDXGIAdapter1> adapter;
            for (UINT i = 0; factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_MINIMUM_POWER,
                                                                 IID_PPV_ARGS(&adapter)) != DXGI_ERROR_NOT_FOUND;
                 ++i) {
                DXGI_ADAPTER_DESC1 desc{};
                adapter->GetDesc1(&desc);
                if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;   // Microsoft Basic Render Driver 는 건너뜀
                if (SUCCEEDED(CreateOn(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, device_, context_))) {
                    adapterName_ = desc.Description;
                    warp_ = false;
                    return true;
                }
            }
        }
        Log(L"하드웨어 GPU 를 쓸 수 없어서 WARP(CPU)로 그림");
    }
    // 2순위: WARP (CPU 가 셰이더를 실행. 원격 데스크톱·가상 머신·드라이버 문제일 때)
    HRESULT hr = CreateOn(nullptr, D3D_DRIVER_TYPE_WARP, device_, context_);
    if (FAILED(hr)) {
        LogHr(L"D3D11 WARP 장치 만들기", hr);
        return false;
    }
    adapterName_ = L"WARP (소프트웨어)";
    warp_ = true;
    return true;
}

bool Gpu::Init(HWND hwnd, UINT width, UINT height, bool forceWarp, PresentModel model) {
    width_ = width;
    height_ = height;
    if (!CreateDevice(forceWarp)) return false;

    // 화면에 아직 안 나간 프레임을 1개까지만 쌓음 (지연·메모리 최소)
    ComPtr<IDXGIDevice1> dxgiDevice;
    device_.As(&dxgiDevice);
    dxgiDevice->SetMaximumFrameLatency(1);

    // 스왑체인은 장치를 만든 어댑터의 팩토리로 만들어야 함
    ComPtr<IDXGIAdapter> adapter;
    dxgiDevice->GetAdapter(&adapter);
    ComPtr<IDXGIFactory2> factory;
    adapter->GetParent(IID_PPV_ARGS(&factory));

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    if (model == PresentModel::Flip) {
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;   // 버퍼 내용이 남아서 바뀐 곳만 다시 그리면 됨
        desc.BufferCount = 2;
    } else {
        desc.SwapEffect = DXGI_SWAP_EFFECT_SEQUENTIAL;
        desc.BufferCount = 1;
    }
    bufferCount_ = desc.BufferCount;

    HRESULT hr = factory->CreateSwapChainForHwnd(device_.Get(), hwnd, &desc, nullptr, nullptr, &swapChain_);
    if (FAILED(hr)) {
        LogHr(model == PresentModel::Flip ? L"flip 스왑체인 만들기" : L"blit 스왑체인 만들기", hr);
        return false;
    }
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);

    ComPtr<ID3D11Texture2D> back;
    swapChain_->GetBuffer(0, IID_PPV_ARGS(&back));
    hr = device_->CreateRenderTargetView(back.Get(), nullptr, &rtv_);
    if (FAILED(hr)) {
        LogHr(L"백 버퍼 RTV 만들기", hr);
        return false;
    }
    return true;
}

bool Gpu::InitOffscreen(UINT width, UINT height, bool forceWarp) {
    width_ = width;
    height_ = height;
    if (!CreateDevice(forceWarp)) return false;
    D3D11_TEXTURE2D_DESC td{};
    td.Width = width;
    td.Height = height;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    HRESULT hr = device_->CreateTexture2D(&td, nullptr, &offscreen_);
    if (SUCCEEDED(hr)) hr = device_->CreateRenderTargetView(offscreen_.Get(), nullptr, &rtv_);
    if (FAILED(hr)) {
        LogHr(L"오프스크린 텍스처 만들기", hr);
        return false;
    }
    bufferCount_ = 1;
    return true;
}

bool Gpu::Readback(std::vector<uint32_t>& out) {
    ComPtr<ID3D11Resource> src;
    rtv_->GetResource(&src);
    D3D11_TEXTURE2D_DESC td{};
    td.Width = width_;
    td.Height = height_;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_STAGING;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(device_->CreateTexture2D(&td, nullptr, &staging))) return false;
    context_->CopyResource(staging.Get(), src.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
    out.resize(static_cast<size_t>(width_) * height_);
    for (UINT y = 0; y < height_; ++y) {
        memcpy(&out[static_cast<size_t>(y) * width_], static_cast<const uint8_t*>(m.pData) + static_cast<size_t>(y) * m.RowPitch,
               width_ * 4);
    }
    context_->Unmap(staging.Get(), 0);
    return true;
}

HRESULT Gpu::Present(const std::vector<RECT>& dirty) {
    DXGI_PRESENT_PARAMETERS pp{};
    std::vector<RECT> clipped;
    if (!dirty.empty()) {
        clipped.reserve(dirty.size());
        for (RECT r : dirty) {
            r.left = std::clamp<LONG>(r.left, 0, static_cast<LONG>(width_));
            r.right = std::clamp<LONG>(r.right, 0, static_cast<LONG>(width_));
            r.top = std::clamp<LONG>(r.top, 0, static_cast<LONG>(height_));
            r.bottom = std::clamp<LONG>(r.bottom, 0, static_cast<LONG>(height_));
            if (r.left < r.right && r.top < r.bottom) clipped.push_back(r);
        }
        if (clipped.empty()) return S_OK;
        pp.DirtyRectsCount = static_cast<UINT>(clipped.size());
        pp.pDirtyRects = clipped.data();
    }
    // 동기화 간격 1: 모니터 주사율에 맞춰 내보냄 (찢어짐 없음). 프레임 간격 조절은 렌더 루프가 함
    // flip 모델이어도 D3D11 에서는 0번 버퍼가 늘 '다음에 그릴 버퍼'라서 RTV 를 다시 만들 필요 없음
    return swapChain_->Present1(1, 0, &pp);
}

}  // namespace bh
