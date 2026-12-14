#pragma once
// OpenGL ES 3.0 렌더러 (gfx/renderer.* 의 D3D11 판을 옮긴 것. 리눅스 판·프로필 GIF 가 씀)
//
// 그리는 순서 (매 프레임 그림판 전체를 다시 그림. 영상은 이전 프레임이 남아 있지 않으므로)
//   1) 우주 배경 + 블랙홀 주변 언어 색 빛 (화면 전체, 텍스처 한 번 읽기)
//   2) 블랙홀 정사각형 (별빛 휜 배경 + 블랙홀)
//   3) 사건 효과 빛 점 (있을 때만, 더하기 블렌딩)
//
// 셰이더 계산은 D3D 판(hole.hlsl)과 한 줄씩 같음. 다른 점은 좌표뿐:
// GL 은 왼쪽 아래가 원점이라 셰이더가 uCanvasH 로 뒤집어서 D3D 판과 같은 '그림판 좌표'로 계산함.
// 그래서 화면에 바로 그리면 똑바로 보이고, glReadPixels 로 읽으면 아래 줄부터 나옴 (ReadPixels 가 뒤집어 줌).
//
// 모든 함수는 GL 컨텍스트가 붙은 스레드에서만 부를 것.
#include <cstdint>
#include <string>
#include <vector>

#include <GLES3/gl3.h>

#include "physics/blackhole_model.h"
#include "scene/effects.h"
#include "scene/palette.h"

namespace bh {

struct HoleLayout {
    int cx, cy;   // 그림판 좌표 (블랙홀 가운데)
    int size;     // 정사각형 한 변 (px). 그림판 밖으로 나가도 됨 (나간 부분은 잘림)
};

struct SceneParams {
    Palette palette;     // 식은 정도까지 반영한 팔레트
    float dim = 1;       // 밝기 배율
    float scale = 1;     // 블랙홀 크기 비율
    float kerr = 0;      // 블랙홀 자전 빠르기 (0~1)
};

class GlesRenderer {
public:
    GlesRenderer() = default;
    GlesRenderer(const GlesRenderer&) = delete;
    GlesRenderer& operator=(const GlesRenderer&) = delete;
    ~GlesRenderer() { Release(); }

    // geometry: scene.scale·kerr 로 구운 것 (크기 = hole.size). blackBg: 배경 대신 검정 (Python 과 비교용)
    bool Init(int canvasW, int canvasH, const HoleLayout& hole, const SceneParams& scene,
              const phys::HoleGeometry& geometry, bool blackBg = false);
    // GL 자원을 모두 놓아줌 (컨텍스트가 아직 살아 있을 때). Init 을 다시 불러도 됨
    void Release();
    bool ready() const { return holeProg_ != 0; }
    const std::string& error() const { return error_; }

    // 지금 바인드된 프레임버퍼(그림판 크기)에 그림. tw: 원반이 돈 양 (render.py 의 t × SPIN_SPEED)
    void Draw(double tw);
    // 바인드된 프레임버퍼를 읽어서 위에서 아래 순서 BGRA 로 (D3D 판 스냅숏 BMP 와 같은 모양)
    std::vector<uint32_t> ReadPixelsBgra() const;

    // ---- 실시간 반영 ----
    bool SetLook(const Palette& palette, float dim);   // 색·밝기. 바뀌었으면 true
    void SetTint(const Rgb& tint);                      // 배경 빛 색
    // 우주 배경 그림에 빛을 더함 (그림판 크기 BGRA). 블랙홀 렌즈가 배경과 같이 휘게 비춤 (은하수 띠)
    bool AddToBackground(const std::vector<uint32_t>& add);
    // 우주 배경 그림을 통째로 바꿈 (그림판 크기 BGRA). 렌즈를 CPU 에서 미리 입힌 배경 (아인슈타인 고리)
    bool SetBackground(const std::vector<uint32_t>& pixels);
    bool ReplaceGeometry(const phys::HoleGeometry& baked, float scale, float kerr);
    float bakedScale() const { return scene_.scale; }
    float bakedKerr() const { return scene_.kerr; }
    const HoleLayout& hole() const { return hole_; }
    int canvasW() const { return canvasW_; }
    int canvasH() const { return canvasH_; }

    // ---- 사건 효과 ----
    void SetEffects(const std::vector<FxSplat>& splats, const Rgb& glow);

private:
    struct Geometry {
        GLuint a = 0, b = 0, lens = 0;
    };
    bool Fail(const std::string& what);
    bool CreatePrograms();
    bool CreateDiskTexture();
    bool CreateBackground();
    bool UploadGeometry(const phys::HoleGeometry& g, Geometry& out);
    void DeleteGeometry(Geometry& g);
    void SetCommonUniforms(GLuint prog) const;

    int canvasW_ = 0, canvasH_ = 0;
    HoleLayout hole_{};
    SceneParams scene_;
    bool blackBg_ = false;
    Rgb tint_{};
    std::string error_;

    GLuint vao_ = 0;   // 정점 속성 없는 그리기용 (GLES 3 은 VAO 가 바인드돼 있어야 그릴 수 있음)
    GLuint bgProg_ = 0, holeProg_ = 0, fxProg_ = 0;
    GLuint bgTex_ = 0, diskTex_ = 0;
    Geometry geom_;

    GLuint fxVao_ = 0, fxBuf_ = 0;
    GLsizei fxCount_ = 0;
    Rgb fxGlow_{};
};

}  // namespace bh
