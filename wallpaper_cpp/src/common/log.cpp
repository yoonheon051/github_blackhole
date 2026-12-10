#include "common/log.h"

#include <windows.h>
#include <shlobj.h>

#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace bh {
namespace {

constexpr long long kLogMax = 256 * 1024;   // 이보다 커지면 .old 로 넘기고 새로 씀
std::mutex g_mutex;

std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

}  // namespace

std::wstring DataDir() {
    static std::wstring dir = [] {
        PWSTR base = nullptr;
        std::wstring d;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) {
            d = std::wstring(base) + L"\\github_blackhole";
        }
        CoTaskMemFree(base);
        if (!d.empty()) CreateDirectoryW(d.c_str(), nullptr);
        return d;
    }();
    return dir;
}

void Log(const wchar_t* fmt, ...) {
    wchar_t msg[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(msg, _TRUNCATE, fmt, ap);
    va_end(ap);

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[1100];
    swprintf_s(line, L"%04d-%02d-%02d %02d:%02d:%02d  [C++] %s\n", st.wYear, st.wMonth, st.wDay, st.wHour,
               st.wMinute, st.wSecond, msg);
    OutputDebugStringW(line);

    const std::wstring dir = DataDir();
    if (dir.empty()) return;
    const std::wstring path = dir + L"\\blackhole_cpp.log";

    std::lock_guard lock(g_mutex);
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) {
        long long size = (static_cast<long long>(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
        if (size > kLogMax) MoveFileExW(path.c_str(), (path + L".old").c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    const std::string u8 = ToUtf8(line);
    DWORD written = 0;
    WriteFile(f, u8.data(), static_cast<DWORD>(u8.size()), &written, nullptr);
    CloseHandle(f);
}

void LogHr(const wchar_t* what, long hr) {
    Log(L"%s 실패 (HRESULT 0x%08X)", what, static_cast<unsigned>(hr));
}

}  // namespace bh
