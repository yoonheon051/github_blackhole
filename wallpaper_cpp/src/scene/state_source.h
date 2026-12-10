#pragma once
// 깃허브 상태와 state.json 읽기
//   state.json: 깃허브 확인에 성공할 때마다 저장 (C++ github/triggers.* 와 Python triggers.py 가 같은 모양으로 씀).
//   켤 때 첫 값으로 씀
#include <optional>
#include <string>
#include <vector>

#include "scene/github_state.h"

namespace bh {

// state.json 글자 → 상태 (Android 처럼 파일이 아닌 곳에서 받은 JSON 에도 씀). 읽지 못하면 nullopt
std::optional<GithubState> StateFromJson(const std::string& text);

#ifdef _WIN32
// 읽지 못하면 nullopt
std::optional<GithubState> ReadStateFile(const std::wstring& path);
#endif

}  // namespace bh
