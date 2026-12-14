// 깃허브 프로필 GIF 의 프레임을 GLES 로 그림 (tools/make_profile.py 가 불러 씀)
//   blackhole_profile_frames --out frames.rgb [--width 840] [--height 300] [--fps 12] [--seconds 5]
//       [--lang Python:0.6,Kotlin:0.4] [--contrib 40] [--frames n]
//       [--band [--band-height 84] [--calendar 파일 | --fake-calendar] [--streak N] [--idle H]]
// --band: 은하수 띠(잔디 1년치)를 넣은 판. 결과 높이 = 세로 + 띠 높이 (아래로 더 잘라 옴).
//   실제 은하수처럼 왼쪽 아래에서 오른쪽 위로 비스듬히 지나고, 배경 그림에 미리 더해 블랙홀 렌즈에 같이 휨
//   (--flat-band: 예전처럼 아래에 얇은 띠로)
//   --einstein: 띠가 블랙홀 바로 뒤를 지나게 옮기고, 렌즈를 블랙홀 정사각형만이 아니라 그림 전체에 입힘
//     → 띠가 그림자 둘레에 감기는 아인슈타인 고리와 고리 안쪽의 뒤집힌 상이 생김 (관찰자 거리 = LENS_A)
//   --calendar 파일: 첫 줄 시작 날짜(YYYY-MM-DD), 그다음 하루씩 contribution 수 (공백·줄바꿈으로 나눔)
//   스트릭 7일 이상이면 오늘 별 둘레를 위성이 돎 (한 바퀴 = 반복 길이라 이음매 없음)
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

#include <fstream>
#include <memory>

#include "egl_offscreen.h"
#include "github/github_calc.h"
#include "gles/gles_renderer.h"
#include "physics/blackhole_model.h"
#include "physics/constants.h"
#include "scene/background.h"
#include "scene/galaxy_band.h"
#include "scene/palette.h"

using namespace bh;

namespace {
// 그림 전체에 입히는 블랙홀 렌즈 (--einstein). 픽셀마다 충돌 변수 b 의 빛이 꺾인 각 α(b) 로 원래 하늘 자리를 찾음
//   원래 자리 = b − D·α (D: 관찰자 거리 = LENS_A, 슈바르츠실트 반지름 단위. 작은 각 근사. α 는 빛 궤도를 푼 표).
//   b − D·α = 0 인 곳이 아인슈타인 고리, 그 안쪽은 반대편 하늘이 뒤집혀 보임
class SkyLens {
public:
    SkyLens(double cx, double cy, double pxPerB, double D)
        : T_(phys::ComputePhotonTable()), cx_(cx), cy_(cy), pxPerB_(pxPerB), D_(D) {}

    // 그림 전체를 렌즈로 휜 하늘 (그림자 안은 검정, 하늘 밖은 거울처럼 접어 읽음)
    std::vector<uint32_t> Apply(const std::vector<uint32_t>& sky, int w, int h) const {
        auto fold = [](double v, int n) {
            const double p = 2.0 * n;
            v = std::fmod(v, p);
            if (v < 0) v += p;
            return v >= n ? p - v - 1 : v;
        };
        auto ch8 = [](uint32_t v, int sh) { return static_cast<double>((v >> sh) & 255u); };
        std::vector<uint32_t> out(sky.size(), 0xFF000000u);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                double k = 0;
                if (!SourceScale(x - cx_, y - cy_, k)) continue;   // 그림자 안 (블랙홀이 덮음)
                const double sx = fold(cx_ + (x - cx_) * k, w), sy = fold(cy_ + (y - cy_) * k, h);
                const int x0 = std::min(static_cast<int>(sx), w - 1), y0 = std::min(static_cast<int>(sy), h - 1);
                const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
                const double fx = sx - x0, fy = sy - y0;
                const uint32_t p00 = sky[static_cast<size_t>(y0) * w + x0], p10 = sky[static_cast<size_t>(y0) * w + x1];
                const uint32_t p01 = sky[static_cast<size_t>(y1) * w + x0], p11 = sky[static_cast<size_t>(y1) * w + x1];
                uint32_t v = 0xFF000000u;
                for (int sh : {16, 8, 0}) {
                    const double c = (ch8(p00, sh) * (1 - fx) + ch8(p10, sh) * fx) * (1 - fy) +
                                     (ch8(p01, sh) * (1 - fx) + ch8(p11, sh) * fx) * fy;
                    v |= static_cast<uint32_t>(std::lround(c)) << sh;
                }
                out[static_cast<size_t>(y) * w + x] = v;
            }
        }
        return out;
    }

    // 하늘의 한 점(중심에서 dx, dy px)이 보이는 자리 중 밝은 쪽(고리 바깥, 같은 방향) — 위성 같은 움직이는 빛용
    void Image(double& dx, double& dy) const {
        const double beta = std::hypot(dx, dy) / pxPerB_;
        if (beta < 1e-9) return;
        double lo = phys::B_CRIT * 1.001, hi = beta + D_ + 4;   // b − D·α(b) 는 고리 바깥에서 늘어남
        for (int i = 0; i < 60; ++i) {
            const double mid = 0.5 * (lo + hi);
            double a = 0;
            if (!Defl(mid, a) || mid - D_ * a < beta) lo = mid;
            else hi = mid;
        }
        const double k = hi / beta;
        dx *= k;
        dy *= k;
    }

private:
    bool Defl(double b, double& a) const {
        if (b >= T_.bgrid.back()) {   // 표보다 멀면 약한 렌즈
            a = 2.0 / b;
            return true;
        }
        const size_t j = std::upper_bound(T_.bgrid.begin(), T_.bgrid.end(), b) - T_.bgrid.begin();
        if (j == 0 || std::isnan(T_.defl[j - 1]) || std::isnan(T_.defl[j])) return false;   // 빨려 들어감
        const double t = (b - T_.bgrid[j - 1]) / (T_.bgrid[j] - T_.bgrid[j - 1]);
        a = T_.defl[j - 1] + (T_.defl[j] - T_.defl[j - 1]) * t;
        return true;
    }
    // 보이는 자리(중심에서 dx, dy px) → 원래 하늘 자리 = 중심 + (dx, dy) × k
    bool SourceScale(double dx, double dy, double& k) const {
        const double rr = std::hypot(dx, dy), b = rr / pxPerB_;
        double a = 0;
        if (rr < 1e-6 || !Defl(b, a)) return false;
        k = (b - D_ * a) / b;
        return true;
    }

    phys::PhotonTable T_;
    double cx_, cy_, pxPerB_, D_;
};
}  // namespace

namespace {

// 은하수 띠 달력 파일 읽기 (첫 줄 날짜, 그다음 수). 실패하면 false
bool ReadCalendar(const std::string& path, GithubState& s) {
    std::ifstream in(path);
    std::string date;
    if (!(in >> date)) return false;
    const auto start = IsoToDay(date);
    if (!start) return false;
    s.calendarStart = *start;
    s.calendar.clear();
    for (int c; in >> c && s.calendar.size() < 400;) s.calendar.push_back(std::max(c, 0));
    return !s.calendar.empty();
}

// 빛 점 하나를 RGB 프레임에 더함 (px 단위)
void AddSplat(std::vector<float>& acc, int w, int h, float x, float y, float sigma, float amp, const float* c) {
    const int x0 = std::max(0, static_cast<int>(x - 3 * sigma)), x1 = std::min(w - 1, static_cast<int>(x + 3 * sigma) + 1);
    const int y0 = std::max(0, static_cast<int>(y - 3 * sigma)), y1 = std::min(h - 1, static_cast<int>(y + 3 * sigma) + 1);
    const float k = 1 / (2 * sigma * sigma);
    for (int py = y0; py <= y1; ++py) {
        for (int px = x0; px <= x1; ++px) {
            const float g = amp * std::exp(-((px - x) * (px - x) + (py - y) * (py - y)) * k);
            float* p = &acc[(static_cast<size_t>(py) * w + px) * 3];
            p[0] += g * c[0];
            p[1] += g * c[1];
            p[2] += g * c[2];
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::string out, lang, calendarPath;
    int W = 840, H = 300, fps = 12, contrib = 0, frames = 0, bandH = 84, streak = 0;
    double seconds = 5.0, idle = 0;
    bool band = false, fakeCalendar = false, flatBand = false, einstein = false;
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
        else if (a == "--band") band = true;
        else if (a == "--band-height") bandH = std::atoi(next().c_str());
        else if (a == "--flat-band") flatBand = true;
        else if (a == "--einstein") einstein = true;
        else if (a == "--calendar") calendarPath = next();
        else if (a == "--fake-calendar") fakeCalendar = true;
        else if (a == "--streak") streak = std::atoi(next().c_str());
        else if (a == "--idle") idle = std::atof(next().c_str());
        else {
            std::fprintf(stderr, "모르는 옵션: %s\n", a.c_str());
            return 2;
        }
    }
    if (out.empty() || W < 16 || H < 16 || W > 8192 || H > 8192 || fps < 1 || fps > 60 ||
        !std::isfinite(seconds) || seconds <= 0 || seconds > 60 || frames < 0 || frames > 3600 ||
        (band && (bandH < 16 || bandH > 1024)) || !std::isfinite(idle)) {
        std::fprintf(stderr, "--out <파일> 이 필요하고, 크기·fps·seconds 가 맞는 범위여야 함\n");
        return 2;
    }

    // 은하수 띠: 블랙홀 그림 아래로 띠 높이만큼 더 잘라 오고(우주 배경이 이어짐), 거기에 띠를 더함
    GithubState gs;
    if (band) {
        if (!calendarPath.empty() && !ReadCalendar(calendarPath, gs)) {
            std::fprintf(stderr, "달력 파일을 읽지 못함: %s\n", calendarPath.c_str());
            return 1;
        }
        if (gs.calendar.empty()) {
            if (!fakeCalendar) {
                std::fprintf(stderr, "--band 에는 --calendar 나 --fake-calendar 가 필요함\n");
                return 2;
            }
            const int td = LocalToday(), start = td - ((td + 4) % 7) - 52 * 7;
            gs.calendarStart = start;
            gs.calendar = DemoCalendar(td - start + 1, 7);
        }
        gs.streak = std::max(streak, 0);
        gs.idleH = static_cast<float>(std::max(idle, 0.0));
        gs.langs = ParseLangs(lang);
    }
    einstein = einstein && band && !flatBand;   // 비스듬한 띠 판에서만
    const int outH = band ? H + bandH : H;
    const int size = static_cast<int>(H * 1.9) / 2 * 2;
    const int cw = std::max(W, size), ch = std::max({H, size, band ? H + 2 * bandH : 0});
    const float scale = ContribToScale(contrib) * 0.72f;
    const Palette palette = MakePalette(ParseLangs(lang));

    EglOffscreen egl;
    std::string err;
    if (!egl.Init(cw, ch, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const auto t0 = std::chrono::steady_clock::now();
    phys::HoleGeometry g = phys::BakeGeometry(size, scale, 0.0f);
    if (einstein) {   // 렌즈는 배경 그림에 미리 입히므로 블랙홀 정사각형은 그대로 비춤
        for (int yy = 0; yy < size; ++yy)
            for (int xx = 0; xx < size; ++xx) {
                g.lensX[static_cast<size_t>(yy) * size + xx] = static_cast<float>(xx);
                g.lensY[static_cast<size_t>(yy) * size + xx] = static_cast<float>(yy);
            }
    }
    GlesRenderer r;
    if (!r.Init(cw, ch, {cw / 2, ch / 2, size}, {palette, 1.0f, scale, 0.0f}, g)) {
        std::fprintf(stderr, "렌더러: %s\n", r.error().c_str());
        return 1;
    }
    r.SetTint(PaletteAverage(palette));
    const int ox = (cw - W) / 2, oy = (ch - H) / 2;   // 블랙홀은 위쪽 세로 H 의 가운데 그대로
    const double hc = (size - 1) / 2.0;
    const double hx = cw / 2 - size / 2 + hc, hy = ch / 2 - size / 2 + hc;   // 블랙홀 중심 (그림판 px)
    // 충돌 변수 1 이 몇 px 인지 (BakeGeometry 와 같은 눈금)
    std::unique_ptr<SkyLens> lens;
    if (einstein) lens = std::make_unique<SkyLens>(hx, hy, hc * scale * (phys::HORIZON / phys::B_CRIT), phys::LENS_A);
    BandLayout diag{};   // 비스듬한 띠 (결과 그림 좌표)
    if (band && !flatBand) {
        // 그림이 낮고 넓어서 배경화면(모니터 높이 22%)보다 두껍게: 결과 높이의 약 31%
        diag = MakeBandLayout(0, W, static_cast<int>(outH * 1.4f), outH, true);
        if (einstein) {   // 띠 가운데 줄이 블랙홀 중심(W/2, H/2)을 지나게 두께 방향으로 옮김
            const float ux = std::cos(diag.angle), uy = std::sin(diag.angle), nx = -uy, ny = ux;
            const float mx = diag.x + nx * diag.h * 0.5f, my = diag.y + ny * diag.h * 0.5f;   // 가운데 줄 위 한 점
            const float off = (W / 2.0f - mx) * nx + (H / 2.0f - my) * ny;
            diag.x = static_cast<int>(std::lround(diag.x + nx * off));
            diag.y = static_cast<int>(std::lround(diag.y + ny * off));
        }
        std::vector<uint32_t> local(static_cast<size_t>(diag.w) * diag.h);
        BandLook ml = MakeBandLook(gs, true);
        PaintBand(ml, diag.w, diag.h, local.data(), static_cast<size_t>(diag.w));
        BandLayout onCanvas = diag;
        onCanvas.x += ox;
        onCanvas.y += oy;
        std::vector<uint32_t> add(static_cast<size_t>(cw) * ch, 0xFF000000u);
        StampBand(onCanvas, local.data(), cw, ch, add.data());
        if (einstein) {
            const HoleSpot spot{cw / 2.0f, ch / 2.0f, size / 2.0f * static_cast<float>(phys::HORIZON)};
            std::vector<uint32_t> sky = MakeSpaceBackground(cw, ch, {spot});   // CreateBackground 와 같은 하늘
            for (size_t i = 0; i < sky.size(); ++i) {
                uint32_t v = 0xFF000000u;
                for (int sh : {16, 8, 0})
                    v |= std::min(255u, ((sky[i] >> sh) & 255u) + ((add[i] >> sh) & 255u)) << sh;
                sky[i] = v;
            }
            if (!r.SetBackground(lens->Apply(sky, cw, ch))) {
                std::fprintf(stderr, "렌즈 입힌 배경을 올리지 못함\n");
                return 1;
            }
        } else if (!r.AddToBackground(add)) {
            std::fprintf(stderr, "은하수 띠를 배경에 더하지 못함\n");
            return 1;
        }
    }

    FILE* f = std::fopen(out.c_str(), "wb");
    if (!f) {
        std::fprintf(stderr, "열 수 없음: %s\n", out.c_str());
        return 1;
    }
    const int n = frames > 0 ? frames : std::max(2, static_cast<int>(std::lround(fps * seconds)));
    std::vector<unsigned char> rgb(static_cast<size_t>(W) * outH * 3);
    std::vector<uint32_t> bandPx;   // 멈춰 있는 띠 (BGRA, 더할 빛)
    BandEffects bandFx;
    BandLook look;
    float todayX = 0, todayY = 0;
    std::vector<FxSplat> splats;
    std::vector<float> acc;
    if (band && !flatBand) {   // 멈춰 있는 띠는 배경에 이미 있음. 위성만 프레임마다 더함
        look = MakeBandLook(gs, true);
        float aspect = 1;
        BandFxFrame(diag, look, aspect, todayX, todayY);
        bandFx.SetSatellite(gs.streak >= 7);
        bandFx.SetSatellitePeriod(seconds);
        acc.resize(static_cast<size_t>(W) * outH * 3);
    } else if (band) {
        look = MakeBandLook(gs);
        bandPx.resize(static_cast<size_t>(W) * bandH);
        PaintBand(look, W, bandH, bandPx.data(), static_cast<size_t>(W));
        float u = 1, v = 0.5f;
        BandTodayPos(look, u, v);
        todayX = u * W / bandH;
        todayY = v;
        bandFx.SetSatellite(gs.streak >= 7);
        bandFx.SetSatellitePeriod(seconds);
        acc.resize(static_cast<size_t>(W) * bandH * 3);
    }
    bool ok = true;
    for (int i = 0; i < n && ok; ++i) {
        const double t = static_cast<double>(i) / n * seconds;
        r.Draw((t + seconds) * phys::SPIN_SPEED);
        const std::vector<uint32_t> a = r.ReadPixelsBgra();
        r.Draw(t * phys::SPIN_SPEED);
        const std::vector<uint32_t> b = r.ReadPixelsBgra();
        const double k = t / seconds;   // make_profile.py: (1 - k) × 한 바퀴 뒤 + k × 지금
        unsigned char* p = rgb.data();
        if (band && !flatBand) {   // 위성: 띠 자기 좌표 → 결과 그림 좌표
            std::fill(acc.begin(), acc.end(), 0.0f);
            const float unit = static_cast<float>(diag.FxUnit()), c = std::cos(diag.angle), sn = std::sin(diag.angle);
            bandFx.Build(t, static_cast<float>(diag.w) / unit, todayX, todayY, palette, splats);
            for (const FxSplat& s : splats) {
                const float col[3] = {s.r, s.g, s.b}, lx = s.x * unit, ly = s.y * unit;
                double px = diag.x + lx * c - ly * sn, py = diag.y + lx * sn + ly * c;
                if (lens) {   // 하늘이 휜 만큼 위성도 옮김 (고리 바깥 밝은 상)
                    double dx = px + ox - hx, dy = py + oy - hy;
                    lens->Image(dx, dy);
                    px = hx + dx - ox;
                    py = hy + dy - oy;
                }
                AddSplat(acc, W, outH, static_cast<float>(px), static_cast<float>(py), std::max(s.sigma * unit, 0.5f),
                         s.amp, col);
            }
        } else if (band) {   // 띠 = 멈춰 있는 그림 + 위성 (블랙홀처럼 섞지 않아도 한 바퀴 = 반복 길이라 이어짐)
            for (size_t j = 0; j < bandPx.size(); ++j) {
                const uint32_t v = bandPx[j];
                acc[j * 3 + 0] = ((v >> 16) & 255) / 255.0f;
                acc[j * 3 + 1] = ((v >> 8) & 255) / 255.0f;
                acc[j * 3 + 2] = (v & 255) / 255.0f;
            }
            bandFx.Build(t, static_cast<float>(W) / bandH, todayX, todayY, palette, splats);
            for (const FxSplat& s : splats) {
                const float c[3] = {s.r, s.g, s.b};
                AddSplat(acc, W, bandH, s.x * bandH, s.y * bandH, std::max(s.sigma * bandH, 0.5f), s.amp, c);
            }
        }
        for (int y = 0; y < outH; ++y) {
            const size_t row = static_cast<size_t>(y + oy) * cw + ox;
            for (int x = 0; x < W; ++x) {
                const uint32_t pa = a[row + x], pb = b[row + x];
                const float* add = !band ? nullptr
                                   : !flatBand ? &acc[(static_cast<size_t>(y) * W + x) * 3]
                                   : y >= H    ? &acc[(static_cast<size_t>(y - H) * W + x) * 3]
                                               : nullptr;
                int ci = 0;
                for (int sh : {16, 8, 0}) {   // BGRA → R, G, B
                    double v = (1 - k) * ((pa >> sh) & 255) + k * ((pb >> sh) & 255);
                    if (add) v += add[ci] * 255.0;
                    ++ci;
                    *p++ = static_cast<unsigned char>(std::lround(std::min(v, 255.0)));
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
    std::printf("프레임 %d 장 (%dx%d, 블랙홀 %dpx%s, %s, %.0fms)\n", n, W, outH, size,
                band ? (", 은하수 띠 " + std::to_string(look.calendar.size()) + "일").c_str() : "", egl.Renderer().c_str(), ms);
    return 0;
}
