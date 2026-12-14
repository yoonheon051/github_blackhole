#pragma once
// 화면 전체에 거는 블랙홀 렌즈 (아인슈타인 고리). 프로필 은하수 판과 Windows 배경화면이 같이 씀
//   충돌 변수 b(슈바르츠실트 반지름 단위)로 보이는 빛은 원래 하늘의 b − D·α(b) 자리에서 옴
//   D: 관찰자 거리 = LENS_A (BakeGeometry 의 별빛 휘기와 같은 값), α: 빛 궤도 방정식을 푼 꺾인 각 (작은 각 근사)
//   b − D·α = 0 인 곳이 아인슈타인 고리, 그 안쪽은 반대편 하늘이 뒤집혀 보임
#include <vector>

namespace bh::phys {

class SkyLens {
public:
    SkyLens();   // 빛 궤도 표를 한 번 계산 (수십~수백 ms). 꺾인 각만 남기고 나머지는 버림

    // b 로 보이는 빛의 원래 하늘 자리 비율 (b − D·α) / b. 빨려 들어가는 빛이면 false
    bool SourceRatio(double b, double& k) const;
    // 원래 하늘 β 자리의 빛이 보이는 b 중 밝은 쪽 (고리 바깥, 같은 방향). 움직이는 빛(유성·위성)을 옮길 때
    double ImageB(double beta) const;
    // 셰이더용 표: u = B_CRIT / b 를 0~1 에 n 칸 고르게 → D·α(b) / b  (1 − 값 = SourceRatio)
    std::vector<float> FactorTable(int n) const;

private:
    bool Deflection(double b, double& a) const;
    std::vector<double> b_, a_;   // a_: 빨려 들어가면 NaN
};

}  // namespace bh::phys
