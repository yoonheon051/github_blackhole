#pragma once
// 깃허브 사건에 반응하는 일회성 효과 (effects.py HoleEffects 를 옮긴 것)
//   - 빨려 드는 빛 (커밋·새 저장소): 원반을 따라 감겨 들다가 ISCO 를 넘으면 곤두박질, 붉어지며 사라짐
//   - 핫스팟 플레어 (PR 머지·릴리스): 원반 안쪽 가장자리에서 밝은 점이 몇 바퀴 돎 (도플러로 깜빡임)
//   - 오늘의 빛 (오늘 contribution): 그 수만큼 작은 빛 조각이 1분 남짓 걸려 천천히 감겨 듦
//
// CPU 는 '빛 점(가우스) 목록'만 만들고 (많아야 몇천 개, 0.1ms 안팎), 실제로 칠하는 건 GPU 가 함
// (점마다 작은 사각형 하나를 더하기 블렌딩). 효과가 없으면 아무것도 하지 않음.
// 좌표는 블랙홀 그림 기준 (-1 ~ 1, 픽셀 = c + x·c, c = (크기−1)/2) 이라 모니터 크기와 상관없이 같이 씀.
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "scene/palette.h"

namespace bh {

// GPU 로 넘기는 빛 점 하나 (fx.hlsl 의 Splat 과 같은 모양, 32바이트)
struct FxSplat {
    float x, y;    // 그림 좌표 (-1 ~ 1)
    float sigma;   // 퍼짐 (그림 좌표 단위, c 를 곱하면 픽셀)
    float amp;     // 밝기
    float r, g, b;
    float pad;
};
static_assert(sizeof(FxSplat) == 32, "fx.hlsl 과 크기가 달라짐");

// 효과 모양을 정하는 난수. 비교 시험 때는 Python 이 뽑은 값(0~1)을 그대로 다시 씀
class FxRandom {
public:
    FxRandom() : gen_(std::random_device{}()) {}
    void SetReplay(std::vector<double> values) {
        replay_ = std::move(values);
        pos_ = 0;
    }
    double Uniform(double lo, double hi);

private:
    std::mt19937_64 gen_;
    std::vector<double> replay_;
    size_t pos_ = 0;
};

class HoleEffects {
public:
    static constexpr size_t kMaxSplats = 4096;   // GPU 버퍼 크기 (이보다 많으면 나머지는 버림)

    FxRandom& random() { return rng_; }

    // 사건 → 효과 (kind: commit / repo / merge / release)
    void Trigger(const std::string& kind, int n, double now);
    // 오늘의 빛 개수를 n 개로 맞춤
    void SetAmbient(int n, double now);
    void Clear();
    bool Active() const { return !particles_.empty() || !spots_.empty() || !ambient_.empty(); }

    // 지금 더할 빛. scale: 지금 그림의 크기 비율, tint: 팔레트 평균색 × 밝기
    // glow: 플레어가 밝을 때 빛 고리 둘레가 같이 밝아지는 정도 (색까지 곱한 값, 셰이더가 모양을 계산)
    void Build(double now, float scale, const Rgb& tint, std::vector<FxSplat>& out, Rgb& glow);

private:
    struct Particle {
        double start, dur, r0, bright;
        std::vector<float> rad, phi;   // 경로 (진행 비율 0~1 을 400 칸으로)
    };
    struct Spot {
        double start, dur, r, phi0, period, bright;
    };
    struct Ambient {
        double start, dur, r0, phi, bright;
    };

    void Infall(int k, double now);
    void Flare(double now, double bright, double dur, int count);
    Ambient NewAmbient(double now, bool fresh);

    // 원반 위 점 하나 (+ 중력렌즈로 휜 상) 를 out 에 더함. 블랙홀 뒤에 가려졌으면 true
    bool Point(float rad, float phi, float amp, float sig, const Rgb& color, float lens, float lens2,
               float& px, float& py);
    void Splat(float px, float py, float sig, float amp, const Rgb& color);
    void ToPicture(double x, double y, float& px, float& py) const;

    void DrawAmbient(double now, const Rgb& tint);
    void DrawParticles(double now, const Rgb& tint);
    double DrawSpots(double now, const Rgb& tint);

    FxRandom rng_;
    std::vector<Particle> particles_;
    std::vector<Spot> spots_;
    std::vector<Ambient> ambient_;
    double ambLast_ = -1;
    bool ambLastSet_ = false;

    // Build 하는 동안만 씀
    std::vector<FxSplat>* out_ = nullptr;
    float scale_ = 1;
};

}  // namespace bh
