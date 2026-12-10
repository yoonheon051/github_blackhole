#pragma once
// 색 트리거: 최근 내가 한 contribution 의 저장소 주 언어 (triggers.py contribution_language_scores 와 같음)
//   커밋 하나, 이슈 하나, PR 하나, 리뷰 하나를 똑같이 1로 세서 저장소의 주 언어별로 더함
//   기간은 크기와 같은 최근 7일이고, 비면 30일로 다시 봄 (부르는 쪽에서)
// 플랫폼과 무관: Windows 판(github/triggers.cpp)과 리눅스 판(linux/src/github_values.cpp)이 같이 씀
#include <string>
#include <utility>
#include <vector>

#include "common/json.h"

namespace bh {

// gh 로 로그인한 본인(viewer)의 contributionsCollection 질의. 변수: $from, $to (ISO 8601 UTC)
extern const char* const kContribLanguagesQuery;

// data.viewer.contributionsCollection → {언어, contribution 수} (처음 나온 순서). 주 언어가 없는 저장소는 뺌
std::vector<std::pair<std::string, double>> ContributionLanguageScores(const json::Value& collection);

}  // namespace bh
