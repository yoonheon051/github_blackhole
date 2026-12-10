// GLES 렌더러 확인용 스냅숏 (Windows 판 blackhole.exe --snapshot 과 옵션·결과가 같음)
//   blackhole_gles_snapshot --snapshot a.bmp [--size 864] [--t 1.3] [--black]
//       [--lang Python:3,Kotlin:1] [--contrib 40] [--streak 10] [--idle 120] [--today 8]
//       [--fx commit:3,merge:1] [--fx-rand 파일]
// tests/compare_python.py, tests/compare_effects.py 에 --exe 로 넘기면 Python 판과 비교할 수 있음.
// Android 와 리눅스 판이 쓰는 셰이더(gles/shaders)를 GPU 없는 곳에서도 그대로 시험하려고 만듦.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "egl_offscreen.h"
#include "gles/gles_renderer.h"
#include "image_io.h"
#include "physics/constants.h"
#include "scene/effects.h"
#include "scene/github_state.h"
#include "scene/hole_controller.h"

using namespace bh;

int main(int argc, char** argv) {
    std::string out, lang, fxSpec, fxRand;
    int size = 864, contrib = -1, streak = -1, today = -1;
    double t = 1.3, idle = -1;
    bool black = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--snapshot") out = next();
        else if (a == "--size") size = std::atoi(next().c_str());
        else if (a == "--t") t = std::atof(next().c_str());
        else if (a == "--black") black = true;
        else if (a == "--lang") lang = next();
        else if (a == "--contrib") contrib = std::atoi(next().c_str());
        else if (a == "--streak") streak = std::atoi(next().c_str());
        else if (a == "--idle") idle = std::atof(next().c_str());
        else if (a == "--today") today = std::atoi(next().c_str());
        else if (a == "--fx") fxSpec = next();
        else if (a == "--fx-rand") fxRand = next();
        else {
            std::fprintf(stderr, "모르는 옵션: %s\n", a.c_str());
            return 2;
        }
    }
    if (out.empty()) {
        std::fprintf(stderr, "--snapshot <파일.bmp> 가 필요함\n");
        return 2;
    }

    // main.cpp 와 같은 방식으로 값 정하기
    GithubState s;
    s.langs = ParseLangs(lang);
    if (contrib >= 0) s.contrib = contrib;
    if (streak >= 0) s.streak = streak;
    if (idle >= 0) s.idleH = static_cast<float>(idle);
    if (today >= 0) s.today = today;
    const HoleTargets targets = TargetsFromState(s);
    HoleController ctrl(targets);
    const float scale = targets.scale, kerr = SpinToKerr(targets.spin);
    const SceneParams params{ctrl.palette(), ctrl.dim(), scale, kerr};

    EglOffscreen egl;
    std::string err;
    if (!egl.Init(size, size, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const auto t0 = std::chrono::steady_clock::now();
    const phys::HoleGeometry g = phys::BakeGeometry(size, scale, kerr);
    const double bakeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    GlesRenderer r;
    if (!r.Init(size, size, {size / 2, size / 2, size}, params, g, black)) {
        std::fprintf(stderr, "렌더러: %s\n", r.error().c_str());
        return 1;
    }

    if (!fxSpec.empty() || s.today > 0) {
        // 0초에 사건 → t 초까지 30fps 로 진행한 효과 (main.cpp RunSnapshot 과 같음)
        HoleEffects fx;
        if (!fxRand.empty()) {
            std::ifstream in(fxRand);
            std::vector<double> vals;
            for (double v; in >> v;) vals.push_back(v);
            fx.random().SetReplay(std::move(vals));
        }
        fx.SetAmbient(std::max(s.today, 0), 0.0);
        size_t pos = 0;
        while (pos < fxSpec.size()) {
            size_t end = fxSpec.find(',', pos);
            if (end == std::string::npos) end = fxSpec.size();
            const std::string item = fxSpec.substr(pos, end - pos);
            const size_t colon = item.find(':');
            const int count = colon == std::string::npos ? 1 : std::atoi(item.c_str() + colon + 1);
            fx.Trigger(item.substr(0, colon), count, 0.0);
            pos = end + 1;
        }
        Rgb tint = PaletteAverage(params.palette), glow{};
        for (float& c : tint) c *= params.dim;
        std::vector<FxSplat> splats;
        for (int k = 0; k / 30.0 <= t + 1e-6; ++k) fx.Build(k / 30.0, scale, tint, splats, glow);
        r.SetEffects(splats, glow);
    }

    const auto t1 = std::chrono::steady_clock::now();
    r.Draw(t * phys::SPIN_SPEED);
    const std::vector<uint32_t> px = r.ReadPixelsBgra();
    const double drawMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    if (glGetError() != GL_NO_ERROR) std::fprintf(stderr, "GL 오류가 있었음\n");
    if (!WriteBmp(out, size, size, px)) {
        std::fprintf(stderr, "저장 실패: %s\n", out.c_str());
        return 1;
    }
    std::printf("저장: %s (%dpx, %s, 굽기 %.0fms, 그리기+읽기 %.0fms)\n", out.c_str(), size, egl.Renderer().c_str(),
                bakeMs, drawMs);
    return 0;
}
