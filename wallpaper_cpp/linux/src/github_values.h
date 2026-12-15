#pragma once
// 리눅스 판 깃허브 값 (gh 로 직접 조회, 없으면 output 브랜치의 status.json)
//   - gh CLI 에 로그인돼 있으면 직접 조회: 최근 7일 contribution 과 그 저장소들의 언어, 잔디(스트릭·쉰 시간·오늘)
//   - 없으면 Actions 가 만든 output 브랜치의 공개 status.json (libcurl)
// 계산(언어 비중·스트릭·쉰 시간)은 Windows 판과 같이 github/github_calc.* 를 씀 (triggers.py 와 같은 값)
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

}  // namespace bh::lnx
