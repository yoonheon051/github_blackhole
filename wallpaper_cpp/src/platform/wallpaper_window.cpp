#include "platform/wallpaper_window.h"

#include "common/log.h"

namespace bh {
namespace {
constexpr wchar_t kClassName[] = L"BlackHoleWallpaperCpp";
}

WallpaperWindow::~WallpaperWindow() {
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
}

bool WallpaperWindow::Register() {
    static bool done = false;
    if (done) return true;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = &WallpaperWindow::WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    done = RegisterClassExW(&wc) != 0;
    if (!done) Log(L"RegisterClassExW 실패 (%lu)", GetLastError());
    return done;
}

bool WallpaperWindow::CreateChild(HWND host, int w, int h, bool layered) {
    if (!Register()) return false;
    hwnd_ = CreateWindowExW(layered ? WS_EX_LAYERED : 0, kClassName, L"BlackHole", WS_CHILD | WS_VISIBLE, 0, 0, w, h,
                            host, nullptr, GetModuleHandleW(nullptr), this);
    if (!hwnd_) {
        Log(L"자식 창 만들기 실패 (%lu)", GetLastError());
        return false;
    }
    if (layered) SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);   // 불투명도 255
    return true;
}

bool WallpaperWindow::CreateTopLevel(int w, int h) {
    if (!Register()) return false;
    RECT rc{0, 0, w, h};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    hwnd_ = CreateWindowExW(0, kClassName, L"블랙홀 (창 모드, 닫으면 끝)", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                            CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr,
                            GetModuleHandleW(nullptr), this);
    if (!hwnd_) Log(L"창 만들기 실패 (%lu)", GetLastError());
    return hwnd_ != nullptr;
}

LRESULT CALLBACK WallpaperWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<WallpaperWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;   // 지우지 않음 (깜빡임 방지, D3D 가 다 칠함)
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);   // 그리는 건 렌더 루프가 함
            return 0;
        case WM_CLOSE:
            if (self) self->closeRequested_ = true;
            return 0;
        case WM_DESTROY:
            if (self) self->hwnd_ = nullptr;
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

}  // namespace bh
