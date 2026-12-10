#pragma once
// 깃허브 API 부르기 (triggers.py _gh 를 옮긴 것)
//   Python 판은 부를 때마다 gh.exe 를 새로 켰지만(1분마다 몇 번씩), 여기서는 WinHTTP 로 직접 부르고
//   gh 는 로그인 토큰을 받을 때 한 번만 켬 (`gh auth token`). 연결도 다시 씀 (keep-alive).
//   토큰은 메모리에만 두고 기록·파일에 남기지 않음. 보내는 곳은 api.github.com 뿐.
#include <windows.h>
#include <winhttp.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/json.h"

namespace bh {

class GithubClient {
public:
    GithubClient() = default;
    ~GithubClient();
    GithubClient(const GithubClient&) = delete;
    GithubClient& operator=(const GithubClient&) = delete;

    // REST: path 예) "user/repos?sort=pushed&per_page=20". 실패하면 nullopt, err 에 이유
    std::optional<json::Value> Api(const std::string& path, std::string& err);
    // GraphQL: 변수는 문자열만 (from / to / login)
    std::optional<json::Value> Graphql(const std::string& query,
                                       const std::vector<std::pair<std::string, std::string>>& vars,
                                       std::string& err);

private:
    bool EnsureToken(std::string& err);
    bool EnsureSession(std::string& err);
    // 응답 본문과 HTTP 상태
    bool Send(const wchar_t* method, const std::wstring& path, const std::string& body, std::string& out,
              DWORD& status, std::string& err);
    std::optional<json::Value> Call(const wchar_t* method, const std::wstring& path, const std::string& body,
                                    std::string& err);

    HINTERNET session_ = nullptr, connect_ = nullptr;
    std::string token_;
};

}  // namespace bh
