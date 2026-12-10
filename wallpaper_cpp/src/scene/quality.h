#pragma once
// PC 를 무겁게 하지 않도록 그리는 품질을 정함
//   Full    : 기본 (30fps)
//   Reduced : 15fps  ← WARP(CPU 렌더링)이거나 배터리일 때, 또는 프레임이 계속 밀릴 때
//   Static  : 한 장만 그려 두고 멈춤 (CPU·GPU 0%) ← 절전 모드, 또는 Reduced 로도 밀릴 때
#include "platform/power.h"

namespace bh {

enum class Tier { Full, Reduced, Static };

const wchar_t* TierName(Tier t);

class QualityManager {
public:
    QualityManager(bool warp, int fullFps) : warp_(warp), fullFps_(fullFps) {}

    void SetPower(const PowerState& p) { power_ = p; }

    // 한 프레임 그리는 데 든 시간 (초). 2초 동안 예산의 80% 를 계속 넘으면 한 단계 낮춤
    void ReportFrame(double workSeconds, double now);

    Tier tier() const;
    double frameInterval() const;   // 프레임 사이 간격 (초). Static 이면 0

private:
    bool warp_;
    int fullFps_;
    PowerState power_{};
    int perfDowngrade_ = 0;          // 느려서 낮춘 단계 수 (전원 상태와 별개로 누적)
    double slowSince_ = -1;
};

}  // namespace bh
