#pragma once
// 은하수 띠: 깃허브 잔디 1년치를 작업표시줄 바로 위 얇은 별 띠로 (블랙홀 배경화면의 한 층)
//   - 하루 = 별 하나. 0 이면 어두운 먼지, 1~4단계(깃허브 잔디와 같은 4분위)면 희미한 별 → 밝은 별 → 성단
//   - 활동이 많은 주 뒤에는 언어 색 성운, 스트릭으로 이어진 날들은 별자리 선, 오래 쉬면 별이 식어 붉고 어두워짐
//   - 사건: 커밋 = 오늘 별로 떨어지는 유성우, PR 머지 = 초신성 + 성운, 릴리스 = 띠를 가로지르는 혜성, 새 저장소 = 행성
//   - 스트릭 7일 이상이면 오늘 별 둘레를 위성이 돎
//
// 가볍게: 멈춰 있는 부분(별·성운·별자리)은 깃허브 값이 바뀔 때만(많아야 15분에 한 번) CPU 로 한 번 그려서
// 배경 텍스처 옆에 올려 두고, 셰이더가 배경과 같이 읽음 (매 프레임 비용 0). 움직이는 부분(사건·위성)만 빛 점으로 GPU 가 더함.
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "scene/effects.h"
#include "scene/github_state.h"
#include "scene/palette.h"

namespace bh {

// 띠 하나의 자리 (그림판 좌표, px)
struct BandLayout {
    int x, y, w, h;
};

// 모니터 높이·작업 영역 아래쪽 → 띠 자리 (작업표시줄 바로 위, 모니터 너비 전체)
BandLayout MakeBandLayout(int left, int width, int monitorHeight, int workBottom);

// 멈춰 있는 그림을 정하는 값 (이 값이 같으면 다시 그리지 않음)
struct BandLook {
    std::vector<int> calendar;   // calendarStart 부터 하루씩
    int calendarStart = 0;
    int streak = 0;
    int heatStep = 20;           // 열기 0~1 을 20칸으로 (쉰 시간은 계속 늘어서 그대로 비교하면 늘 다름)
    LangShares langs;
    bool operator==(const BandLook&) const = default;
};
BandLook MakeBandLook(const GithubState& s);

// 깃허브 값을 아직 못 받았을 때 보여 줄 가짜 잔디 (스냅숏·처음 켤 때)
std::vector<int> DemoCalendar(int days, unsigned seed);

// 오늘 별 자리 (띠 안 비율 0~1). 달력이 비었으면 false
bool BandTodayPos(const BandLook& look, float& u, float& v);

// 멈춰 있는 부분을 w×h 로 그림 (BGRA 8비트, 배경에 '더할' 빛. 검정 = 아무것도 없음)
void PaintBand(const BandLook& look, int w, int h, uint32_t* out, size_t rowPitchPixels);

// 움직이는 부분. 좌표는 띠 높이 단위 (x: 왼쪽 끝부터, y: 위부터 0~1), sigma 도 띠 높이 단위
// 움직이는 빛은 띠 위쪽으로 띠 높이만큼 더 넓은 곳에 그림 (y 가 -1 ~ 0 인 곳: 떨어지는 유성·퍼지는 초신성)
constexpr float kBandFxAbove = 1.0f;
class BandEffects {
public:
    enum class Pace { None, Slow, Fast };   // Slow: 위성·자리 잡은 행성뿐 (초당 10번만 다시 그려도 됨)

    void Trigger(const std::string& kind, int n, double now);
    void SetSatellite(bool on) { satellite_ = on; }
    void SetSatellitePeriod(double seconds) { satPeriod_ = seconds > 0 ? seconds : 10.0; }   // 프로필 GIF: 한 바퀴 = 반복 길이
    void Clear() { items_.clear(); }
    Pace Activity(double now);   // 끝난 효과는 여기서 지움

    // aspect: 띠 너비/높이, (tx, ty): 오늘 별 (띠 높이 단위)
    void Build(double now, float aspect, float tx, float ty, const Palette& pal, std::vector<FxSplat>& out) const;

private:
    enum class Kind { Meteor, Nova, Comet, Planet };
    struct Item {
        Kind kind;
        double start, dur;
        float p0, p1, p2;   // 효과마다 다른 무작위 값 (0~1)
    };
    std::vector<Item> items_;
    bool satellite_ = false;
    double satPeriod_ = 10.0;
    std::mt19937 rng_{std::random_device{}()};
};

}  // namespace bh
