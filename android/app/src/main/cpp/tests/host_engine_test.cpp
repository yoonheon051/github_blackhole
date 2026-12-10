// WallpaperEngine 을 리눅스에서 시험 (Android 없이). 창 대신 pbuffer, 스레드 주고받기·화면 바뀜·상태 바뀜을 확인
//   g++ -std=c++20 -I../../../../../wallpaper_cpp/src -I.. -I<빌드>/gles_gen tests/host_engine_test.cpp ../wallpaper_engine.cpp
//       <빌드>/libbh_core.a -lEGL -lGLESv2 -lpthread
#include <chrono>
#include <cstdio>
#include <thread>

#include "wallpaper_engine.h"

using namespace std::chrono_literals;

static EGLNativeWindowType FakeWindow(int w, int h) {
    return (EGLNativeWindowType)(uintptr_t)(w * 10000 + h);   // 플랫폼마다 포인터·정수가 달라서 C 형변환
}

int main() {
    int fails = 0;
    auto check = [&](bool ok, const char* what) {
        std::printf("%s %s\n", ok ? "OK  " : "FAIL", what);
        if (!ok) ++fails;
    };
    {
        bh::WallpaperEngine e;
        e.SetStateJson(R"({"langs":{"Kotlin":0.6,"Python":0.4},"contrib":12,"streak":4,"idle_h":1,"today":3})");
        bh::EngineOptions o;
        o.fps = 30;
        e.SetOptions(o);
        e.SetWindow(FakeWindow(540, 1200));
        std::this_thread::sleep_for(300ms);
        check(e.frames() == 0, "보이지 않으면 그리지 않음");
        e.SetVisible(true);
        std::this_thread::sleep_for(4s);   // 첫 굽기 + 그리기
        const long long f1 = e.frames();
        std::printf("     4초 동안 %lld 프레임\n", f1);
        check(f1 > 10, "보이면 그림");
        e.SetVisible(false);
        std::this_thread::sleep_for(200ms);
        const long long f2 = e.frames();
        std::this_thread::sleep_for(500ms);
        check(e.frames() == f2, "다시 숨기면 멈춤");
        // 화면 없어짐 → SetWindow(nullptr) 가 돌아오면 렌더 스레드는 화면을 놓은 상태
        const auto t0 = std::chrono::steady_clock::now();
        e.SetWindow(EGLNativeWindowType{});
        std::printf("     화면 놓기 %.1fms\n",
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        check(true, "SetWindow(없음) 이 돌아옴");
        // 같은 크기 화면이 다시 옴 (굽지 않아야 빠름) + 상태 바뀜 + 사건
        e.SetVisible(true);
        e.SetWindow(FakeWindow(540, 1200));
        e.SetStateJson(R"({"langs":{"Rust":1},"contrib":50,"streak":10,"idle_h":0,"today":8,
                           "events":[{"seq":1,"kind":"merge","n":1}]})");
        std::this_thread::sleep_for(2s);
        check(e.frames() > f2 + 10, "화면 다시 붙이고 그림");
        // 돌리기 (크기 바뀜) + 옵션 바꿈
        e.SetWindow(EGLNativeWindowType{});
        e.SetWindow(FakeWindow(1200, 540));
        o.renderScale = 0.45f;
        o.fps = 15;
        e.SetOptions(o);
        const long long f3 = e.frames();
        std::this_thread::sleep_for(3s);
        check(e.frames() > f3 + 5, "가로 화면 + 옵션 바꾼 뒤에도 그림");
        // 보이는 채로 소멸 (스레드 정리)
    }
    check(true, "보이는 채로 엔진 지우기");
    std::printf(fails ? "\n실패 %d\n" : "\n모두 통과\n", fails);
    return fails ? 1 : 0;
}
