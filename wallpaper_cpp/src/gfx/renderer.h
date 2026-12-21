#pragma once
// 그리기 순서
//   켤 때: 블랙홀 크기마다 빛 길 계산을 한 번 굽고(physics) 텍스처로 올림. 같은 크기 모니터끼리는 같이 씀
//   1) 처음 몇 프레임(스왑체인 버퍼 수만큼): 우주 배경을 화면 전체에
//   2) 매 프레임: 보이는 모니터의 블랙홀 정사각형만 (별빛 휜 배경 + 블랙홀을 한 번에)
//   3) Present 에 '바뀐 곳 = 블랙홀 영역'만 알려 줌 → DWM 도 그 부분만 다시 합성
#include <cstdint>
#include <memory>
#include <vector>

#include "gfx/gpu.h"
#include "physics/blackhole_model.h"
#include "physics/sky_lens.h"
#include "scene/background.h"
#include "scene/effects.h"
#include "scene/galaxy_band.h"
#include "scene/palette.h"

namespace bh {

struct HoleLayout {
    int cx, cy;   // 그림판 좌표 (모니터 가운데)
    int size;     // 정사각형 한 변 (px)
    // 이 블랙홀의 모니터 (그림판 좌표, 오른쪽·아래 끝 미포함). 비어 있으면 그림판 전체
    //   화면 전체 렌즈·주변 빛은 픽셀이 있는 모니터의 블랙홀 것만 씀 (모니터 크기가 달라도 경계가 모니터 경계와 같게)
    int areaL = 0, areaT = 0, areaR = 0, areaB = 0;
    bool HasArea() const { return areaR > areaL && areaB > areaT; }
    bool Contains(double x, double y) const {
        return !HasArea() || (x >= areaL && x < areaR && y >= areaT && y < areaB);
    }
};

struct SceneParams {
    Palette palette;     // 식은 정도까지 반영한 팔레트
    float dim = 1;       // 밝기 배율
    float scale = 1;     // 블랙홀 크기 비율
    float kerr = 0;      // 블랙홀 자전 빠르기 (0~1)
    bool fullLens = false;   // 블랙홀 렌즈를 화면 전체에 (아인슈타인 고리. 비스듬한 은하수가 블랙홀 바로 뒤를 지날 때)
};

class Renderer {
public:
    // blackBg: 배경 대신 검정 (블랙홀만 확인하는 스냅숏용)
    // bands: 은하수 띠 (holes 와 같은 모니터 순서, 비우면 없음)
    bool Init(Gpu& gpu, const std::vector<HoleLayout>& holes, const SceneParams& scene, bool blackBg = false,
              const std::vector<BandLayout>& bands = {});

    // tw: 원반이 돈 양 (초 × SPIN_SPEED). 보이는 블랙홀만 그리고 화면에 내보냄
    HRESULT DrawAndPresent(double tw, const std::vector<bool>& visible);
    // 그리기만 (스냅숏용). 바뀐 사각형을 돌려줌 (비어 있으면 전체)
    std::vector<RECT> Draw(double tw, const std::vector<bool>& visible);

    // 다음 프레임에 화면 전체(배경 포함)를 다시 칠함
    void InvalidateAll() { fullRedrawLeft_ = gpu_ ? gpu_->bufferCount() : 1; }

    // ---- 실시간 반영 (5단계) ----
    // 색·밝기: 매 프레임 바꿔도 가벼움 (상수 버퍼만). 바뀌었으면 true
    bool SetLook(const Palette& palette, float dim);
    float bakedScale() const { return scene_.scale; }
    float bakedKerr() const { return scene_.kerr; }
    std::vector<int> GeometrySizes() const;   // 구워야 하는 크기들 (워커 스레드가 이 크기로 BakeGeometry)
    // 워커가 구운 결과(GeometrySizes 순서)를 올려서 바꿔 끼움
    bool ReplaceGeometry(const std::vector<phys::HoleGeometry>& baked, float scale, float kerr);
    // 배경 빛 색 (상수 버퍼만 바꾸고 화면 전체를 한 번 다시 칠함)
    void SetTint(const Rgb& tint);

    // ---- 사건 효과 (6단계) ----
    // 다음 Draw 때 모든 블랙홀 위에 더할 빛 점과 플레어 주변 빛. 비우면 효과 없음 (추가 비용 0)
    void SetEffects(const std::vector<FxSplat>& splats, const Rgb& glow);

    // ---- 은하수 띠 ----
    // 멈춰 있는 부분을 다시 그려서 올림 (깃허브 값이 바뀔 때만. 화면 전체를 한 번 다시 칠함)
    void SetBandLook(const BandLook& look);
    const std::vector<BandLayout>& bands() const { return bands_; }
    // 움직이는 부분 (띠마다 빛 점 목록). redraw 가 false 면 이번 프레임엔 띠를 그대로 둠 (앞 프레임 그림이 남음)
    void SetBandEffects(const std::vector<std::vector<FxSplat>>& perBand, bool redraw);

private:
    struct Geometry {   // 블랙홀 크기 하나의 구운 결과 (GPU 텍스처)
        int size = 0;
        ComPtr<ID3D11ShaderResourceView> a, b, lens;
    };
    bool CreateBackground();
    void UploadBackgroundConstants();
    std::vector<HoleSpot> BackgroundSpots() const;
    bool CreateDiskTexture();
    bool CreateEffects();
    bool UploadGeometry(const phys::HoleGeometry& g, int size, Geometry& out);
    bool CreateLensTable();
    // 화면 전체 렌즈: 블랙홀 중심(그림판 px)과 충돌 변수 1 이 몇 px 인지
    double LensPxPerB(const HoleLayout& hl) const;
    void LensSplats(std::vector<std::vector<FxSplat>>& perBand) const;   // 움직이는 빛도 휜 하늘 자리로

    Gpu* gpu_ = nullptr;
    std::vector<HoleLayout> holes_;
    std::vector<int> holeGeom_;   // 블랙홀마다 쓰는 geoms_ 번호
    std::vector<Geometry> geoms_;
    SceneParams scene_;
    bool blackBg_ = false;
    UINT fullRedrawLeft_ = 0;

    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> bgPs_, holePs_;
    ComPtr<ID3D11Buffer> holeCb_, bgCb_;
    Rgb tint_{};
    ComPtr<ID3D11ShaderResourceView> bgSrv_, diskSrv_, lensTableSrv_;
    std::unique_ptr<phys::SkyLens> skyLens_;   // fullLens 일 때만
    ComPtr<ID3D11RasterizerState> raster_;

    // 사건 효과
    ComPtr<ID3D11VertexShader> fxVs_;
    ComPtr<ID3D11PixelShader> fxPs_;
    ComPtr<ID3D11Buffer> fxBuf_;
    ComPtr<ID3D11ShaderResourceView> fxSrv_;
    ComPtr<ID3D11BlendState> addBlend_;
    UINT fxCount_ = 0;
    Rgb fxGlow_{};

    // 은하수 띠
    bool CreateBand();
    std::vector<BandLayout> bands_;
    std::vector<int> bandRow_;   // 띠마다 gBandTex 에서 시작하는 줄
    ComPtr<ID3D11Texture2D> bandTex_;
    ComPtr<ID3D11ShaderResourceView> bandSrv_;
    ComPtr<ID3D11VertexShader> bandVs_;
    ComPtr<ID3D11Buffer> bandBuf_, bandCb_;
    ComPtr<ID3D11ShaderResourceView> bandFxSrv_;
    std::vector<UINT> bandFirst_, bandCount_;
    // 띠마다 지난번 빛 점 자리, 이번에 다시 그릴 곳. 멀리 떨어진 빛 점(반짝임·오늘 별)은 따로따로 작은 사각형으로
    std::vector<std::vector<RECT>> bandPrev_, bandDirty_;
    bool bandRedraw_ = false;
};

}  // namespace bh
