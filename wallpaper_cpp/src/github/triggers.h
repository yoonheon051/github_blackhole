#pragma once
// 블랙홀 모양을 바꾸는 깃허브 트리거 (triggers.py 의 Triggers·RepoWatcher 를 옮긴 것)
//   - 15분마다: 최근 7일 contribution(크기)과 그 contribution 이 있는 저장소의 언어(색), 잔디 1년치(스트릭·쉰 시간·오늘)
//   - 1분마다: 최근 푸시한 저장소 10개를 지켜보다가 새 커밋·PR 머지·릴리스·새 저장소를 사건으로
//     (사건이 생기면 45초 뒤 위 값도 다시 확인. contribution 수는 조금 늦게 반영되므로)
//   - 확인에 성공하면 state.json 에 저장 (Python 판과 같은 파일·모양 → 다음에 켤 때 바로 그 값으로 시작)
// 모든 일은 가장 낮은 우선순위의 워커 스레드 하나가 함. 거의 늘 잠들어 있음 (다음 할 일 시각까지 대기)
#include <windows.h>

#include <atomic>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "net/github_client.h"
#include "scene/palette.h"
#include "scene/state_source.h"

namespace bh {

// 옵션으로 고정한 값 (고정된 값은 깃허브에서 받지 않고, 하나라도 고정이면 state.json 에 저장하지 않음)
struct TriggerOverrides {
    std::optional<LangShares> langs;
    std::optional<int> contrib, streak, today;
    std::optional<float> idleH;
    bool demo = false;   // 깃허브 사건 대신 몇 초마다 가짜 사건 (효과 확인용)
    bool AnyFixed() const { return langs || contrib || streak || today || idleH; }
};

// ---- triggers.py 의 계산 (시험하기 쉽게 따로) ----
LangShares PickShares(const std::vector<std::pair<std::string, double>>& score);
// 날짜별 contribution (날짜는 1970-01-01 부터 센 날 수) → 연속 작업 일수, 쉰 시간
struct DayCount {
    int day;
    int count;
};
void StreakAndIdle(const std::vector<DayCount>& calendar, int today, double nowUnix, int& streak, float& idleH);
int LocalToday();                          // 오늘 (로컬 날짜, 1970-01-01 부터 센 날 수)
std::string DayToIso(int day);             // 2026-12-10
std::optional<int> IsoToDay(const std::string& s);

class GithubTriggers {
public:
    // initial: state.json 에서 읽은 값 (+ 옵션)
    GithubTriggers(const GithubState& initial, const TriggerOverrides& fixed);
    ~GithubTriggers();   // 워커를 깨워서 끝날 때까지 기다림 (요청 중이면 최대 30초)

    void Start();

    // 화면 쪽 (1초마다): 값이 바뀌었으면 true. 새 사건은 TakeEvents 로
    bool Poll(GithubState& out);
    std::vector<GithubEvent> TakeEvents();

    // 확인용 (--check-github): 15분 확인을 지금 한 번 하고 결과를 돌려줌. 워커 없이
    GithubState CheckOnce();
    // 확인용: 사건 감시가 잘 되는지 (기준을 잡은 뒤 가장 최근 저장소의 최근 커밋 몇 개를 '못 본 것'으로 되돌려 봄)
    std::vector<GithubEvent> SelfTestWatch(int forget);

private:
    struct RepoSeen {
        std::string name, pushed;
        std::set<std::string> seen;   // 이미 본 커밋 sha / pr번호 / rel id
    };

    void Run();
    void MainCheck();                    // 15분마다
    void WatchPoll();                    // 1분마다
    bool Baseline(RepoSeen& r, std::string& err);
    std::vector<std::pair<std::string, int>> Changes(RepoSeen& r, std::string& err);
    void Push(const std::string& kind, int n);
    void SaveState();
    std::string ErrorText() const;

    TriggerOverrides fixed_;
    GithubClient client_;

    mutable std::mutex mu_;   // 아래 값들 (워커가 쓰고 화면 쪽이 읽음)
    GithubState state_;
    unsigned version_ = 1, seenVersion_ = 0;
    std::vector<GithubEvent> events_;
    long long seq_ = 0;
    double lastEventUnix_ = 0;   // 마지막 사건 시각 (달력보다 최근이면 식는 시간을 이것으로)
    std::string errMain_, errWatch_;

    // 워커만 씀
    std::string login_;
    long long startedUnix_ = 0;
    std::vector<RepoSeen> repos_;
    double refreshAt_ = -1;   // 사건 뒤 다시 확인할 시각

    HANDLE wake_ = nullptr;   // 끝낼 때 깨움
    std::atomic<bool> stop_{false};
    std::thread worker_;
};

}  // namespace bh
