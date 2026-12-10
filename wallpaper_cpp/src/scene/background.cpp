#include "scene/background.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace bh {
namespace {
constexpr float kStarDensity = 1.0f / 700;   // 픽셀당 별 개수
constexpr int kNebulaCell = 24;              // 성운 얼룩 저해상도 칸 크기 (px)

inline uint8_t ToByte(float v) {
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}
}  // namespace

std::vector<uint32_t> MakeSpaceBackground(int w, int h, const std::vector<HoleSpot>& holes) {
    const size_t n = static_cast<size_t>(w) * h;
    std::vector<float> rgb(n * 3);   // 계산은 float 로 하고 마지막에 8비트로
    const float maxWh = static_cast<float>(std::max(w, h));
    const HoleSpot main = holes.empty() ? HoleSpot{w / 2.0f, h / 2.0f, h * 0.1f} : holes[0];

    // 희미한 성운 얼룩: 저해상도 노이즈를 몇 번 흐린 뒤 부드럽게 키워서 씀
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> uni(0.0f, 1.0f);
    const int lw = w / kNebulaCell + 2, lh = h / kNebulaCell + 2;
    std::vector<float> neb(static_cast<size_t>(lw) * lh);
    for (auto& v : neb) v = uni(rng);
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<float> t(neb.size());
        for (int y = 0; y < lh; ++y) {
            for (int x = 0; x < lw; ++x) {
                auto at = [&](int yy, int xx) { return neb[((yy + lh) % lh) * lw + (xx + lw) % lw]; };
                t[y * lw + x] = (at(y, x) + at(y - 1, x) + at(y + 1, x) + at(y, x - 1) + at(y, x + 1)) / 5;
            }
        }
        neb.swap(t);
    }

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float d = std::hypot(x - main.cx, y - main.cy) / maxWh;
            float r = 0.022f - 0.01f * d, g = 0.025f - 0.012f * d, b = 0.045f - 0.02f * d;   // 아주 어두운 남색

            // 성운 (칸 사이를 선형 보간)
            const float fx = static_cast<float>(x) / kNebulaCell, fy = static_cast<float>(y) / kNebulaCell;
            const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
            const float ax = fx - ix, ay = fy - iy;
            const float nv = (neb[iy * lw + ix] * (1 - ax) + neb[iy * lw + ix + 1] * ax) * (1 - ay) +
                             (neb[(iy + 1) * lw + ix] * (1 - ax) + neb[(iy + 1) * lw + ix + 1] * ax) * ay;
            const float nb = std::clamp((nv - 0.5f) * 3, 0.0f, 1.0f) * 0.05f;
            b += nb * 0.9f;
            r += nb * 0.6f;

            float* px = &rgb[(static_cast<size_t>(y) * w + x) * 3];
            px[0] = r;
            px[1] = g;
            px[2] = b;
        }
    }

    // 별: 밝은 별은 살짝 번지게
    const Rgb starTints[3] = {{1.0f, 1.0f, 1.0f}, {1.0f, 0.85f, 0.7f}, {0.75f, 0.85f, 1.0f}};
    const size_t stars = static_cast<size_t>(n * kStarDensity);
    std::uniform_int_distribution<int> rx(0, w - 1), ry(0, h - 1), rt(0, 2);
    auto add = [&](int x, int y, const Rgb& c, float br) {
        x = std::clamp(x, 0, w - 1);
        y = std::clamp(y, 0, h - 1);
        float* px = &rgb[(static_cast<size_t>(y) * w + x) * 3];
        for (int k = 0; k < 3; ++k) px[k] += br * c[k];
    };
    for (size_t i = 0; i < stars; ++i) {
        const int x = rx(rng), y = ry(rng);
        const float br = std::pow(uni(rng), 4.0f) * 0.9f + 0.08f;
        const Rgb& c = starTints[rt(rng)];
        add(x, y, c, br);
        if (br > 0.6f) {
            add(x + 1, y, c, br * 0.3f);
            add(x - 1, y, c, br * 0.3f);
            add(x, y + 1, c, br * 0.3f);
            add(x, y - 1, c, br * 0.3f);
        }
    }

    std::vector<uint32_t> out(n);
    for (size_t i = 0; i < n; ++i) {
        const float* px = &rgb[i * 3];
        out[i] = 0xFF000000u | (ToByte(px[0]) << 16) | (ToByte(px[1]) << 8) | ToByte(px[2]);   // BGRA
    }
    return out;
}

}  // namespace bh
