#pragma once
// render.py·triggers.py 위쪽 설정값과 같아야 함 (프로필 GIF 와 같은 모습 유지).
// 셰이더(gfx/shaders/hole.hlsl, gles/shaders/hole.frag)에 적힌 같은 이름의 값까지 tests/check_parity.py 가 CI 에서 확인함
#include <cmath>

namespace bh::phys {

constexpr double kPi = 3.14159265358979323846;

constexpr double SPIN_SPEED = 0.9;     // 회전 속도 (원반 안쪽 끝이 도는 빠르기, 라디안/초)
constexpr double DISK_INCL_DEG = 7;    // 원반 면을 올려다보는 각도
constexpr double ROLL_DEG = 0;         // 블랙홀 전체 기울기
constexpr double DOPPLER = 0.12;       // 다가오는 쪽(왼쪽)이 더 밝은 정도
constexpr double DISK_GAIN = 1.35;     // 원반 밝기
constexpr double GLOW = 0.06;          // 원반 둘레 은은한 번짐 세기
constexpr double LENS_A = 9.0;         // 뒤쪽 별빛이 휘는 세기
constexpr double SPIN_A_MAX = 0.75;    // 가장 오래 이어진 스트릭일 때 블랙홀 자전 빠르기
constexpr double FLOW_PERIOD = 9.0;    // 원반 무늬 두 장을 번갈아 섞는 주기
constexpr double HORIZON = 0.24;       // 그림자 반지름, 창 반지름 대비
const double B_CRIT = 1.5 * std::sqrt(3.0);   // 그림자 반지름 (슈바르츠실트 반지름 단위)
constexpr double R_IN = 2.3;           // 원반 안쪽 끝 (슈바르츠실트 반지름 단위)
constexpr double MIX_SHARPNESS = 2.5;  // 여러 색 경계의 선명함
constexpr double COOL_TINT[3] = {1.0, 0.30, 0.10};
constexpr double COOL_MIX = 0.8;
constexpr double COOL_DIM = 0.5;

// 원반 무늬 표 크기
constexpr int TEX_R = 256, TEX_P = 1024, TEX_LEVELS = 5;

// triggers.py
constexpr int CONTRIB_DAYS = 7;          // contribution 을 셀 기간 (일)
constexpr int CONTRIB_FULL = 70;         // 이 수에 닿으면 최대 크기
constexpr double MIN_SCALE = 0.55, MAX_SCALE = 1.0;
constexpr int LANG_FALLBACK_DAYS = 30;   // 색: 최근 CONTRIB_DAYS 일에 언어를 모르면 이 기간으로 봄
constexpr int MIX_TOP = 3;               // 색을 섞을 최대 언어 수
constexpr double MIX_MIN_SHARE = 0.12;   // 이보다 비중이 작은 언어는 섞지 않음
constexpr double GITHUB_POLL_S = 15 * 60;
constexpr double MAX_SPIN = 1.6;         // 가장 빠를 때 회전 속도 배율
constexpr int STREAK_FULL = 14;
constexpr double COOL_START_H = 24, COOL_FULL_H = 24 * 7;

}  // namespace bh::phys
