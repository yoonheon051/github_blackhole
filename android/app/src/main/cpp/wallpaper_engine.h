#pragma once
// 라이브 배경화면 한 개(홈 화면 하나, 또는 미리보기 하나)를 그리는 엔진
//
//   Kotlin(WallpaperService.Engine) ──JNI──▶ WallpaperEngine ──▶ 렌더 스레드
//                                                                  ├ EGL (ANativeWindow 위 GLES 3.0)
//                                                                  ├ LiveScene (wallpaper_cpp/src/gles, Windows·리눅스 판과 같은 물리·장면)
//                                                                  └ 작게 그린 그림판(FBO) → 화면 크기로 늘려 붙임 (glBlitFramebuffer)
//
// 모든 GL 일은 렌더 스레드에서만. 공개 함수는 아무 스레드(보통 Android 메인 스레드)에서 불러도 됨.
// SetWindow(nullptr) 는 렌더 스레드가 화면(EGLSurface)을 다 놓을 때까지 기다림 (surfaceDestroyed 규칙).
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "gles/live_scene.h"
#include "scene/github_state.h"

namespace bh {

struct EngineOptions {
    int fps = 30;               // 초당 그리는 횟수 (절전 모드면 Kotlin 이 낮춤)
    bool effects = true;        // 사건 효과·오늘의 빛
    float renderScale = 0.6f;   // 화면 대비 실제로 그리는 해상도 (작을수록 가벼움, 늘려 붙이므로 조금 흐려짐)
    float centerY = 0.6f;       // 블랙홀 가운데 높이 (화면 높이 대비, 위에서부터). 시계·위젯과 안 겹치게 조금 아래
    float sizeOfWidth = 1.25f;  // 블랙홀 정사각형 한 변 = 화면 너비 × 이 값 (원반 선이 화면 양옆까지 뻗게)
};

class WallpaperEngine {
public:
    WallpaperEngine();
    ~WallpaperEngine();   // 렌더 스레드를 멈추고 모든 자원을 놓음
    WallpaperEngine(const WallpaperEngine&) = delete;
    WallpaperEngine& operator=(const WallpaperEngine&) = delete;

    // 그릴 화면. nullptr 이면 화면이 없어짐 → 렌더 스레드가 놓을 때까지 기다림.
    // 창은 이 함수가 하나 더 붙잡고(acquire), 다 쓰면 놓음(release). 부른 쪽은 자기 것을 바로 놓아도 됨.
    void SetWindow(EGLNativeWindowType window);
    void SetVisible(bool visible);
    // 깃허브 상태 (state_source 의 JSON: langs, contrib, streak, idle_h, today, events)
    bool SetStateJson(const std::string& json);
    void SetOptions(const EngineOptions& o);

    // 시험용: 렌더 스레드가 그린 프레임 수
    long long frames() const;

private:
    void Loop();
    // 아래는 렌더 스레드에서만
    bool EnsureContext();
    bool AttachSurface(EGLNativeWindowType window);
    void DetachSurface();
    bool EnsureScene(int surfW, int surfH);
    void ReleaseScene();
    void ReleaseAll();
    bool DrawFrame(double now);   // 첫 그림을 굽는 중이면 그리지 않고 false

    // ---- 스레드 사이에 주고받는 것 (m_ 로 보호) ----
    mutable std::mutex m_;
    std::condition_variable cv_;
    bool quit_ = false;
    bool visible_ = false;
    EGLNativeWindowType pendingWindow_ = {};
    unsigned windowSeq_ = 0, appliedSeq_ = 0;   // SetWindow 요청 번호 / 렌더 스레드가 처리한 번호
    bool hasSurface_ = false;
    std::optional<GithubState> pendingState_;
    GithubState latestState_;                   // 장면을 새로 만들 때 쓰는 마지막 상태
    EngineOptions opts_;
    bool optsChanged_ = false;
    long long frames_ = 0;

    // ---- 렌더 스레드 전용 ----
    EGLDisplay dpy_ = EGL_NO_DISPLAY;
    EGLConfig config_ = nullptr;
    EGLContext ctx_ = EGL_NO_CONTEXT;
    EGLSurface surface_ = EGL_NO_SURFACE;
    EGLNativeWindowType window_ = {};
    std::unique_ptr<LiveScene> scene_;
    GLuint fbo_ = 0, color_ = 0;
    int canvasW_ = 0, canvasH_ = 0, surfW_ = 0, surfH_ = 0;
    EngineOptions active_;                      // 지금 장면을 만든 옵션
    std::chrono::steady_clock::time_point sceneStart_{};
    bool sceneLogged_ = false;

    std::thread thread_;
};

}  // namespace bh
