#include "net/github_client.h"

#include <cstdio>

namespace bh {
namespace {

std::wstring Widen(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

std::string WinErr(const char* what, DWORD code = GetLastError()) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s 실패 (오류 %lu)", what, code);
    return buf;
}

std::string Trim(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ')) s.pop_back();
    size_t a = 0;
    while (a < s.size() && s[a] == ' ') ++a;
    return s.substr(a);
}

// gh.exe 위치 (PATH → 기본 설치 위치)
std::wstring FindGh() {
    wchar_t buf[MAX_PATH];
    if (SearchPathW(nullptr, L"gh.exe", nullptr, MAX_PATH, buf, nullptr)) return buf;
    const wchar_t* vars[] = {L"ProgramFiles", L"LOCALAPPDATA"};
    const wchar_t* subs[] = {L"\\GitHub CLI\\gh.exe", L"\\Programs\\GitHub CLI\\gh.exe"};
    for (int i = 0; i < 2; ++i) {
        const DWORD n = GetEnvironmentVariableW(vars[i], buf, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) continue;
        const std::wstring p = std::wstring(buf) + subs[i];
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    return L"";
}

// `gh auth token` 을 창 없이 실행해서 나온 한 줄 (15초 안에 안 끝나면 포기)
bool RunGhToken(std::string& token, std::string& err) {
    const std::wstring gh = FindGh();
    if (gh.empty()) {
        err = "gh CLI 가 없음";
        return false;
    }
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) {
        err = WinErr("파이프 만들기");
        return false;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{sizeof(si)};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = nullptr;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + gh + L"\" auth token";
    const BOOL ok = CreateProcessW(gh.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                   nullptr, &si, &pi);
    CloseHandle(wr);
    if (!ok) {
        CloseHandle(rd);
        err = WinErr("gh 실행");
        return false;
    }
    CloseHandle(pi.hThread);
    std::string out;
    char buf[512];
    DWORD got = 0;
    while (out.size() < 64 * 1024 && ReadFile(rd, buf, sizeof(buf), &got, nullptr) && got > 0) out.append(buf, got);
    CloseHandle(rd);
    if (WaitForSingleObject(pi.hProcess, 15000) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    out = Trim(out);
    if (code != 0 || out.empty() || out.find(' ') != std::string::npos || out.find('\n') != std::string::npos) {
        err = "gh 로그인 토큰을 받지 못함 (gh auth login 필요)";
        return false;
    }
    token.swap(out);
    SecureZeroMemory(out.data(), out.size());
    return true;
}

std::string JsonQuote(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof(b), "\\u%04x", c);
                    o += b;
                } else {
                    o += static_cast<char>(c);
                }
        }
    }
    return o + "\"";
}

}  // namespace

GithubClient::~GithubClient() {
    if (connect_) WinHttpCloseHandle(connect_);
    if (session_) WinHttpCloseHandle(session_);
    if (!token_.empty()) SecureZeroMemory(token_.data(), token_.size());
}

bool GithubClient::EnsureToken(std::string& err) {
    if (!token_.empty()) return true;
    // 환경 변수에 있으면 그것 (gh 와 같은 이름)
    for (const char* name : {"GH_TOKEN", "GITHUB_TOKEN"}) {
        char buf[512];
        const DWORD n = GetEnvironmentVariableA(name, buf, sizeof(buf));
        if (n > 0 && n < sizeof(buf)) {
            token_.assign(buf, n);
            SecureZeroMemory(buf, sizeof(buf));
            return true;
        }
    }
    return RunGhToken(token_, err);
}

bool GithubClient::EnsureSession(std::string& err) {
    if (connect_) return true;
    if (!session_) {
        session_ = WinHttpOpen(L"github-blackhole-wallpaper", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session_) {   // Windows 8.1 이전
            session_ = WinHttpOpen(L"github-blackhole-wallpaper", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        }
        if (!session_) {
            err = WinErr("WinHTTP 열기");
            return false;
        }
        WinHttpSetTimeouts(session_, 10000, 10000, 30000, 30000);   // triggers.py 와 같은 30초
    }
    connect_ = WinHttpConnect(session_, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect_) {
        err = WinErr("api.github.com 연결");
        return false;
    }
    return true;
}

bool GithubClient::Send(const wchar_t* method, const std::wstring& path, const std::string& body, std::string& out,
                        DWORD& status, std::string& err) {
    HINTERNET req = WinHttpOpenRequest(connect_, method, path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req) {
        err = WinErr("요청 만들기");
        return false;
    }
    std::wstring headers = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n"
                           L"Authorization: Bearer " + Widen(token_) + L"\r\n";
    if (!body.empty()) headers += L"Content-Type: application/json\r\n";
    BOOL ok = WinHttpSendRequest(req, headers.c_str(), static_cast<DWORD>(headers.size()),
                                 body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data()),
                                 static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0);
    SecureZeroMemory(headers.data(), headers.size() * sizeof(wchar_t));
    if (ok) ok = WinHttpReceiveResponse(req, nullptr);
    if (!ok) {
        err = WinErr("깃허브 요청");
        WinHttpCloseHandle(req);
        return false;
    }
    DWORD size = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    out.clear();
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail) || avail == 0) break;
        const size_t at = out.size();
        out.resize(at + avail);
        DWORD got = 0;
        if (!WinHttpReadData(req, out.data() + at, avail, &got)) {
            out.resize(at);
            break;
        }
        out.resize(at + got);
        if (out.size() > 8 * 1024 * 1024) break;   // 이상하게 큰 응답은 끊음
    }
    WinHttpCloseHandle(req);
    return true;
}

std::optional<json::Value> GithubClient::Call(const wchar_t* method, const std::wstring& path,
                                              const std::string& body, std::string& err) {
    if (!EnsureToken(err) || !EnsureSession(err)) return std::nullopt;
    std::string out;
    DWORD status = 0;
    if (!Send(method, path, body, out, status, err)) {
        WinHttpCloseHandle(connect_);   // 연결이 끊겼을 수 있으니 다음엔 새로
        connect_ = nullptr;
        return std::nullopt;
    }
    if (status == 401) {   // 토큰이 바뀌었거나 만료 → 다음에 다시 받음
        SecureZeroMemory(token_.data(), token_.size());
        token_.clear();
    }
    if (status < 200 || status >= 300) {
        const auto v = json::Parse(out);
        const std::string msg = v ? v->Str("message") : std::string();
        char buf[64];
        std::snprintf(buf, sizeof(buf), "HTTP %lu", status);
        err = std::string(buf) + (msg.empty() ? "" : ": " + msg.substr(0, 150));
        return std::nullopt;
    }
    auto v = json::Parse(out);
    if (!v) err = "응답을 읽지 못함";
    return v;
}

std::optional<json::Value> GithubClient::Api(const std::string& path, std::string& err) {
    return Call(L"GET", L"/" + Widen(path), "", err);
}

std::optional<json::Value> GithubClient::Graphql(const std::string& query,
                                                 const std::vector<std::pair<std::string, std::string>>& vars,
                                                 std::string& err) {
    std::string body = "{\"query\":" + JsonQuote(query) + ",\"variables\":{";
    for (size_t i = 0; i < vars.size(); ++i) {
        body += (i ? "," : "") + JsonQuote(vars[i].first) + ":" + JsonQuote(vars[i].second);
    }
    body += "}}";
    auto v = Call(L"POST", L"/graphql", body, err);
    if (!v) return v;
    if (const json::Value* errs = v->Get("errors"); errs && errs->type == json::Value::Type::Array && !errs->arr.empty()) {
        err = "GraphQL: " + errs->arr[0].Str("message").substr(0, 150);
        return std::nullopt;
    }
    return v;
}

}  // namespace bh
