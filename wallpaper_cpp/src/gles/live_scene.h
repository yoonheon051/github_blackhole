#pragma once
// 실시간 블랙홀 한 장면 (main.cpp RunSession 의 '플랫폼과 무관한 부분'을 옮긴 것)
//   깃허브 상태 → HoleController 로 부드럽게 → GlesRenderer 로 그림
//   - 색·밝기·배경 빛: 매 프레임 (가벼움)
//   - 크기·자전: 새 그림 굽기를 워커 스레드에서 하고, 다 되면 바꿔 끼움 (첫 그림도. GL 스레드는 굽기를 기다리지 않음)
//   - 구운 그림 한 장은 프로세스 안에 남겨 둠: 같은 크기·값으로 다시 만들면(미리보기 → 실제 배경화면 등) 굽지 않음
//   - 사건 효과: 새 사건(seq 가 늘어난 것)과 오늘 contribution 을 HoleEffects 로
// Android 라이브 배경화면(android/)과 리눅스 판이 같이 씀. 모든 함수는 GL 스레드에서 부를 것.
#include <atomic>
#include <future>
#include <memory>
#include <string>
#include <vector>

#include "gles/gles_renderer.h"
#include "scene/effects.h"
#include "scene/github_state.h"
#include "scene/hole_controller.h"

namespace bh {

struct LiveConfig {
    int canvasW = 0, canvasH = 0;   // 그리는 해상도 (화면보다 작게 그려서 키워도 됨)
    float centerX = 0.5f;           // 블랙홀 가운데 (그림판 너비·높이 대비)
    float centerY = 0.5f;
    float sizeOfWidth = 0;          // 블랙홀 정사각형 한 변 = 그림판 너비 × 이 값 (0 이면 높이 × 0.8, Windows 판과 같음)
    bool effects = true;            // 사건 효과·오늘의 빛
    bool blackBg = false;           // 배경 대신 검정 (비교용)
};

class LiveScene {
public:
    LiveScene() = default;
    ~LiveScene();

    // 설정·상태를 정하고 첫 그림 굽기를 워커에서 시작 (기다리지 않음. 남겨 둔 같은 그림이 있으면 바로 GL 준비).
    // 첫 그림이 다 구워지면 Frame 이 GL 자원을 만들고 ready() 가 됨. 실패하면 false 또는 failed(), error() 에 이유
    bool Init(const LiveConfig& cfg, const GithubState& initial);
    void Release();   // 굽기를 취소하고 GL 자원 놓기 (컨텍스트가 살아 있을 때). 취소는 수십 ms 안에 끝남
    bool ready() const { return renderer_.ready(); }
    bool failed() const { return failed_; }
    const std::string& error() const { return error_; }

    // 새 깃허브 상태. events 중 처음 보는 것(seq)만 효과로. now: Frame 과 같은 시계(초)
    void SetState(const GithubState& s);
    const GithubState& state() const { return state_; }

    // 시간을 now(초)로 진행하고 지금 바인드된 프레임버퍼에 그림
    void Frame(double now);

    // 효과를 끔/켬 (Android 절전 모드 등). 끄면 진행 중인 효과도 지움
    void SetEffectsEnabled(bool on);
    bool baking() const { return baking_.valid(); }

    GlesRenderer& renderer() { return renderer_; }
    const HoleController& controller() const { return *ctrl_; }
    static HoleLayout Layout(const LiveConfig& cfg);

private:
    LiveConfig cfg_;
    GlesRenderer renderer_;
    std::unique_ptr<HoleController> ctrl_;
    GithubState state_;
    std::string error_;
    HoleEffects fx_;
    std::vector<GithubEvent> pending_;
    long long lastSeq_ = 0;
    std::vector<FxSplat> splats_;
    double last_ = -1;

    using GeometryPtr = std::shared_ptr<const phys::HoleGeometry>;
    void StartBake(float scale, float kerr);
    void StopBake();
    bool FinishFirst();   // 첫 그림이 다 됐으면 GL 준비. 실패하면 failed_

    HoleLayout hole_{};
    bool failed_ = false;
    std::future<GeometryPtr> baking_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    float bakingScale_ = 0, bakingKerr_ = 0;
};

}  // namespace bh
