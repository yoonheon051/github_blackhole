#pragma once
// 블랙홀을 그릴 창
// - 배경화면 모드: WorkerW 의 자식 창 (바탕화면 아이콘 뒤)
// - 창 모드(--window): 보통 창. 개발·확인용
#include <windows.h>

namespace bh {

class WallpaperWindow {
public:
    WallpaperWindow() = default;
    ~WallpaperWindow();
    WallpaperWindow(const WallpaperWindow&) = delete;
    WallpaperWindow& operator=(const WallpaperWindow&) = delete;

    // host 의 자식으로 (x, y, w, h) 크기의 창을 만듦.
    // layered: Windows 11 24H2 부터 바탕화면이 DirectComposition 으로 합성돼서, 자식 창도 layered 여야 보임
    bool CreateChild(HWND host, int w, int h, bool layered);
    bool CreateTopLevel(int w, int h);

    HWND hwnd() const { return hwnd_; }
    bool Alive() const { return hwnd_ && IsWindow(hwnd_); }
    bool CloseRequested() const { return closeRequested_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    bool Register();

    HWND hwnd_ = nullptr;
    bool closeRequested_ = false;
};

}  // namespace bh
