#include "platform/power.h"

#include <windows.h>

namespace bh {

PowerState QueryPower() {
    SYSTEM_POWER_STATUS s{};
    if (!GetSystemPowerStatus(&s)) return {};
    PowerState p;
    p.onBattery = s.ACLineStatus == 0;          // 0: 배터리, 1: 어댑터, 255: 모름(데스크톱 등)
    p.batterySaver = (s.SystemStatusFlag & 1) != 0;
    return p;
}

}  // namespace bh
