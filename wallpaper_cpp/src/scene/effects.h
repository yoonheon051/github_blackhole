#pragma once
// 깃허브 사건에 반응하는 일회성 효과
//   - 빨려 드는 빛 (커밋·새 저장소): 원반을 따라 감겨 들다가 ISCO 를 넘으면 곤두박질, 붉어지며 사라짐
//   - 핫스팟 플레어 (PR 머지·릴리스): 원반 안쪽 가장자리에서 밝은 점이 몇 바퀴 돎 (도플러로 깜빡임)
//   - 오늘의 빛 (오늘 contribution): 늘어난 수만큼 작은 빛 조각이 들어와 1분 남짓 두세 바퀴 돌며 감겨 들다 사라짐
//
// CPU 는 '빛 점(가우스) 목록'만 만들고 (많아야 몇천 개, 0.1ms 안팎), 실제로 칠하는 건 GPU 가 함
// (점마다 작은 사각형 하나를 더하기 블렌딩). 효과가 없으면 아무것도 하지 않음.
// 좌표는 블랙홀 그림 기준 (-1 ~ 1, 픽셀 = c + x·c, c = (크기−1)/2) 이라 모니터 크기와 상관없이 같이 씀.
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "scene/github_state.h"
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

// 효과 모양을 정하는 난수
class FxRandom {
public:
    FxRandom() : gen_(std::random_device{}()) {}
    double Uniform(double lo, double hi) { return std::uniform_real_distribution<double>(lo, hi)(gen_); }

private:
    std::mt19937_64 gen_;
};

class HoleEffects {
public:
    static constexpr size_t kMaxSplats = 4096;   // GPU 버퍼 크기 (이보다 많으면 나머지는 버림)

    // 사건 → 효과 (kind: commit / repo / merge / release)
    void Trigger(const std::string& kind, int n, double now);
    // 오늘 contribution 수. 지난번보다 늘어난 만큼 오늘의 빛이 새로 들어옴 (처음에는 0 에서 늘어난 것으로 봄)
    void SetToday(int n);
    void Clear();
    bool Active() const {
        return !particles_.empty() || !spots_.empty() || !ambient_.empty() || !sstars_.empty() || !rocks_.empty();
    }
    // 소행성대: 남아 있는 작업 브랜치 하나 = 블랙홀 둘레 기울어진 고리를 도는 돌 하나.
    // 수가 줄면 (브랜치를 지우면) 그만큼 돌이 원반으로 감겨 들어 반짝 하고 사라짐
    void SetBelt(int branches);

    // S별: 블랙홀 둘레를 길쭉한 타원 궤도로 도는 별 (우리 은하 중심의 S2 처럼). 저장소 하나 = 별 하나
    struct SStarSpec {
        Rgb color;      // 저장소 언어 색
        float weight;   // 활동 비중 (가장 큰 것이 1)
        uint32_t seed;  // 궤도를 정하는 값 (저장소 이름에서)
    };
    void SetSStars(const std::vector<SStarSpec>& stars);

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
        double age, dur, r0, phi, bright;   // age: 화면에 그려진 시간 (음수면 아직 들어오기 전)
    };

    void Infall(int k, double now);
    void Flare(double now, double bright, double dur, int count);

    // 원반 위 점 하나 (+ 중력렌즈로 휜 상) 를 out 에 더함. 블랙홀 뒤에 가려졌으면 true
    bool Point(float rad, float phi, float amp, float sig, const Rgb& color, float lens, float lens2,
               float& px, float& py);
    void Splat(float px, float py, float sig, float amp, const Rgb& color);
    void ToPicture(double x, double y, float& px, float& py) const;

    struct SStar {
        double a, e, cosI, sinI, cosW, sinW, cosO, sinO, period, phase;
        float amp, sig;
        Rgb color;
    };
    void SStarAt(const SStar& s, double t, double& x, double& y, double& z) const;
    void DrawSStars(double now, float bright);
    struct Rock {
        double r, phi0, size, seed;
        double fall;   // 감겨 들기 시작하는 시각 (kInBelt = 고리에 있음, kPending = 곧 정함)
    };
    static constexpr double kInBelt = -1, kPending = -2;
    void BeltPoint(double r, double phi, double incl, double& x, double& y, double& z) const;
    void DrawBelt(double now, float bright);
    std::vector<Rock> rocks_;
    double lastFall_ = -1;

    // 블랙홀 둘레의 점 하나가 보이는 자리. 앞(z >= 0)이면 그대로 하나, 뒤면 중력렌즈로 휜 두 상 (그림자 안은 가려짐)
    struct Image {
        float x = 0, y = 0, mag = 0;   // 그림 좌표, 밝기 배율 (0 = 안 보임)
    };
    void LensImages(double x, double y, double z, Image (&im)[2]) const;
    void LensSplat(const Image (&im)[2], float sig, float amp, const Rgb& color);
    // 두 자리 사이를 빛 점으로 빈틈없이 채움 (꼬리 한 칸). 점 간격이 화면 거리 기준이라 빨라도 끊기지 않음
    void Streak(const Image (&a)[2], const Image (&b)[2], float sig, float ampA, float ampB, const Rgb& color);
    std::vector<SStar> sstars_;

    void DrawAmbient(double now, const Rgb& tint);
    void DrawParticles(double now, const Rgb& tint);
    double DrawSpots(double now, const Rgb& tint);

    FxRandom rng_;
    std::vector<Particle> particles_;
    std::vector<Spot> spots_;
    std::vector<Ambient> ambient_;
    int today_ = 0;   // 지난번에 받은 오늘 contribution 수
    double ambLast_ = -1;
    bool ambLastSet_ = false;

    // Build 하는 동안만 씀
    std::vector<FxSplat>* out_ = nullptr;
    float scale_ = 1;
};

std::vector<HoleEffects::SStarSpec> SStarsFromRepos(const std::vector<RepoActivity>& repos);

}  // namespace bh
