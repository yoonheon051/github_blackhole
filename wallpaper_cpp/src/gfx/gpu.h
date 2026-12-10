#pragma once
// Direct3D 11 장치와 스왑체인
// - 그래픽 칩이 둘인 노트북(내장 + 외장)에서는 '전력을 적게 쓰는' 쪽(보통 내장)을 고름 → 외장 GPU 가 깨지 않음
// - 하드웨어 GPU 를 못 쓰면 WARP(Windows 기본 소프트웨어 렌더러, CPU 로 셰이더 실행)로 대신함
// - 화면에서 바뀐 곳(블랙홀 영역)만 알려 주는 Present1 + 내용이 남는 스왑체인으로 DWM 합성 비용도 줄임
#include <d3d11_1.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <vector>

namespace bh {

using Microsoft::WRL::ComPtr;

enum class PresentModel {
    Flip,   // DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL (기본, 가장 가벼움)
    Blit,   // DXGI_SWAP_EFFECT_SEQUENTIAL (flip 이 안 보이는 환경용 예비)
};

class Gpu {
public:
    bool Init(HWND hwnd, UINT width, UINT height, bool forceWarp, PresentModel model);
    // 화면 없이 텍스처에 그림 (비교용 스냅숏)
    bool InitOffscreen(UINT width, UINT height, bool forceWarp);
    // 그린 결과를 CPU 로 읽어 옴 (BGRA, 위에서 아래)
    bool Readback(std::vector<uint32_t>& out);

    // dirty: 이번 프레임에 바뀐 사각형들 (비어 있으면 화면 전체)
    HRESULT Present(const std::vector<RECT>& dirty);

    ID3D11Device* device() const { return device_.Get(); }
    ID3D11DeviceContext* context() const { return context_.Get(); }
    ID3D11RenderTargetView* backBufferRtv() const { return rtv_.Get(); }
    UINT width() const { return width_; }
    UINT height() const { return height_; }
    UINT bufferCount() const { return bufferCount_; }   // 내용이 남는 버퍼 수 (처음에 배경을 몇 번 칠해야 하는지)
    bool isWarp() const { return warp_; }
    const std::wstring& adapterName() const { return adapterName_; }

private:
    bool CreateDevice(bool forceWarp);

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<ID3D11RenderTargetView> rtv_;
    ComPtr<ID3D11Texture2D> offscreen_;
    UINT width_ = 0, height_ = 0, bufferCount_ = 1;
    bool warp_ = false;
    std::wstring adapterName_;
};

}  // namespace bh
