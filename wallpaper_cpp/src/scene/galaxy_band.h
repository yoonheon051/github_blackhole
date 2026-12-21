#pragma once
// 은하수 띠: 깃허브 잔디 1년치를 작업표시줄 바로 위 얇은 별 띠로 (블랙홀 배경화면의 한 층)
//   - 하루 = 별 하나. 0 이면 어두운 먼지, 1~4단계(깃허브 잔디와 같게 그해 가장 많은 날의 1/4 씩)면 희미한 별 → 밝은 별 → 성단
//   - 활동이 많은 주 뒤에는 언어 색 성운, 스트릭으로 이어진 날들은 별자리 선, 오래 쉬면 별이 식어 붉고 어두워짐
//   - 사건: 커밋 = 오늘 별로 떨어지는 유성우, PR 머지 = 초신성 + 성운, 릴리스 = 띠를 가로지르는 혜성, 새 저장소 = 행성
//   - 평소: 잔디 별 몇 개가 가끔 반짝이고(진한 날일수록 자주·밝게), 오늘 별이 천천히 숨쉼
//
// 가볍게: 멈춰 있는 부분(별·성운·별자리)은 깃허브 값이 바뀔 때만(많아야 15분에 한 번) CPU 로 한 번 그려서
// 배경 텍스처 옆에 올려 두고, 셰이더가 배경과 같이 읽음 (매 프레임 비용 0). 움직이는 부분(사건)만 빛 점으로 GPU 가 더함.
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "scene/effects.h"
#include "scene/github_state.h"
#include "scene/palette.h"

namespace bh {

// 띠 하나의 자리. 띠는 자기 좌표(길이 w × 두께 h, 왼쪽 위가 원점)로 그리고, 그림판에는 angle 만큼 돌려 놓음
//   (x, y): 띠 왼쪽 위 끝의 그림판 좌표 (px, 그림판 밖일 수도 있음)
//   angle: 띠 길이 방향이 오른쪽에서 몇 라디안 돌았는지 (화면 좌표라 음수면 오른쪽 위로 올라감)
//   unit: 움직이는 빛(유성·초신성…)의 크기 단위 px. 0 이면 h (얇은 띠)
struct BandLayout {
    int x, y, w, h;
    float angle = 0;
    int unit = 0;
    // 띠를 그릴 수 있는 곳 (그림판 좌표, 오른쪽·아래 끝 미포함). 비어 있으면 그림판 전체
    //   여러 모니터: 띠 끝을 화면 밖으로 늘린 부분이 옆 모니터에 그려지지 않게 자기 모니터로 자름
    int clipL = 0, clipT = 0, clipR = 0, clipB = 0;
    // 블랙홀이 가리는 길이 방향 구간 (띠 길이 비율). 비스듬한 띠에서 앞 6개월은 이 앞, 최근 6개월은 이 뒤에 깜. 같으면 없음
    float gapU0 = 0, gapU1 = 0;
    int FxUnit() const { return unit > 0 ? unit : h; }
    bool HasClip() const { return clipR > clipL && clipB > clipT; }
};

// 모니터 높이·작업 영역 아래쪽 → 띠 자리
//   diagonal = false: 작업표시줄 바로 위, 모니터 너비 전체로 얇게
//   diagonal = true : 실제 은하수처럼 왼쪽 아래에서 오른쪽 위로 화면을 비스듬히 가로지름 (블랙홀 뒤를 지나 렌즈에 휨)
BandLayout MakeBandLayout(int left, int width, int monitorHeight, int workBottom, bool diagonal = false);

// 비스듬한 띠를 두께 방향으로 옮겨 가운데 줄이 (cx, cy) 를 지나게 (블랙홀 바로 뒤로: 아인슈타인 고리)
//   holeSize > 0 이면 블랙홀이 가리는 구간(gapU0~gapU1)도 정함
void BandThrough(BandLayout& b, float cx, float cy, int holeSize = 0);

// 멈춰 있는 그림을 정하는 값 (이 값이 같으면 다시 그리지 않음)
struct BandLook {
    std::vector<int> calendar;   // calendarStart 부터 하루씩
    int calendarStart = 0;
    int streak = 0;
    int heatStep = 20;           // 열기 0~1 을 20칸으로 (쉰 시간은 계속 늘어서 그대로 비교하면 늘 다름)
    LangShares langs;
    bool milky = false;          // 실제 은하수 모양 (밝은 중심부·성운·흩뿌린 별). 비스듬한 띠에 씀
    bool operator==(const BandLook&) const = default;
};
BandLook MakeBandLook(const GithubState& s, bool milky = false);

// 깃허브 값을 아직 못 받았을 때 보여 줄 가짜 잔디 (스냅숏·처음 켤 때)
std::vector<int> DemoCalendar(int days, unsigned seed);

// 오늘 별 자리 (띠 안 비율 0~1). w·h 는 띠 크기 (비스듬한 띠에서 화면 끝에 걸리지 않게). 달력이 비었으면 false
bool BandTodayPos(const BandLook& look, int w, int h, float& u, float& v, float gap0 = 0, float gap1 = 0);

// BandEffects::Build 에 넘길 값 (움직이는 빛 단위). 띠 자리나 잔디가 바뀔 때만 다시 구하면 됨
struct BandStar {
    float x, y;       // 잔디 별 자리
    int level;        // 잔디 단계 1~4
    float seed;       // 별마다 다른 값 (0~1): 반짝이는 때·색
};
struct BandFrame {
    float aspect = 1;          // 띠 너비/높이
    float tx = 0, ty = 0;      // 오늘 별
    int todayLevel = 0;        // 오늘 잔디 단계 0~4
    float angle = 0;           // 띠 각도 (반짝임 십자 빛을 화면 기준으로 세우려고)
    std::vector<BandStar> stars;
};
BandFrame MakeBandFrame(const BandLayout& b, const BandLook& look);

// 멈춰 있는 부분을 w×h 로 그림 (BGRA 8비트, 배경에 '더할' 빛. 검정 = 아무것도 없음)
//   gap0~gap1: BandLayout::gapU0~gapU1 (비스듬한 띠에서 블랙홀이 가리는 구간)
void PaintBand(const BandLook& look, int w, int h, uint32_t* out, size_t rowPitchPixels, float gap0 = 0,
               float gap1 = 0);

// 띠 그림(src, b.w × b.h)을 b 의 자리·각도대로 돌려서 그림판(cw × ch, BGRA)에 더함 (셰이더의 BandSample 과 같은 섞기)
//   GPU 셰이더가 띠를 읽지 않는 곳(리눅스 GLES 프로필 GIF)에서 배경 그림에 미리 더해 둘 때 씀
void StampBand(const BandLayout& b, const uint32_t* src, int cw, int ch, uint32_t* dst);

// 움직이는 부분. 좌표는 움직이는 빛 단위(BandLayout::FxUnit, 얇은 띠면 띠 높이) (x: 왼쪽 끝부터, y: 띠 위 끝부터)
// 움직이는 빛은 띠 위쪽으로 띠 높이만큼 더 넓은 곳에 그림 (y 가 -1 ~ 0 인 곳: 떨어지는 유성·퍼지는 초신성)
constexpr float kBandFxAbove = 1.0f;
class BandEffects {
public:
    // Slow: 자리 잡은 행성뿐 (초당 10번), Ambient: 반짝임·숨쉬기뿐 (초당 15번이면 충분), Fast: 사건 (매 프레임)
    enum class Pace { None, Slow, Ambient, Fast };

    void Trigger(const std::string& kind, int n, double now);
    void Clear() { items_.clear(); }
    // 평소 움직임(반짝임·오늘 별 숨쉬기)을 켜고 끔. 켜져 있으면 적어도 Ambient (빛 점 자리만 다시 그리니 가벼움)
    void SetAmbient(bool on) { ambient_ = on; }
    Pace Activity(double now);   // 끝난 효과는 여기서 지움

    void Build(double now, const BandFrame& f, const Palette& pal, std::vector<FxSplat>& out) const;

private:
    enum class Kind { Meteor, Nova, Comet, Planet };
    struct Item {
        Kind kind;
        double start, dur;
        float p0, p1, p2;   // 효과마다 다른 무작위 값 (0~1)
    };
    std::vector<Item> items_;
    bool ambient_ = false;
    std::mt19937 rng_{std::random_device{}()};
};

}  // namespace bh
