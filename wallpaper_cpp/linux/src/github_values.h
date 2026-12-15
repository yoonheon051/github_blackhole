#pragma once
// 리눅스 판 깃허브 값 (gh 로 직접 조회, 없으면 output 브랜치의 status.json)
//   - gh CLI 에 로그인돼 있으면 직접 조회: 최근 7일 contribution 과 그 저장소들의 언어, 잔디(스트릭·쉰 시간·오늘)
//   - 없으면 Actions 가 만든 output 브랜치의 공개 status.json (libcurl)
//   - 프로필 이미지(blackhole_profile_frames --fetch-github)도 같은 질의를 씀
// 계산(언어 비중·스트릭·쉰 시간)은 Windows 판과 같이 github/github_calc.* 를 씀
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "github/github_calc.h"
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

// 프로필 이미지용: 다 받거나 실패 (지난 값·status.json 으로 채우지 않음. 실패하면 Actions 가 아무것도 올리지 않음)
struct ProfileFixed {
    std::optional<std::string> lang;
    std::optional<int> contrib;   // 정하면 잔디도 조회하지 않음 (calendar 가 빔)
};
struct ProfileValues {
    LangShares langs;
    int contrib = 0;
    std::vector<DayCount> calendar;   // 최근 1년 (오래된 날부터)
    int streak = 0;
    float idleH = 0;
};
// login 이 비면 gh 로그인한 본인(비공개 포함), 있으면 그 사용자의 공개 정보
bool FetchProfileValues(const std::string& login, const ProfileFixed& fixed, ProfileValues& out, std::string& err);

}  // namespace bh::lnx
