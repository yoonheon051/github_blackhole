#include "platform/updater.h"

#include <bcrypt.h>
#include <winhttp.h>

#include <cstdio>
#include <ctime>
#include <vector>

#include "common/json.h"
#include "common/log.h"

#ifndef BH_UPDATE_REPO
#define BH_UPDATE_REPO "yoonheon051/github_blackhole"
#endif

namespace bh {
namespace {

constexpr double kFirstDelayS = 120;        // 켜고 이만큼 뒤에 처음 확인 (켤 때 바쁜 일과 겹치지 않게)
constexpr long long kIntervalS = 6 * 3600;  // 그 뒤로 확인하는 간격 (벽시계 기준이라 절전 중에도 셈)
constexpr size_t kMaxExe = 64u << 20;       // 이보다 큰 파일은 받지 않음

std::wstring Widen(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

std::wstring Fmt(const wchar_t* fmt, unsigned long a) {
    wchar_t buf[160];
    std::swprintf(buf, 160, fmt, a);
    return buf;
}

// https 주소 하나를 GET. 다른 곳으로 넘기면(리디렉션) 따라감. 실패하면 false, err 에 이유
bool HttpGet(const std::wstring& url, const wchar_t* accept, size_t maxBytes, std::string& out, std::wstring& err) {
    URL_COMPONENTS uc{sizeof(uc)};
    wchar_t host[256], path[2048];
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) {
        err = L"주소가 이상함: " + url;
        return false;
    }
    HINTERNET ses = WinHttpOpen(L"github-blackhole-wallpaper", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) ses = WinHttpOpen(L"github-blackhole-wallpaper", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) {
        err = Fmt(L"WinHTTP 열기 실패 (오류 %lu)", GetLastError());
        return false;
    }
    WinHttpSetTimeouts(ses, 10000, 10000, 30000, 60000);
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    HINTERNET req = con ? WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                        : nullptr;
    bool ok = false;
    if (req) {
        const std::wstring headers = std::wstring(L"Accept: ") + accept + L"\r\n";
        ok = WinHttpSendRequest(req, headers.c_str(), static_cast<DWORD>(headers.size()), WINHTTP_NO_REQUEST_DATA, 0,
                                0, 0) &&
             WinHttpReceiveResponse(req, nullptr);
    }
    if (!ok) {
        err = Fmt(L"연결 실패 (오류 %lu)", GetLastError());
    } else {
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &size, WINHTTP_NO_HEADER_INDEX);
        out.clear();
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) {
                err = Fmt(L"받다가 끊김 (오류 %lu)", GetLastError());
                ok = false;
                break;
            }
            if (avail == 0) break;
            const size_t at = out.size();
            out.resize(at + avail);
            DWORD got = 0;
            if (!WinHttpReadData(req, out.data() + at, avail, &got)) {
                err = Fmt(L"받다가 끊김 (오류 %lu)", GetLastError());
                ok = false;
                break;
            }
            out.resize(at + got);
            if (out.size() > maxBytes) {
                err = L"응답이 너무 큼";
                ok = false;
                break;
            }
        }
        if (ok && status != 200) {
            err = Fmt(L"HTTP %lu", status);
            ok = false;
        }
    }
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

// 소문자 16진수 SHA-256. 실패하면 빈 문자열
std::string Sha256Hex(const void* data, size_t size) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return {};
    unsigned char hash[32];
    const bool ok = BCryptHash(alg, nullptr, 0, static_cast<PUCHAR>(const_cast<void*>(data)),
                               static_cast<ULONG>(size), hash, sizeof(hash)) >= 0;
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) return {};
    std::string hex;
    char b[3];
    for (unsigned char c : hash) {
        std::snprintf(b, sizeof(b), "%02x", c);
        hex += b;
    }
    return hex;
}

bool ReadWholeFile(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < static_cast<LONGLONG>(kMaxExe);
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        ok = ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size();
    }
    CloseHandle(f);
    return ok;
}

bool WriteWholeFile(const std::wstring& path, const std::string& data) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    const bool ok = WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &w, nullptr) && w == data.size() &&
                    FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

}  // namespace

std::wstring ExePath() {
    std::wstring p(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, p.data(), static_cast<DWORD>(p.size()));
        if (n == 0) return {};
        if (n < p.size()) {
            p.resize(n);
            return p;
        }
        p.resize(p.size() * 2);
    }
}

bool IsInstalledCopy() {
    wchar_t buf[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return false;
    const std::wstring installed = std::wstring(buf) + L"\\Programs\\github_blackhole\\blackhole.exe";
    return Lower(ExePath()) == Lower(installed);
}

bool RelaunchSelf() {
    const std::wstring exe = ExePath();
    std::wstring dir = exe.substr(0, exe.find_last_of(L'\\'));
    std::wstring cmd = GetCommandLineW();
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
        Log(L"새 exe 켜기 실패 (오류 %lu)", GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

UpdateResult CheckForUpdate(bool replace, std::wstring& msg) {
    // 1) 릴리스가 알려 주는 blackhole.exe 의 SHA-256 과 받을 주소
    std::string body;
    std::wstring err;
    const std::wstring api = L"https://api.github.com/repos/" + Widen(BH_UPDATE_REPO) + L"/releases/tags/wallpaper";
    if (!HttpGet(api, L"application/vnd.github+json", 4u << 20, body, err)) {
        msg = L"릴리스 확인 실패: " + err;
        return UpdateResult::Failed;
    }
    const auto rel = json::Parse(body);
    const json::Value* assets = rel ? rel->Get("assets") : nullptr;
    std::string digest, url;
    if (assets && assets->type == json::Value::Type::Array) {
        for (const auto& a : assets->arr) {
            if (a.Str("name") != "blackhole.exe") continue;
            digest = a.Str("digest");
            url = a.Str("browser_download_url");
        }
    }
    const std::string kPrefix = "sha256:";
    if (digest.rfind(kPrefix, 0) != 0 || digest.size() != kPrefix.size() + 64 ||
        url.rfind("https://github.com/", 0) != 0) {
        msg = L"릴리스에 blackhole.exe 나 그 SHA-256 이 없음";
        return UpdateResult::Failed;
    }
    std::string want = digest.substr(kPrefix.size());
    for (auto& c : want) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));

    // 2) 지금 exe 와 같으면 끝
    const std::wstring exe = ExePath();
    std::string mine;
    if (!ReadWholeFile(exe, mine)) {
        msg = L"지금 exe 를 읽지 못함";
        return UpdateResult::Failed;
    }
    if (Sha256Hex(mine.data(), mine.size()) == want) {
        msg = L"최신 (" + Widen(want.substr(0, 12)) + L")";
        return UpdateResult::UpToDate;
    }

    // 3) 받아서 SHA-256 이 맞는지 확인
    std::string fresh;
    if (!HttpGet(Widen(url), L"application/octet-stream", kMaxExe, fresh, err)) {
        msg = L"새 exe 받기 실패: " + err;
        return UpdateResult::Failed;
    }
    if (fresh.size() < 2 || fresh[0] != 'M' || fresh[1] != 'Z' || Sha256Hex(fresh.data(), fresh.size()) != want) {
        msg = L"받은 파일의 SHA-256 이 릴리스와 달라서 버림";
        return UpdateResult::Failed;
    }
    if (!replace) {
        msg = L"새 버전 있음 (" + Widen(want.substr(0, 12)) + L"), 받아서 확인만 함";
        return UpdateResult::Downloaded;
    }

    // 4) 바꿔 끼우기: 켜져 있는 exe 는 지울 수 없지만 이름은 바꿀 수 있음 → .old 로 옮기고 새 파일을 그 자리에
    const std::wstring neu = exe + L".new", old = exe + L".old";
    if (!WriteWholeFile(neu, fresh)) {
        msg = Fmt(L"새 exe 저장 실패 (오류 %lu)", GetLastError());
        return UpdateResult::Failed;
    }
    if (!MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        msg = Fmt(L"지금 exe 옮기기 실패 (오류 %lu)", GetLastError());
        DeleteFileW(neu.c_str());
        return UpdateResult::Failed;
    }
    if (!MoveFileExW(neu.c_str(), exe.c_str(), 0)) {
        msg = Fmt(L"새 exe 넣기 실패 (오류 %lu)", GetLastError());
        MoveFileExW(old.c_str(), exe.c_str(), 0);   // 되돌림
        DeleteFileW(neu.c_str());
        return UpdateResult::Failed;
    }
    msg = L"새 버전으로 바꿈 (" + Widen(want.substr(0, 12)) + L")";
    return UpdateResult::Replaced;
}

Updater::~Updater() {
    stop_ = true;
    if (wake_) SetEvent(wake_);
    if (worker_.joinable()) worker_.join();
    if (wake_) CloseHandle(wake_);
}

void Updater::Start(DWORD notifyThread) {
    notify_ = notifyThread;
    wake_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    worker_ = std::thread([this] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
        Run();
    });
}

bool Updater::Wait(double seconds) {
    if (stop_) return false;
    WaitForSingleObject(wake_, static_cast<DWORD>(seconds * 1000));
    return !stop_;
}

void Updater::Run() {
    if (!Wait(kFirstDelayS)) return;
    // 지난번 업데이트에서 남은 파일 (그때 켜져 있던 exe 는 이제 꺼졌음)
    const std::wstring exe = ExePath();
    DeleteFileW((exe + L".old").c_str());
    DeleteFileW((exe + L".new").c_str());

    std::wstring last;
    for (;;) {
        std::wstring msg;
        const UpdateResult r = CheckForUpdate(true, msg);
        if (msg != last) Log(L"업데이트 확인: %s", msg.c_str());   // 같은 결과는 한 번만 기록
        last = msg;
        if (r == UpdateResult::Replaced) {
            PostThreadMessageW(notify_, WM_BH_UPDATED, 0, 0);
            return;
        }
        const long long next = static_cast<long long>(std::time(nullptr)) + kIntervalS;
        while (static_cast<long long>(std::time(nullptr)) < next) {
            if (!Wait(600)) return;
        }
    }
}

}  // namespace bh
