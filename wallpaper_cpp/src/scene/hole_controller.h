#pragma once
// 깃허브 상태가 정한 '목표'로 블랙홀을 부드럽게 바꿈 (blackhole.py HoleController 를 옮긴 것)
//   - 색: 매 프레임 조금씩 목표 비중으로 섞음 (1.5초 시간 상수)
//   - 회전: 스트릭에 따라 빨라짐. 시간 대신 '돈 양(phase)'을 쌓아서 속도가 바뀌어도 튀지 않음 (3초)
//   - 열기: 오래 쉬면 식음 (4초). 0.02 단위로만 바뀜
//   - 크기·자전: 새 그림을 굽는 건 무거우니, 조금씩(0.03, 0.05) 여러 번 나눠서 워커 스레드에 맡김
#include "scene/palette.h"
#include "scene/state_source.h"

namespace bh {

struct HoleTargets {
    LangWeights weights{};
    float scale = 1;   // 블랙홀 크기 비율
    float spin = 1;    // 회전 속도 배율
    float heat = 1;    // 열기
};

HoleTargets TargetsFromState(const GithubState& s);

class HoleController {
public:
    explicit HoleController(const HoleTargets& t);

    void SetTargets(const HoleTargets& t) { target_ = t; }
    void Update(double dt);

    double tw() const;   // 원반이 돈 양 (render.py 의 t × SPIN_SPEED)

    // 지금 그릴 값
    Palette palette() const;   // 식은 정도까지 반영
    float dim() const { return CoolDim(heatQ_); }
    Rgb tint() const { return PaletteAverage(palette()); }   // 배경 은은한 빛

    // 굽기: 지금 구운 크기·자전과 목표가 다르면 다음에 구울 값을 돌려줌 (조금씩 다가감)
    bool NextBake(float bakedScale, float bakedKerr, float& scale, float& kerr) const;
    float targetKerr() const { return SpinToKerr(target_.spin); }

    // 배경 빛 색을 다시 칠해야 할 만큼 바뀌었는지 (blackhole.py: 비중 0.01 이상 또는 열기 단계)
    bool BackgroundChanged() const;
    void MarkBackgroundPainted();

private:
    HoleTargets target_;
    LangWeights weights_{};
    double phase_ = 0;
    float spin_ = 1, heat_ = 1, heatQ_ = 1;
    LangWeights bgWeights_{};
    float bgHeatQ_ = -1;
};

}  // namespace bh
