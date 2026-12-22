#include "scene/palette.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "physics/constants.h"

namespace bh {
namespace {

// 깃허브(linguist) 언어 색
struct LangColor {
    const char* name;
    const char* hex;
};
constexpr LangColor kLangColors[] = {
    {"Python", "#3572A5"},     {"Kotlin", "#A97BFF"}, {"Java", "#b07219"},     {"JavaScript", "#f1e05a"},
    {"TypeScript", "#3178c6"}, {"Dart", "#00B4AB"},   {"HTML", "#e34c26"},     {"CSS", "#663399"},
    {"C", "#555555"},          {"C++", "#f34b7d"},    {"C#", "#7355dd"},       {"Go", "#00ADD8"},
    {"Rust", "#dea584"},       {"Swift", "#F05138"},  {"Shell", "#89e051"},    {"PowerShell", "#012456"},
    {"Jupyter Notebook", "#DA5B0B"}, {"Ruby", "#701516"}, {"PHP", "#4F5D95"},  {"Vue", "#41b883"},
    {"Svelte", "#ff3e00"},     {"Lua", "#000080"},    {"R", "#198CE7"},        {"Scala", "#c22d40"},
    {"Objective-C", "#438eff"}, {"Batchfile", "#C1F12E"},
};
static_assert(std::size(kLangColors) + 1 == kLangSlots, "언어 표와 kLangSlots 가 다름");

constexpr int kContribFull = phys::CONTRIB_FULL;
constexpr float kMinScale = static_cast<float>(phys::MIN_SCALE), kMaxScale = static_cast<float>(phys::MAX_SCALE);

int LangIndex(const std::string& lang) {
    for (size_t i = 0; i < std::size(kLangColors); ++i) {
        if (lang == kLangColors[i].name) return static_cast<int>(i);
    }
    return -1;
}

Rgb SlotTint(size_t slot) {
    // 언어 색을 빛나는 색으로 (가장 밝은 채널을 1로 맞춤). 마지막 칸은 기본색
    if (slot >= std::size(kLangColors)) return kDefaultTint;
    const unsigned v = static_cast<unsigned>(std::strtoul(kLangColors[slot].hex + 1, nullptr, 16));
    const float r = ((v >> 16) & 255) / 255.0f, g = ((v >> 8) & 255) / 255.0f, b = (v & 255) / 255.0f;
    const float m = std::max({r, g, b, 1e-3f});
    return {r / m, g / m, b / m};
}

std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

}  // namespace

bool IsKnownLanguage(const std::string& lang) { return LangIndex(lang) >= 0; }

LangWeights MakeLangWeights(const LangShares& shares) {
    LangWeights w{};
    for (const auto& [lang, v] : shares) {
        const int i = LangIndex(lang);
        if (i >= 0 && v > 0) w[i] += v;   // 색 표에 없는 언어는 뺌
    }
    float sum = 0;
    for (float v : w) sum += v;
    if (sum <= 0) {
        w.back() = 1.0f;   // 전부 모르면 기본색
        sum = 1.0f;
    }
    for (float& v : w) v /= sum;
    return w;
}

Palette WeightsPalette(const LangWeights& w) {
    // 비중이 아주 작은 언어는 빼되(색이 바뀌는 중엔 여럿이 조금씩 남아 있음), 많아도 8개까지만
    std::vector<size_t> use;
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] > 1e-4f) use.push_back(i);
    }
    if (use.size() > kMaxPalette) {
        std::partial_sort(use.begin(), use.begin() + kMaxPalette, use.end(),
                          [&](size_t a, size_t b) { return w[a] > w[b]; });
        use.resize(kMaxPalette);
        std::sort(use.begin(), use.end());
    }
    Palette p;
    float sum = 0;
    for (size_t i : use) {
        p.push_back({SlotTint(i), w[i]});
        sum += w[i];
    }
    if (p.empty()) return {{kDefaultTint, 1.0f}};
    for (auto& e : p) e.weight /= sum;
    return p;
}

LangShares TopLanguage(const LangShares& shares) {
    const auto top = std::max_element(shares.begin(), shares.end(),
                                      [](const auto& a, const auto& b) { return a.second < b.second; });
    return top == shares.end() ? LangShares{} : LangShares{{top->first, 1.0f}};
}

LangShares ParseLangs(const std::string& text) {
    LangShares out;
    std::stringstream ss(text);
    std::string part;
    float tot = 0;
    while (std::getline(ss, part, ',')) {
        const size_t colon = part.find(':');
        const std::string name = Trim(part.substr(0, colon));
        const float w = colon == std::string::npos ? 1.0f : std::strtof(part.c_str() + colon + 1, nullptr);
        if (!name.empty() && w > 0) {
            out.emplace_back(name, w);
            tot += w;
        }
    }
    for (auto& kv : out) kv.second /= tot;
    return out;
}

std::string DescribeLangs(const LangShares& shares) {
    if (shares.empty()) return "모름(기본색)";
    LangShares sorted = shares;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::string out;
    for (const auto& [lang, v] : sorted) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s%s %d%%", out.empty() ? "" : " · ", lang.c_str(),
                      static_cast<int>(std::lround(v * 100)));
        out += buf;
    }
    return out;
}

Rgb PaletteAverage(const Palette& p) {
    Rgb lin{0, 0, 0};
    float tw = 0;
    for (const auto& e : p) {
        for (int c = 0; c < 3; ++c) lin[c] += std::pow(e.color[c], 2.2f) * e.weight;
        tw += e.weight;
    }
    if (tw <= 0) return kDefaultTint;
    Rgb c;
    for (int i = 0; i < 3; ++i) c[i] = std::pow(lin[i] / tw, 1 / 2.2f);
    const float m = std::max({c[0], c[1], c[2], 1e-3f});
    return {c[0] / m, c[1] / m, c[2] / m};
}

Palette CoolPalette(const Palette& p, float heat) {
    Palette out = p;
    const float cool = 1.0f - heat;
    if (cool > 0) {
        for (auto& e : out) {
            for (int c = 0; c < 3; ++c) {
                e.color[c] = static_cast<float>(e.color[c] * (1 - phys::COOL_MIX * cool) +
                                                phys::COOL_TINT[c] * (phys::COOL_MIX * cool));
            }
        }
    }
    return out;
}

float CoolDim(float heat) {
    return static_cast<float>(1.0 - phys::COOL_DIM * (1.0 - heat));
}

float ContribToScale(int count) {
    float f = std::log1p(std::max(count, 0) / 2.0f) / std::log1p(kContribFull / 2.0f);   // 음수면 NaN 이 됨
    f = std::clamp(f, 0.0f, 1.0f);
    return kMinScale + (kMaxScale - kMinScale) * f;
}

float IdleToHeat(float idleHours) {
    if (!std::isfinite(idleHours)) idleHours = 0;   // NaN 은 clamp 를 지나감
    const double f = (idleHours - phys::COOL_START_H) / (phys::COOL_FULL_H - phys::COOL_START_H);
    return static_cast<float>(1.0 - std::clamp(f, 0.0, 1.0));
}

float StreakToSpin(int streak) {
    return static_cast<float>(1.0 + (phys::MAX_SPIN - 1.0) * std::clamp(streak, 0, phys::STREAK_FULL) / phys::STREAK_FULL);
}

float SpinToKerr(float spin) {
    const double k = (spin - 1.0) / std::max(phys::MAX_SPIN - 1.0, 1e-6);
    return static_cast<float>(std::round(phys::SPIN_A_MAX * std::clamp(k, 0.0, 1.0) * 1000) / 1000);
}

}  // namespace bh
