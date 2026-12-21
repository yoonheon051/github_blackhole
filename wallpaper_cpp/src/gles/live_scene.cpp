#include "gles/live_scene.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <thread>

#if defined(__linux__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace bh {

namespace {

// 마지막으로 구운 그림 한 장 (프로세스 공용). 같은 크기·값으로 장면을 다시 만들 때 굽지 않고 씀
std::mutex gCacheMu;
std::shared_ptr<const phys::HoleGeometry> gCache;

std::shared_ptr<const phys::HoleGeometry> FindCached(int size, float scale, float kerr) {
    std::lock_guard lk(gCacheMu);
    if (gCache && gCache->size == size && gCache->scale == static_cast<double>(scale) &&
        gCache->spin == static_cast<double>(kerr)) {
        return gCache;
    }
    return nullptr;
}

void LowerThreadPriority() {
#if defined(__linux__)
    // 굽기는 오래 걸려도 되니 화면·입력 스레드에 양보 (리눅스는 스레드마다 nice 값이 따로 있음)
    setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 10);
#endif
}

}  // namespace

LiveScene::~LiveScene() { StopBake(); }

HoleLayout LiveScene::Layout(const LiveConfig& cfg) {
    int size = cfg.sizeOfWidth > 0 ? static_cast<int>(cfg.canvasW * cfg.sizeOfWidth)
                                   : static_cast<int>(cfg.canvasH * 0.8f);   // main.cpp kSizeRatio
    size = std::max(size / 2 * 2, 16);
    return {static_cast<int>(cfg.canvasW * cfg.centerX), static_cast<int>(cfg.canvasH * cfg.centerY), size};
}

void LiveScene::StartBake(float scale, float kerr) {
    bakingScale_ = scale;
    bakingKerr_ = kerr;
    cancel_ = std::make_shared<std::atomic<bool>>(false);
    const int size = hole_.size;
    if (GeometryPtr hit = FindCached(size, scale, kerr)) {
        std::promise<GeometryPtr> p;
        p.set_value(std::move(hit));
        baking_ = p.get_future();
        return;
    }
    baking_ = std::async(std::launch::async, [size, scale, kerr, cancel = cancel_]() -> GeometryPtr {
        LowerThreadPriority();
        phys::DiskTexture(0);   // 원반 무늬도 GL 스레드 대신 여기서 (처음 한 번만 계산됨)
        phys::DiskTexture(1);
        auto g = std::make_shared<phys::HoleGeometry>(phys::BakeGeometry(size, scale, kerr, cancel.get()));
        if (g->size == 0) return nullptr;   // 취소됨
        std::lock_guard lk(gCacheMu);
        gCache = g;
        return g;
    });
}

void LiveScene::StopBake() {
    if (!baking_.valid()) return;
    if (cancel_) cancel_->store(true);
    baking_.wait();
    baking_ = {};
}

bool LiveScene::Init(const LiveConfig& cfg, const GithubState& initial) {
    StopBake();
    cfg_ = cfg;
    state_ = initial;
    state_.events.clear();
    lastSeq_ = 0;
    for (const auto& e : initial.events) lastSeq_ = std::max(lastSeq_, e.seq);   // 켜기 전 사건은 효과로 안 씀
    const HoleTargets t = TargetsFromState(state_);
    ctrl_ = std::make_unique<HoleController>(t);
    hole_ = Layout(cfg);
    failed_ = false;
    error_.clear();
    fx_.Clear();
    fx_.SetSStars(SStarsFromRepos(state_.repos));   // 저장소마다 블랙홀 둘레를 도는 S별
    last_ = -1;
    StartBake(t.scale, SpinToKerr(t.spin));
    return FinishFirst() || !failed_;   // 남겨 둔 그림이 있으면 여기서 바로 준비됨
}

bool LiveScene::FinishFirst() {
    if (ready()) return true;
    if (failed_ || !baking_.valid() || baking_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        return false;
    }
    const GeometryPtr g = baking_.get();
    if (!g) {
        failed_ = true;
        error_ = "첫 그림 굽기가 취소됨";
        return false;
    }
    SceneParams params{ctrl_->palette(), ctrl_->dim(), bakingScale_, bakingKerr_};
    if (!renderer_.Init(cfg_.canvasW, cfg_.canvasH, hole_, params, *g, cfg_.blackBg)) {
        failed_ = true;
        error_ = renderer_.error();
        return false;
    }
    ctrl_->MarkBackgroundPainted();
    return true;
}

void LiveScene::Release() {
    StopBake();
    renderer_.Release();
}

void LiveScene::SetState(const GithubState& s) {
    for (const auto& e : s.events) {
        if (e.seq > lastSeq_) {
            lastSeq_ = e.seq;
            pending_.push_back(e);
        }
    }
    if (s.repos != state_.repos) fx_.SetSStars(SStarsFromRepos(s.repos));
    state_ = s;
    state_.events.clear();
    if (ctrl_) ctrl_->SetTargets(TargetsFromState(state_));
}

void LiveScene::SetEffectsEnabled(bool on) {
    cfg_.effects = on;
    if (!on) {
        fx_.Clear();
        pending_.clear();
    }
}

void LiveScene::Frame(double now) {
    if (!ready() && !FinishFirst()) return;   // 첫 그림을 굽는 중
    const double dt = last_ < 0 ? 0 : std::clamp(now - last_, 0.0, 1.0);   // 잠들었다 깨도 한 번에 크게 튀지 않게
    last_ = now;
    HoleController& ctrl = *ctrl_;
    ctrl.Update(dt);

    // 크기·자전: 워커가 다 구웠으면 바꿔 끼우고, 아니면 다음 굽기를 시작 (main.cpp 와 같음)
    if (baking_.valid()) {
        if (baking_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            if (const GeometryPtr baked = baking_.get()) renderer_.ReplaceGeometry(*baked, bakingScale_, bakingKerr_);
        }
    } else {
        float sc = 0, ke = 0;
        if (ctrl.NextBake(renderer_.bakedScale(), renderer_.bakedKerr(), sc, ke)) StartBake(sc, ke);
    }

    renderer_.SetLook(ctrl.palette(), ctrl.dim());
    if (ctrl.BackgroundChanged()) {   // GLES 판은 배경 빛을 매 프레임 셰이더가 계산하므로 바로 바꿔도 가벼움
        ctrl.MarkBackgroundPainted();
        renderer_.SetTint(ctrl.tint());
    }

    Rgb glow{};
    splats_.clear();
    if (cfg_.effects) {
        for (const auto& e : pending_) fx_.Trigger(e.kind, e.n, now);
        pending_.clear();
        fx_.SetAmbient(state_.today, now);   // 오늘 contribution 수만큼 감겨 드는 빛
        Rgb fxTint = ctrl.tint();
        for (float& c : fxTint) c *= ctrl.dim();
        fx_.Build(now, renderer_.bakedScale(), fxTint, splats_, glow);
    }
    renderer_.SetEffects(splats_, glow);
    renderer_.Draw(ctrl.tw());
}

}  // namespace bh
