#pragma once
// 깃허브 값 계산 (플랫폼과 무관, triggers.py 와 같음). Windows(github/triggers.*)·리눅스(linux/src/github_values.*)가 같이 씀
//   - 언어 점수 → 섞을 언어와 비중 (pick_shares)
//   - 잔디 달력 → 스트릭·쉰 시간 (streak_and_idle)
//   - 날짜·시각 바꾸기, state.json 모양으로 쓰기
// tests/check_parity.py 가 Python 판과 같은 값인지 확인함
#include <optional>
#include <string>
#include <vector>

#include "scene/github_state.h"

namespace bh {

struct DayCount {
    int day;     // 1970-01-01 부터 센 날 수
    int count;
};

LangShares PickShares(const std::vector<std::pair<std::string, double>>& score);
void StreakAndIdle(const std::vector<DayCount>& calendar, int today, double nowUnix, int& streak, float& idleH);

double UnixNow();                                     // 지금 (유닉스 초)
std::string IsoUtc(double unixSec);                   // 2026-12-10T08:00:00Z
std::optional<double> ParseIsoUtc(const std::string& s);
int DaysFromCivil(int y, unsigned m, unsigned d);     // 달력 날짜 → 1970-01-01 부터 센 날 수
void CivilFromDays(int z, int& y, unsigned& m, unsigned& d);
int LocalToday();                                     // 오늘 (로컬 날짜)
std::string DayToIso(int day);                        // 2026-12-10
std::optional<int> IsoToDay(const std::string& s);

std::string JsonQuote(const std::string& s);          // JSON 문자열로 ("" 와 이스케이프 포함)
// state.json 모양 (C++ 판 두 곳과 리눅스 Python 판이 같은 모양으로 씀. 읽기는 StateFromJson)
std::string StateToJson(const GithubState& s, double savedAtUnix);

}  // namespace bh
