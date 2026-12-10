#pragma once
// 깃허브 상태와 state.json 읽기
//   state.json: 깃허브 확인에 성공할 때마다 저장 (C++ github/triggers.* 와 Python triggers.py 가 같은 모양으로 씀).
//   켤 때 첫 값으로 씀
#include <windows.h>

#include <optional>
#include <string>
#include <vector>

#include "scene/palette.h"

namespace bh {

struct GithubEvent {
    long long seq = 0;      // 계속 늘어나는 번호 (이미 본 사건을 다시 처리하지 않게)
    std::string kind;       // commit / merge / release
    int n = 1;              // 몇 개
};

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
};

// 읽지 못하면 nullopt
std::optional<GithubState> ReadStateFile(const std::wstring& path);

}  // namespace bh
