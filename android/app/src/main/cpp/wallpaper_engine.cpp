#include "wallpaper_engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "scene/state_source.h"

#ifdef __ANDROID__
#include <android/log.h>
#include <android/native_window.h>
#define BH_LOG(...) __android_log_print(ANDROID_LOG_INFO, "blackhole", __VA_ARGS__)
#else
// 리눅스에서 시험할 때: 창 대신 pbuffer (Mesa surfaceless). tests/host_engine_test.cpp 참고
#include <EGL/eglext.h>
#define BH_LOG(...) (std::fprintf(stderr, "[blackhole] " __VA_ARGS__), std::fputc('\n', stderr))
#endif

namespace bh {

namespace {

using Clock = std::chrono::steady_clock;

#ifdef __ANDROID__
void AcquireWindow(EGLNativeWindowType w) { if (w) ANativeWindow_acquire(w); }
void ReleaseWindow(EGLNativeWindowType w) { if (w) ANativeWindow_release(w); }
EGLDisplay OpenDisplay() { return eglGetDisplay(EGL_DEFAULT_DISPLAY); }
constexpr EGLint kSurfaceBit = EGL_WINDOW_BIT;
EGLSurface CreateSurface(EGLDisplay dpy, EGLConfig cfg, EGLNativeWindowType w) {
    return eglCreateWindowSurface(dpy, cfg, w, nullptr);
}
#else
void AcquireWindow(EGLNativeWindowType) {}
void ReleaseWindow(EGLNativeWindowType) {}
EGLDisplay OpenDisplay() {
    auto get = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay d = get ? get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : EGL_NO_DISPLAY;
    return d != EGL_NO_DISPLAY ? d : eglGetDisplay(EGL_DEFAULT_DISPLAY);
}
constexpr EGLint kSurfaceBit = EGL_PBUFFER_BIT;
EGLSurface CreateSurface(EGLDisplay dpy, EGLConfig cfg, EGLNativeWindowType w) {
    // 시험용 '창' 값 = 가로 × 10000 + 세로
    const auto v = static_cast<long long>((uintptr_t)w);
    const EGLint attr[] = {EGL_WIDTH, static_cast<EGLint>(v / 10000), EGL_HEIGHT, static_cast<EGLint>(v % 10000), EGL_NONE};
    return eglCreatePbufferSurface(dpy, cfg, attr);
}
#endif

}  // namespace

WallpaperEngine::WallpaperEngine() { thread_ = std::thread([this] { Loop(); }); }

WallpaperEngine::~WallpaperEngine() {
    {
        std::lock_guard lk(m_);
        quit_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    ReleaseWindow(pendingWindow_);
}

void WallpaperEngine::SetWindow(EGLNativeWindowType window) {
    std::unique_lock lk(m_);
    AcquireWindow(window);
    ReleaseWindow(pendingWindow_);   // 아직 렌더 스레드가 안 가져간 이전 요청
    pendingWindow_ = window;
    const unsigned seq = ++windowSeq_;
    cv_.notify_all();
    // 화면이 없어질 때는 렌더 스레드가 그 화면을 다 놓을 때까지 기다려야 함
    if (!window) cv_.wait(lk, [&] { return appliedSeq_ >= seq || quit_; });
}

void WallpaperEngine::SetVisible(bool visible) {
    {
        std::lock_guard lk(m_);
        visible_ = visible;
    }
    cv_.notify_all();
}

bool WallpaperEngine::SetStateJson(const std::string& json) {
    std::optional<GithubState> s = StateFromJson(json);
    if (!s) return false;
    {
        std::lock_guard lk(m_);
        latestState_ = *s;
        pendingState_ = std::move(s);
    }
    cv_.notify_all();
    return true;
}

void WallpaperEngine::SetOptions(const EngineOptions& o) {
    {
        std::lock_guard lk(m_);
        opts_ = o;
        opts_.fps = std::clamp(o.fps, 1, 60);
        opts_.renderScale = std::clamp(o.renderScale, 0.25f, 1.0f);
        optsChanged_ = true;
    }
    cv_.notify_all();
}

long long WallpaperEngine::frames() const {
    std::lock_guard lk(m_);
    return frames_;
}

// ---------------- 렌더 스레드 ----------------

void WallpaperEngine::Loop() {
    const Clock::time_point start = Clock::now();
    Clock::time_point next = start;
    for (;;) {
        std::optional<GithubState> state;
        bool optsChanged = false;
        EngineOptions opts;
        {
            std::unique_lock lk(m_);
            cv_.wait(lk, [&] { return quit_ || windowSeq_ != appliedSeq_ || (visible_ && hasSurface_); });
            if (quit_) break;
            if (windowSeq_ != appliedSeq_) {
                // 화면 바뀜: 이전 화면을 놓고 새 화면을 붙임 (잠금을 쥔 채로: SetWindow 가 기다리는 중일 수 있음)
                DetachSurface();
                EGLNativeWindowType w = pendingWindow_;
                pendingWindow_ = {};
                if (w && !AttachSurface(w)) ReleaseWindow(w);
                hasSurface_ = surface_ != EGL_NO_SURFACE;
                appliedSeq_ = windowSeq_;
                cv_.notify_all();
                next = Clock::now();
                continue;
            }
            state = std::move(pendingState_);
            pendingState_.reset();
            optsChanged = optsChanged_;
            optsChanged_ = false;
            opts = opts_;
        }

        // 옵션: 해상도·배치가 바뀌면 장면을 새로 만들고, fps·효과만이면 그대로
        if (optsChanged) {
            const bool layout = opts.renderScale != active_.renderScale || opts.centerY != active_.centerY ||
                                opts.sizeOfWidth != active_.sizeOfWidth;
            if (layout) ReleaseScene();
            active_ = opts;
            if (scene_) scene_->SetEffectsEnabled(opts.effects);
        }
        if (!EnsureScene(surfW_, surfH_) || scene_->failed()) {
            if (scene_ && scene_->failed()) BH_LOG("장면을 만들지 못함: %s", scene_->error().c_str());
            // 장면을 못 만들면 (GL 오류 등) 바쁘게 돌지 않게 쉬었다가 다시. 화면이 바뀌면 바로 깸
            std::unique_lock lk(m_);
            cv_.wait_for(lk, std::chrono::seconds(2), [&] { return quit_ || windowSeq_ != appliedSeq_; });
            continue;
        }
        if (state) scene_->SetState(*state);

        const bool drawn = DrawFrame(std::chrono::duration<double>(Clock::now() - start).count());
        if (drawn) {
            std::lock_guard lk(m_);
            ++frames_;
        }

        // 다음 프레임까지 쉼 (보이지 않게 되거나 화면이 바뀌면 바로 깸). 첫 그림을 굽는 중이면 50ms 마다 확인만
        const auto period = drawn ? std::chrono::microseconds(1'000'000 / std::max(active_.fps, 1))
                                  : std::chrono::microseconds(50'000);
        next += period;
        const auto now = Clock::now();
        if (next < now - period) next = now;   // 많이 밀렸으면 따라잡으려 하지 않음
        std::unique_lock lk(m_);
        cv_.wait_until(lk, next, [&] { return quit_ || windowSeq_ != appliedSeq_ || !visible_; });
    }
    ReleaseAll();
}

bool WallpaperEngine::EnsureContext() {
    if (ctx_ != EGL_NO_CONTEXT) return true;
    dpy_ = OpenDisplay();
    if (dpy_ == EGL_NO_DISPLAY || !eglInitialize(dpy_, nullptr, nullptr)) {
        BH_LOG("EGL 디스플레이를 열지 못함");
        dpy_ = EGL_NO_DISPLAY;
        return false;
    }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint attr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, kSurfaceBit,
                           EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 0,
                           EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 0, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(dpy_, attr, &config_, 1, &n) || n < 1) {
        BH_LOG("GLES 3 를 그릴 수 있는 EGL 설정이 없음");
        return false;
    }
    const EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    ctx_ = eglCreateContext(dpy_, config_, EGL_NO_CONTEXT, ctxAttr);
    if (ctx_ == EGL_NO_CONTEXT) {
        BH_LOG("GLES 3 컨텍스트를 만들지 못함 (0x%x)", eglGetError());
        return false;
    }
    return true;
}

bool WallpaperEngine::AttachSurface(EGLNativeWindowType window) {
    if (!EnsureContext()) return false;
    surface_ = CreateSurface(dpy_, config_, window);
    if (surface_ == EGL_NO_SURFACE || !eglMakeCurrent(dpy_, surface_, surface_, ctx_)) {
        BH_LOG("화면(EGLSurface)을 만들지 못함 (0x%x)", eglGetError());
        if (surface_ != EGL_NO_SURFACE) eglDestroySurface(dpy_, surface_);
        surface_ = EGL_NO_SURFACE;
        return false;
    }
    window_ = window;
    eglSwapInterval(dpy_, 1);
    eglQuerySurface(dpy_, surface_, EGL_WIDTH, &surfW_);
    eglQuerySurface(dpy_, surface_, EGL_HEIGHT, &surfH_);
    // 처음 굽는 동안(1~2초) 이전 화면 찌꺼기 대신 검정을 보여 줌
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, surfW_, surfH_);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    eglSwapBuffers(dpy_, surface_);
    BH_LOG("화면 %dx%d", surfW_, surfH_);
    return true;
}

void WallpaperEngine::DetachSurface() {
    if (surface_ == EGL_NO_SURFACE) return;
    // 장면(텍스처·셰이더)은 컨텍스트에 남겨 둠: 같은 크기 화면이 다시 오면 다시 굽지 않음
    eglMakeCurrent(dpy_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(dpy_, surface_);
    surface_ = EGL_NO_SURFACE;
    ReleaseWindow(window_);
    window_ = {};
}

bool WallpaperEngine::EnsureScene(int surfW, int surfH) {
    if (surface_ == EGL_NO_SURFACE) return false;
    // 화면 크기는 돌리기 등으로 바뀔 수 있음 (surfaceChanged)
    EGLint w = surfW, h = surfH;
    eglQuerySurface(dpy_, surface_, EGL_WIDTH, &w);
    eglQuerySurface(dpy_, surface_, EGL_HEIGHT, &h);
    surfW_ = w;
    surfH_ = h;
    const int cw = std::max(16, static_cast<int>(std::lround(w * active_.renderScale)));
    const int ch = std::max(16, static_cast<int>(std::lround(h * active_.renderScale)));
    if (scene_ && !scene_->failed() && cw == canvasW_ && ch == canvasH_) return true;   // 굽는 중이어도 그대로

    ReleaseScene();
    glGenRenderbuffers(1, &color_);
    glBindRenderbuffer(GL_RENDERBUFFER, color_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, cw, ch);
    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        BH_LOG("그림판(FBO)을 만들지 못함");
        ReleaseScene();
        return false;
    }
    LiveConfig cfg;
    cfg.canvasW = cw;
    cfg.canvasH = ch;
    cfg.centerX = 0.5f;
    cfg.centerY = active_.centerY;
    // 가로 화면(태블릿·돌리기)에서는 짧은 변 기준으로: 세로 화면과 같은 크기로 보이게
    cfg.sizeOfWidth = active_.sizeOfWidth * static_cast<float>(std::min(cw, ch)) / static_cast<float>(cw);
    cfg.effects = active_.effects;
    GithubState initial;
    {
        std::lock_guard lk(m_);
        initial = latestState_;
        pendingState_.reset();   // 지금 상태로 바로 굽기 때문에 따로 넘길 필요 없음
    }
    sceneStart_ = Clock::now();
    sceneLogged_ = false;
    scene_ = std::make_unique<LiveScene>();
    if (!scene_->Init(cfg, initial)) {   // 첫 그림은 워커가 구움. 여기서는 기다리지 않음
        BH_LOG("장면을 만들지 못함: %s", scene_->error().c_str());
        ReleaseScene();
        return false;
    }
    canvasW_ = cw;
    canvasH_ = ch;
    BH_LOG("장면 %dx%d (화면 %dx%d), 블랙홀 %dpx", cw, ch, w, h, LiveScene::Layout(cfg).size);
    return true;
}

void WallpaperEngine::ReleaseScene() {
    if (scene_) {
        scene_->Release();
        scene_.reset();
    }
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (color_) glDeleteRenderbuffers(1, &color_);
    fbo_ = color_ = 0;
    canvasW_ = canvasH_ = 0;
}

void WallpaperEngine::ReleaseAll() {
    if (ctx_ != EGL_NO_CONTEXT) {
        // 화면이 붙어 있으면 GL 자원을 직접 지우고, 아니면 (컨텍스트를 붙일 수 없을 수도 있으니)
        // 장면의 GL 이름만 버림: 컨텍스트를 없애면 그 자원도 같이 없어짐
        if (surface_ != EGL_NO_SURFACE && eglMakeCurrent(dpy_, surface_, surface_, ctx_)) {
            ReleaseScene();
        } else if (eglMakeCurrent(dpy_, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx_)) {   // EGL_KHR_surfaceless_context
            ReleaseScene();
        } else {
            ReleaseScene();   // GL 호출은 컨텍스트가 없어서 아무 일도 안 함
        }
    }
    DetachSurface();
    if (dpy_ != EGL_NO_DISPLAY) {
        eglMakeCurrent(dpy_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (ctx_ != EGL_NO_CONTEXT) eglDestroyContext(dpy_, ctx_);
        eglTerminate(dpy_);
    }
    ctx_ = EGL_NO_CONTEXT;
    dpy_ = EGL_NO_DISPLAY;
}

bool WallpaperEngine::DrawFrame(double now) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    scene_->Frame(now);
    if (!scene_->ready()) return false;   // 첫 그림을 굽는 중 (화면에는 AttachSurface 가 칠한 검정)
    if (!sceneLogged_) {
        sceneLogged_ = true;
        BH_LOG("첫 그림 준비 %.0fms", std::chrono::duration<double, std::milli>(Clock::now() - sceneStart_).count());
    }
    // 작게 그린 그림판을 화면 크기로 늘려 붙임
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, canvasW_, canvasH_, 0, 0, surfW_, surfH_, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    if (!eglSwapBuffers(dpy_, surface_)) {
        const EGLint e = eglGetError();
        BH_LOG("eglSwapBuffers 실패 0x%x", e);
        if (e == EGL_BAD_SURFACE || e == EGL_BAD_NATIVE_WINDOW) {
            // 화면이 망가짐: Kotlin 이 surfaceDestroyed/Created 로 새 화면을 줄 때까지 기다림
            std::lock_guard lk(m_);
            DetachSurface();
            hasSurface_ = false;
        }
    }
    return true;
}

}  // namespace bh
