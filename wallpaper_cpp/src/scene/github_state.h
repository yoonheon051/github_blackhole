#pragma once
// 깃허브 상태 (블랙홀 모양을 정하는 값). Windows·리눅스가 같이 씀
#include <string>
#include <vector>

#include "scene/palette.h"

namespace bh {

struct GithubEvent {
    long long seq = 0;      // 계속 늘어나는 번호 (이미 본 사건을 다시 처리하지 않게)
    std::string kind;       // commit / merge / release
    int n = 1;              // 몇 개
};

// 최근 7일 동안 contribution 을 남긴 저장소 하나 (블랙홀 둘레를 도는 S별 하나)
struct RepoActivity {
    std::string name;   // owner/repo
    std::string lang;   // 주 언어 (없으면 빈 값)
    int n = 0;          // contribution 수
    bool operator==(const RepoActivity& o) const { return name == o.name && lang == o.lang && n == o.n; }
};
constexpr size_t kMaxRepos = 8;

struct GithubState {
    LangShares langs;
    int contrib = 0;        // 최근 7일 contribution
    int streak = 0;         // 연속 작업 일수
    float idleH = 0;        // 마지막 활동 뒤 지난 시간 (시간)
    int today = 0;          // 오늘 contribution
    std::vector<GithubEvent> events;
    std::string error;
    std::string date;       // state.json 을 저장한 날 (오늘 contribution 이 오늘 것인지 볼 때)
    double savedAt = 0;     // 저장한 시각 (유닉스 초, state.json 의 saved_at)
    // 잔디 1년치 (은하수 띠). calendar[i] = calendarStart + i 일의 contribution. 비어 있으면 아직 모름
    int calendarStart = 0;  // 1970-01-01 부터 센 날 수
    std::vector<int> calendar;
    int branches = -1;                 // 내 저장소들에 남아 있는 작업 브랜치 수 (소행성대의 돌). -1 = 아직 모름
    std::vector<RepoActivity> repos;   // 최근 7일 저장소별 contribution (많은 순). 비어 있으면 아직 모름
};

}  // namespace bh
