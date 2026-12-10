#pragma once
// 시험용 Log (Windows 판 common/log.h 대신). 시험이 정한 '지금' 시각과 함께 표준 출력으로
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <string>

namespace bh {
inline double gTestNow = 0;
inline void Log(const wchar_t* fmt, ...) {
    // MSVC 의 wide printf 에서 %s 는 wchar_t 문자열, glibc 에서는 char 문자열이라 %ls 로 바꿈
    std::wstring f;
    for (const wchar_t* p = fmt; *p; ++p) {
        f += *p;
        if (*p == L'%' && p[1] == L's') f += L'l';
    }
    wchar_t buf[512];
    va_list a;
    va_start(a, fmt);
    std::vswprintf(buf, 512, f.c_str(), a);
    va_end(a);
    std::printf("     [%6.1f초] %ls\n", gTestNow, buf);
}
}  // namespace bh
