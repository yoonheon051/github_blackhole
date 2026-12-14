#pragma once
// 바탕화면 쪽 Windows 처리: 아이콘 뒤 WorkerW 찾기, 모니터 목록, 가림 감지, 원래 배경 복원
// 예전 Python 판 blackhole.py(지금은 없음)의 find_wallpaper_host / list_monitors / covered_monitors / refresh_wallpaper 를 옮긴 것
#include <windows.h>

#include <vector>

namespace bh {

// 바탕화면 아이콘 '뒤'에 있는 WorkerW 창 (없으면 nullptr)
HWND FindWallpaperHost();

// 연결된 모니터들의 화면 좌표. 주 모니터가 맨 앞
std::vector<RECT> ListMonitors();
// 모니터마다 작업 영역 (작업표시줄을 뺀 곳). ListMonitors 와 같은 순서
std::vector<RECT> ListWorkAreas();

// 가상 화면(모든 모니터를 합친 영역)의 왼쪽 위. WorkerW 좌표 = 화면 좌표 - 이 값
POINT VirtualOrigin();

// 앞에 있는 창이 최대화·전체화면으로 가리고 있는 모니터인지 (monitors 와 같은 순서)
std::vector<bool> CoveredMonitors(const std::vector<RECT>& monitors);

// 원래 배경화면 다시 그리기 (끝낼 때)
void RefreshWallpaper();

bool SameRects(const std::vector<RECT>& a, const std::vector<RECT>& b);

}  // namespace bh
