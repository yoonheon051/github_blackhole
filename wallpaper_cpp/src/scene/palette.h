#pragma once
// 언어 색 팔레트와 블랙홀 크기·회전·열기 (triggers.py / render.py 의 같은 이름 함수들을 옮긴 것)
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace bh {

using Rgb = std::array<float, 3>;
using LangShares = std::vector<std::pair<std::string, float>>;   // {언어: 비중}

struct PaletteEntry {
    Rgb color;      // 가장 밝은 채널이 1
    float weight;   // 비중 (합 1)
};
using Palette = std::vector<PaletteEntry>;

constexpr Rgb kDefaultTint{1.0f, 0.55f, 0.2f};   // 언어를 모를 때: 주황
constexpr size_t kMaxPalette = 8;                 // 셰이더 상수 버퍼 크기
constexpr size_t kLangSlots = 27;                 // 색 표의 언어 26개 + 기본색 (triggers.py ALL_LANGS)

// 언어 표 순서의 비중 (triggers.py lang_weights). 언어 순서가 고정이라 비중만 서서히 바꿔도 색이 부드럽게 넘어감
using LangWeights = std::array<float, kLangSlots>;
LangWeights MakeLangWeights(const LangShares& shares);
bool IsKnownLanguage(const std::string& lang);   // 색 표에 있는 언어인지

// 비중 → 셰이더에 넘길 팔레트 (비중 있는 언어만, 언어 표 순서, 최대 8개)
Palette WeightsPalette(const LangWeights& w);
inline Palette MakePalette(const LangShares& shares) { return WeightsPalette(MakeLangWeights(shares)); }

// 'Kotlin' / 'Python,Kotlin' / 'Python:3,Kotlin:1'
LangShares ParseLangs(const std::string& text);
std::string DescribeLangs(const LangShares& shares);

// 팔레트 전체를 빛처럼 섞은 한 가지 색 (배경 은은한 빛에 씀)
Rgb PaletteAverage(const Palette& p);

// 원반 열기(1: 뜨거움 → 0: 다 식음)에 따라 붉은빛 쪽으로 바꾼 팔레트, 밝기 배율 (render.py cool_palette / cool_dim)
Palette CoolPalette(const Palette& p, float heat);
float CoolDim(float heat);

float ContribToScale(int count);       // 최근 7일 contribution → 크기 비율 (0.55 ~ 1.0)
float IdleToHeat(float idleHours);     // 마지막 활동 뒤 지난 시간 → 열기
float StreakToSpin(int streak);        // 연속 작업 일수 → 회전 속도 배율 (1.0 ~ 1.6)
float SpinToKerr(float spin);          // 회전 속도 배율 → 블랙홀 자전 빠르기 (예전 blackhole.py target_kerr. 리눅스 Python 판은 blackhole_linux.py Scene)

}  // namespace bh
