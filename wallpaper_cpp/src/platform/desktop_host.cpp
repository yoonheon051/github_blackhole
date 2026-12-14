#include "platform/desktop_host.h"

#include <algorithm>
#include <cwchar>

namespace bh {

HWND FindWallpaperHost() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return nullptr;

    // Progman 에게 아이콘 뒤 WorkerW 를 만들어 달라고 요청 (Wallpaper Engine 등이 쓰는 방법)
    DWORD_PTR res = 0;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &res);
    SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, &res);

    // Windows 11 24H2 이후: WorkerW 가 Progman 의 자식으로 생김
    if (HWND worker = FindWindowExW(progman, nullptr, L"WorkerW", nullptr)) return worker;

    // 예전 Windows: 아이콘(SHELLDLL_DefView)을 가진 창 바로 다음의 WorkerW
    HWND found = nullptr;
    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            if (FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr)) {
                if (HWND w = FindWindowExW(nullptr, hwnd, L"WorkerW", nullptr)) {
                    *reinterpret_cast<HWND*>(lp) = w;
                    return FALSE;
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}

namespace {
std::vector<RECT> EnumMonitors(bool work) {
    struct Item {
        RECT rc;
        bool primary;
    };
    std::vector<Item> items;
    std::pair<std::vector<Item>*, bool> ctx{&items, work};
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR mon, HDC, LPRECT, LPARAM lp) -> BOOL {
            MONITORINFO mi{sizeof(mi)};
            if (GetMonitorInfoW(mon, &mi)) {
                auto* p = reinterpret_cast<std::pair<std::vector<Item>*, bool>*>(lp);
                p->first->push_back({p->second ? mi.rcWork : mi.rcMonitor, (mi.dwFlags & MONITORINFOF_PRIMARY) != 0});
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.primary > b.primary; });
    std::vector<RECT> out;
    out.reserve(items.size());
    for (const auto& it : items) out.push_back(it.rc);
    return out;
}
}  // namespace

std::vector<RECT> ListMonitors() { return EnumMonitors(false); }
std::vector<RECT> ListWorkAreas() { return EnumMonitors(true); }

POINT VirtualOrigin() {
    return {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN)};
}

std::vector<bool> CoveredMonitors(const std::vector<RECT>& monitors) {
    std::vector<bool> out(monitors.size(), false);
    HWND fg = GetForegroundWindow();
    if (!fg) return out;

    wchar_t cls[64]{};
    GetClassNameW(fg, cls, 64);
    for (const wchar_t* shell : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) {
        if (wcscmp(cls, shell) == 0) return out;   // 바탕화면·작업 표시줄이 앞이면 가린 게 아님
    }

    RECT rc{};
    GetWindowRect(fg, &rc);
    const bool zoomed = IsZoomed(fg) != FALSE;
    const LONG cx = (rc.left + rc.right) / 2, cy = (rc.top + rc.bottom) / 2;
    for (size_t i = 0; i < monitors.size(); ++i) {
        const RECT& m = monitors[i];
        if (zoomed && m.left <= cx && cx < m.right && m.top <= cy && cy < m.bottom) {
            out[i] = true;   // 최대화된 창이 있는 모니터
        } else if (rc.left <= m.left && rc.top <= m.top && rc.right >= m.right && rc.bottom >= m.bottom) {
            out[i] = true;   // 전체화면 창
        }
    }
    return out;
}

void RefreshWallpaper() {
    wchar_t path[MAX_PATH * 2]{};
    SystemParametersInfoW(SPI_GETDESKWALLPAPER, static_cast<UINT>(std::size(path)), path, 0);
    SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, path, 0);
}

bool SameRects(const std::vector<RECT>& a, const std::vector<RECT>& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const RECT& x, const RECT& y) {
               return x.left == y.left && x.top == y.top && x.right == y.right && x.bottom == y.bottom;
           });
}

}  // namespace bh
