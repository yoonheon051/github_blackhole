#include "gles/live_scene.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace bh {

LiveScene::~LiveScene() {
    // 굽는 중이면 끝날 때까지 기다림 (std::async 의 future 가 소멸자에서 기다리므로 명시만)
    if (baking_.valid()) baking_.wait();
}

HoleLayout LiveScene::Layout(const LiveConfig& cfg) {
    int size = cfg.sizeOfWidth > 0 ? static_cast<int>(cfg.canvasW * cfg.sizeOfWidth)
                                   : static_cast<int>(cfg.canvasH * 0.8f);   // main.cpp kSizeRatio
    size = std::max(size / 2 * 2, 16);
    return {static_cast<int>(cfg.canvasW * cfg.centerX), static_cast<int>(cfg.canvasH * cfg.centerY), size};
}

bool LiveScene::Init(const LiveConfig& cfg, const GithubState& initial) {
    cfg_ = cfg;
    state_ = initial;
    state_.events.clear();
    lastSeq_ = 0;
    for (const auto& e : initial.events) lastSeq_ = std::max(lastSeq_, e.seq);   // 켜기 전 사건은 효과로 안 씀
    const HoleTargets t = TargetsFromState(state_);
    ctrl_ = std::make_unique<HoleController>(t);
    const float scale = t.scale, kerr = SpinToKerr(t.spin);
    const HoleLayout hole = Layout(cfg);
    const phys::HoleGeometry g = phys::BakeGeometry(hole.size, scale, kerr);
    SceneParams params{ctrl_->palette(), ctrl_->dim(), scale, kerr};
    if (!renderer_.Init(cfg.canvasW, cfg.canvasH, hole, params, g, cfg.blackBg)) {
        error_ = renderer_.error();
        return false;
    }
    ctrl_->MarkBackgroundPainted();
    fx_.Clear();
    last_ = -1;
    return true;
}

void LiveScene::Release() {
    if (baking_.valid()) baking_.wait();
    baking_ = {};
    renderer_.Release();
}

void LiveScene::SetState(const GithubState& s) {
    for (const auto& e : s.events) {
        if (e.seq > lastSeq_) {
            lastSeq_ = e.seq;
            pending_.push_back(e);
        }
    }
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
    if (!ready()) return;
    const double dt = last_ < 0 ? 0 : std::clamp(now - last_, 0.0, 1.0);   // 잠들었다 깨도 한 번에 크게 튀지 않게
    last_ = now;
    HoleController& ctrl = *ctrl_;
    ctrl.Update(dt);

    // 크기·자전: 워커가 다 구웠으면 바꿔 끼우고, 아니면 다음 굽기를 시작 (main.cpp 와 같음)
    if (baking_.valid()) {
        if (baking_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const phys::HoleGeometry baked = baking_.get();
            renderer_.ReplaceGeometry(baked, bakingScale_, bakingKerr_);
        }
    } else if (ctrl.NextBake(renderer_.bakedScale(), renderer_.bakedKerr(), bakingScale_, bakingKerr_)) {
        const int size = renderer_.hole().size;
        const float sc = bakingScale_, ke = bakingKerr_;
        baking_ = std::async(std::launch::async, [size, sc, ke] { return phys::BakeGeometry(size, sc, ke); });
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
