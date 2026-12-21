#pragma once
// 색 트리거: 최근 내가 한 contribution 의 저장소 주 언어
//   커밋 하나, 이슈 하나, PR 하나, 리뷰 하나를 똑같이 1로 세서 저장소의 주 언어별로 더함
//   기간은 크기와 같은 최근 7일이고, 비면 30일로 다시 봄 (부르는 쪽에서)
// 플랫폼과 무관: Windows 판(github/triggers.cpp)과 리눅스 판·프로필(linux/src/github_values.cpp)이 같이 씀
#include <string>
#include <utility>
#include <vector>

#include "common/json.h"
#include "scene/github_state.h"

namespace bh {

// contributionsCollection 안에 넣을 필드로 질의를 만듦. 변수: $from, $to (ISO 8601 UTC)
//   byLogin: user(login: $login) (변수 $login 추가, 공개 정보만) / 아니면 토큰 주인(viewer, 비공개 포함)
std::string ContributionsQuery(const std::string& fields, bool byLogin);
// 저장소별 contribution 과 그 저장소의 주 언어
extern const char* const kContribLanguagesFields;
// gh 로 로그인한 본인(viewer)의 언어 질의
extern const std::string kContribLanguagesQuery;

// data.viewer.contributionsCollection → {언어, contribution 수} (처음 나온 순서). 주 언어가 없는 저장소는 뺌
std::vector<std::pair<std::string, double>> ContributionLanguageScores(const json::Value& collection);
// 같은 응답 → 저장소별 contribution (많은 순, 최대 kMaxRepos 개). S별 궤도에 씀
std::vector<RepoActivity> ContributionRepoScores(const json::Value& collection);

}  // namespace bh
