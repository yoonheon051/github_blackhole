#pragma once
// 리눅스 판 깃허브 값 (blackhole_linux.py fetch_values 와 같음)
//   - gh CLI 에 로그인돼 있으면 직접 조회: 최근 7일 contribution, 최근 푸시한 저장소 언어, 잔디(스트릭·쉰 시간·오늘)
//   - 없으면 Actions 가 만든 output 브랜치의 공개 status.json (libcurl)
// 계산은 Windows 판 github/triggers.cpp·triggers.py 와 같음 (그쪽은 WinHTTP 에 묶여 있어서 여기 따로 둠)
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "scene/github_state.h"

namespace bh::lnx {

struct Overrides {
    std::optional<std::string> lang;
    std::optional<int> contrib, streak, today;
    std::optional<float> idleH;
};

struct Values {
    GithubState state;
    std::string source;   // 어디서 받았는지 (로그용)
};

// login: gh 가 없을 때 status.json 을 받을 아이디 (비면 git remote 의 주인)
Values FetchValues(const std::string& login, const Overrides& fixed);

// ---- 계산 (시험하기 쉽게) ----
LangShares PickShares(const std::vector<std::pair<std::string, double>>& score);
struct DayCount {
    int day;     // 1970-01-01 부터 센 날 수
    int count;
};
void StreakAndIdle(const std::vector<DayCount>& calendar, int today, double nowUnix, int& streak, float& idleH);
int DaysFromCivil(int y, unsigned m, unsigned d);
std::optional<int> IsoToDay(const std::string& s);
std::optional<double> ParseIsoUtc(const std::string& s);
int LocalToday();

}  // namespace bh::lnx
