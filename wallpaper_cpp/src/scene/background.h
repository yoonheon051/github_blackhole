#pragma once
// 별이 박힌 우주 배경 (render.py make_space_background 를 옮긴 것)
// 켤 때 CPU 로 한 번만 만들어 GPU 텍스처로 올림. 블랙홀 주변 언어 색 빛은 셰이더가 더함 (색이 바뀌어도 다시 만들지 않게)
#include <cstdint>
#include <vector>

#include "scene/palette.h"

namespace bh {

struct HoleSpot {
    float cx, cy;   // 그림판(WorkerW) 좌표
    float radius;   // 그림자 반지름 (px)
};

// BGRA 8비트, 위에서 아래 순서. holes[0] 에서 멀수록 조금 더 어두움
std::vector<uint32_t> MakeSpaceBackground(int w, int h, const std::vector<HoleSpot>& holes);

// 블랙홀 주변 빛 세기를 정하는 값 (셰이더 SpotGlow 와 같은 식: exp(-(거리/(반지름×3.2))²)×0.11)
constexpr float kGlowReach = 3.2f;

}  // namespace bh
