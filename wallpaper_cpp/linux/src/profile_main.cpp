// 깃허브 프로필 GIF 의 프레임을 GLES 로 그림 (tools/make_profile.py 가 불러 씀)
//   blackhole_profile_frames --out frames.rgb [--width 840] [--height 300] [--fps 12] [--seconds 5]
//       [--lang Python:0.6,Kotlin:0.4] [--contrib 40] [--frames n]
// 결과: 프레임 n 장(기본 round(fps × seconds), 최소 2. --frames 로 정할 수 있음)의 RGB 바이트를 위에서 아래 순서로 이어 붙인 파일.
// 그림 구성은 make_profile.py 의 Python 판과 같음:
//   - 블랙홀 = int(세로 × 1.9) 짝수 px (원반 선이 화면 양옆까지 뻗게), 크기 비율 = contribution 크기 × 0.72
//   - 그림판 = max(가로, 블랙홀) × max(세로, 블랙홀) 에 가운데 두고 그린 뒤 가운데 가로 × 세로 를 자름
//   - 자전·식음·사건 효과 없음, 배경 빛 = 팔레트 평균색
//   - 이음매 없는 반복: t 의 모습과 t + 한 바퀴 의 모습을 t/한 바퀴 비율로 섞음
// GPU 가 없는 Actions 에서도 Mesa llvmpipe 로 돌고, Python 판보다 훨씬 빠름.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "egl_offscreen.h"
#include "gles/gles_renderer.h"
#include "physics/constants.h"
#include "scene/palette.h"

using namespace bh;

int main(int argc, char** argv) {
    std::string out, lang;
    int W = 840, H = 300, fps = 12, contrib = 0, frames = 0;
    double seconds = 5.0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--out") out = next();
        else if (a == "--width") W = std::atoi(next().c_str());
        else if (a == "--height") H = std::atoi(next().c_str());
        else if (a == "--fps") fps = std::atoi(next().c_str());
        else if (a == "--seconds") seconds = std::atof(next().c_str());
        else if (a == "--lang") lang = next();
        else if (a == "--contrib") contrib = std::atoi(next().c_str());
        else if (a == "--frames") frames = std::atoi(next().c_str());
        else {
            std::fprintf(stderr, "모르는 옵션: %s\n", a.c_str());
            return 2;
        }
    }
    if (out.empty() || W < 16 || H < 16 || W > 8192 || H > 8192 || fps < 1 || fps > 60 ||
        !std::isfinite(seconds) || seconds <= 0 || seconds > 60 || frames < 0 || frames > 3600) {
        std::fprintf(stderr, "--out <파일> 이 필요하고, 크기·fps·seconds 가 맞는 범위여야 함\n");
        return 2;
    }

    const int size = static_cast<int>(H * 1.9) / 2 * 2;
    const int cw = std::max(W, size), ch = std::max(H, size);
    const float scale = ContribToScale(contrib) * 0.72f;
    const Palette palette = MakePalette(ParseLangs(lang));

    EglOffscreen egl;
    std::string err;
    if (!egl.Init(cw, ch, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const auto t0 = std::chrono::steady_clock::now();
    const phys::HoleGeometry g = phys::BakeGeometry(size, scale, 0.0f);
    GlesRenderer r;
    if (!r.Init(cw, ch, {cw / 2, ch / 2, size}, {palette, 1.0f, scale, 0.0f}, g)) {
        std::fprintf(stderr, "렌더러: %s\n", r.error().c_str());
        return 1;
    }
    r.SetTint(PaletteAverage(palette));

    FILE* f = std::fopen(out.c_str(), "wb");
    if (!f) {
        std::fprintf(stderr, "열 수 없음: %s\n", out.c_str());
        return 1;
    }
    const int n = frames > 0 ? frames : std::max(2, static_cast<int>(std::lround(fps * seconds)));
    const int ox = (cw - W) / 2, oy = (ch - H) / 2;
    std::vector<unsigned char> rgb(static_cast<size_t>(W) * H * 3);
    bool ok = true;
    for (int i = 0; i < n && ok; ++i) {
        const double t = static_cast<double>(i) / n * seconds;
        r.Draw((t + seconds) * phys::SPIN_SPEED);
        const std::vector<uint32_t> a = r.ReadPixelsBgra();
        r.Draw(t * phys::SPIN_SPEED);
        const std::vector<uint32_t> b = r.ReadPixelsBgra();
        const double k = t / seconds;   // make_profile.py: (1 - k) × 한 바퀴 뒤 + k × 지금
        unsigned char* p = rgb.data();
        for (int y = 0; y < H; ++y) {
            const size_t row = static_cast<size_t>(y + oy) * cw + ox;
            for (int x = 0; x < W; ++x) {
                const uint32_t pa = a[row + x], pb = b[row + x];
                for (int sh : {16, 8, 0}) {   // BGRA → R, G, B
                    const double v = (1 - k) * ((pa >> sh) & 255) + k * ((pb >> sh) & 255);
                    *p++ = static_cast<unsigned char>(std::lround(v));
                }
            }
        }
        ok = std::fwrite(rgb.data(), 1, rgb.size(), f) == rgb.size();
    }
    ok = (std::fclose(f) == 0) && ok;
    if (!ok || glGetError() != GL_NO_ERROR) {
        std::fprintf(stderr, "프레임 쓰기 실패: %s\n", out.c_str());
        return 1;
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("프레임 %d 장 (%dx%d, 블랙홀 %dpx, %s, %.0fms)\n", n, W, H, size, egl.Renderer().c_str(), ms);
    return 0;
}
