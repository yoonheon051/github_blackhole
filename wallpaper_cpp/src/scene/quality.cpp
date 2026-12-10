#include "scene/quality.h"

#include "common/log.h"

#include <algorithm>

namespace bh {
namespace {
constexpr int kReducedFps = 15;
constexpr double kBudgetRatio = 0.8;   // 프레임 간격의 80% 를 넘게 쓰면 '느림'
constexpr double kSlowHold = 2.0;      // 이 시간(초) 동안 계속 느리면 낮춤
constexpr double kRetryFirst = 60;     // 낮춘 뒤 이만큼(초) 지나면 한 단계 올려 봄
constexpr double kRetryMax = 30 * 60;  // 기다리는 시간은 이 이상 늘리지 않음
constexpr double kRetryFailed = 30;    // 올린 뒤 이 안에 다시 밀리면 너무 일렀던 것 → 기다리는 시간 두 배
}  // namespace

const wchar_t* TierName(Tier t) {
    switch (t) {
        case Tier::Full: return L"기본";
        case Tier::Reduced: return L"낮춤(15fps)";
        case Tier::Static: return L"정지 그림";
    }
    return L"?";
}

Tier QualityManager::tier() const {
    int level = 0;
    if (warp_ || power_.onBattery) level = 1;
    if (power_.batterySaver) level = 2;
    level = std::min(level + perfDowngrade_, 2);
    return static_cast<Tier>(level);
}

double QualityManager::frameInterval() const {
    switch (tier()) {
        case Tier::Full: return 1.0 / fullFps_;
        case Tier::Reduced: return 1.0 / std::min(kReducedFps, fullFps_);
        case Tier::Static: return 0.0;
    }
    return 0.0;
}

void QualityManager::ReportFrame(double workSeconds, double now) {
    const double interval = frameInterval();
    if (interval <= 0) return;
    if (workSeconds > interval * kBudgetRatio) {
        if (slowSince_ < 0) slowSince_ = now;
        if (now - slowSince_ > kSlowHold && perfDowngrade_ < 2) {
            ++perfDowngrade_;
            slowSince_ = -1;
            const bool tooEarly = raisedAt_ >= 0 && now - raisedAt_ < kRetryFailed + kSlowHold;
            retryWait_ = tooEarly ? std::min(retryWait_ * 2, kRetryMax) : kRetryFirst;
            retryAt_ = now + retryWait_;
            Log(L"프레임이 계속 밀려서 품질을 낮춤 → %s (한 프레임 %.1fms, %.0f초 뒤 다시 올려 봄)", TierName(tier()),
                workSeconds * 1000, retryWait_);
        }
    } else {
        slowSince_ = -1;
    }
}

void QualityManager::Tick(double now) {
    if (perfDowngrade_ <= 0 || retryAt_ < 0 || now < retryAt_) return;
    --perfDowngrade_;
    raisedAt_ = now;
    slowSince_ = -1;
    retryAt_ = perfDowngrade_ > 0 ? now + retryWait_ : -1;
    Log(L"품질을 다시 올려 봄 → %s", TierName(tier()));
}

}  // namespace bh
