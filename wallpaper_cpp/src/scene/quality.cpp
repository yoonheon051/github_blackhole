#include "scene/quality.h"

#include "common/log.h"

#include <algorithm>

namespace bh {
namespace {
constexpr int kReducedFps = 15;
constexpr double kBudgetRatio = 0.8;   // 프레임 간격의 80% 를 넘게 쓰면 '느림'
constexpr double kSlowHold = 2.0;      // 이 시간(초) 동안 계속 느리면 낮춤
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
            Log(L"프레임이 계속 밀려서 품질을 낮춤 → %s (한 프레임 %.1fms)", TierName(tier()), workSeconds * 1000);
        }
    } else {
        slowSince_ = -1;
    }
}

}  // namespace bh
