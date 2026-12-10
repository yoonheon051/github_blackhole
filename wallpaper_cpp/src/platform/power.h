#pragma once
// 전원 상태 (배터리인지, 절전 모드인지). 몇 초에 한 번 물어보는 정도라 비용은 거의 없음

namespace bh {

struct PowerState {
    bool onBattery = false;      // 전원 어댑터가 빠져 있음
    bool batterySaver = false;   // Windows 절전 모드 켜짐
    bool operator==(const PowerState&) const = default;
};

PowerState QueryPower();

}  // namespace bh
