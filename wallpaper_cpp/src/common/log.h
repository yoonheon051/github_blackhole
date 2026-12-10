#pragma once
// 창 없이 도는 프로그램이라 오류를 볼 곳이 없으니, 기록을 파일로 남김
// %LOCALAPPDATA%\github_blackhole\blackhole_cpp.log (Python 판 캐시 폴더와 같은 곳)
#include <string>

namespace bh {

std::wstring DataDir();                       // %LOCALAPPDATA%\github_blackhole (없으면 만듦)
void Log(const wchar_t* fmt, ...);            // printf 형식, 앞에 시각을 붙여 한 줄로 씀
void LogHr(const wchar_t* what, long hr);     // HRESULT 실패를 읽기 쉽게

}  // namespace bh
