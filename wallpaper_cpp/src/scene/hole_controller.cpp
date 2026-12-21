#include "scene/hole_controller.h"

#include <algorithm>
#include <cmath>

#include "physics/constants.h"

namespace bh {
namespace {
constexpr float kScaleStep = 0.03f;   // 한 번에 바꾸는 크기
constexpr float kKerrStep = 0.05f;    // 한 번에 바꾸는 자전 빠르기

float Approach(float cur, float target, double dt, double tau) {
    return cur + (target - cur) * static_cast<float>(1 - std::exp(-dt / tau));
}
float QuantizeHeat(float h) { return std::round(h * 50) / 50; }
}  // namespace

HoleTargets TargetsFromState(const GithubState& s) {
    HoleTargets t;
    // 원반 색은 최근 7일 가장 많이 쓴 언어 한 가지 (저장소마다 언어 색은 둘레를 도는 S별이 보여 줌)
    LangShares top;
    for (const auto& l : s.langs) {
        if (top.empty() || l.second > top.front().second) top = {{l.first, 1.0f}};
    }
    t.weights = MakeLangWeights(top);
    t.scale = ContribToScale(s.contrib);
    t.spin = StreakToSpin(s.streak);
    t.heat = IdleToHeat(s.idleH);
    return t;
}

HoleController::HoleController(const HoleTargets& t)
    : target_(t), weights_(t.weights), spin_(t.spin), heat_(t.heat), heatQ_(QuantizeHeat(t.heat)) {}

void HoleController::Update(double dt) {
    float maxDiff = 0;
    for (size_t i = 0; i < weights_.size(); ++i) {
        weights_[i] = Approach(weights_[i], target_.weights[i], dt, 1.5);
        maxDiff = std::max(maxDiff, std::abs(target_.weights[i] - weights_[i]));
    }
    if (maxDiff < 1e-3f) weights_ = target_.weights;
    spin_ = Approach(spin_, target_.spin, dt, 3.0);
    phase_ += dt * spin_;
    heat_ = Approach(heat_, target_.heat, dt, 4.0);
    heatQ_ = QuantizeHeat(heat_);
}

double HoleController::tw() const {
    return phase_ * phys::SPIN_SPEED;
}

Palette HoleController::palette() const {
    return CoolPalette(WeightsPalette(weights_), heatQ_);   // 식을수록 붉은빛으로
}

bool HoleController::NextBake(float bakedScale, float bakedKerr, float& scale, float& kerr) const {
    const float ds = target_.scale - bakedScale;
    const float dk = targetKerr() - bakedKerr;
    if (!std::isfinite(ds) || !std::isfinite(dk)) return false;   // 이상한 값이면 굽기를 멈춤 (끝없이 다시 굽지 않게)
    if (std::abs(ds) <= 0.005f && std::abs(dk) <= 0.01f) return false;
    // 조금씩 바꾸되, 차이가 크면 서너 번 만에 닿게 한 번에 더 많이 바꿈
    const float st = std::max(kScaleStep, std::abs(ds) / 3), kst = std::max(kKerrStep, std::abs(dk) / 3);
    scale = bakedScale + std::clamp(ds, -st, st);
    kerr = bakedKerr + std::clamp(dk, -kst, kst);
    return true;
}

bool HoleController::BackgroundChanged() const {
    if (heatQ_ != bgHeatQ_) return true;
    for (size_t i = 0; i < weights_.size(); ++i) {
        if (std::abs(weights_[i] - bgWeights_[i]) > 0.01f) return true;
    }
    return false;
}

void HoleController::MarkBackgroundPainted() {
    bgWeights_ = weights_;
    bgHeatQ_ = heatQ_;
}

}  // namespace bh
