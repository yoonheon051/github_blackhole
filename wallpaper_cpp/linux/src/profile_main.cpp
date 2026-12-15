// 깃허브 프로필(README)용 움직이는 블랙홀 GIF·WebP 만들기 (Actions 의 profile.yml 이 6시간마다 돌림)
//   blackhole_profile [--login 아이디] [--lang Python:3,Kotlin:1] [--contrib 40]
//                     [--out dist/blackhole.gif] [--galaxy-out dist/blackhole_galaxy.gif]
//                     [--width 840] [--height 300] [--fps 12] [--seconds 5] [--band-height 84] [--no-einstein] [--webp-scale 2]
// - 깃허브 조회: --login 이 없으면 gh 로그인한 본인(비공개 포함), 있으면 그 사용자의 공개 정보.
//   --lang / --contrib 로 정한 값은 조회하지 않음 (--contrib 를 정하면 잔디도 조회하지 않고 가짜 잔디로)
// - 색: 최근 7일 동안 contribution 을 남긴 저장소들의 언어 비중, 크기: 최근 7일 contribution 수
// - 강착원반이 도는 모습을 이음매 없이 반복: t 의 모습과 t + 한 바퀴 의 모습을 t/한 바퀴 비율로 섞음
// - 같은 이름의 움직이는 WebP 도 저장 (blackhole.gif → blackhole.webp). GIF 는 256색이라 원반의 부드러운 빛이
//   층져 보이는데, WebP 는 색 제한이 없어 매끈함. 기본으로 2배(1680×600)로 그려 WebP 는 그대로, GIF 는 반으로 줄임
// - --galaxy-out: 은하수 띠(잔디 1년치)를 넣은 판도. 결과 높이 = 세로 + 띠 높이 (아래로 더 잘라 옴).
//   실제 은하수처럼 왼쪽 아래에서 오른쪽 위로 비스듬히 지나고, 배경 그림에 미리 더해 블랙홀 렌즈에 같이 휨.
//   기본(아인슈타인 고리): 띠가 블랙홀 바로 뒤를 지나고 렌즈를 그림 전체에 입힘
//     → 띠가 그림자 둘레에 감기는 고리와 고리 안쪽의 뒤집힌 상이 생김 (관찰자 거리 = LENS_A)
//   --no-einstein: 렌즈는 블랙홀 정사각형 안에만, 띠는 비켜 지나감
//   스트릭 7일 이상이면 오늘 별 둘레를 위성이 돎 (한 바퀴 = 반복 길이라 이음매 없음)
// - --out 과 같은 폴더에 현재 값(status.json)도 저장 (리눅스 배경화면이 gh 없을 때 output 브랜치에서 읽음)
// - 조회·그리기·인코딩이 하나라도 실패하면 아무 파일도 쓰지 않고 1 로 끝남 (Actions 가 올리지 않아 지난 그림이 남음)
// 그림 구성:
//   - 블랙홀 = int(세로 × 1.9) 짝수 px (원반 선이 화면 양옆까지 뻗게), 크기 비율 = contribution 크기 × 0.72
//   - 그림판 = max(가로, 블랙홀) × max(세로, 블랙홀) 에 가운데 두고 그린 뒤 가운데 가로 × 세로 를 자름
//   - 자전·식음·사건 효과 없음, 배경 빛 = 팔레트 평균색
// GPU 가 없는 Actions 에서도 Mesa llvmpipe 로 돎 (EGL_PLATFORM 이 없으면 surfaceless 로).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "anim_encode.h"
#include "egl_offscreen.h"
#include "github_values.h"
#include "github/github_calc.h"
#include "gles/gles_renderer.h"
#include "physics/blackhole_model.h"
#include "physics/constants.h"
#include "physics/sky_lens.h"
#include "scene/background.h"
#include "scene/galaxy_band.h"
#include "scene/palette.h"

using namespace bh;

namespace {
// 그림 전체에 입히는 블랙홀 렌즈 (--einstein). 계산은 phys::SkyLens, 여기서는 그림판 px 로 옮김
class SkyLens {
public:
    SkyLens(double cx, double cy, double pxPerB) : cx_(cx), cy_(cy), pxPerB_(pxPerB) {}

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
                const double rr = std::hypot(x - cx_, y - cy_);
                double k = 0;
                if (rr < 1e-6 || !lens_.SourceRatio(rr / pxPerB_, k)) continue;   // 그림자 안 (블랙홀이 덮음)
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

    // 하늘의 한 점(중심에서 dx, dy px)이 보이는 자리 (고리 바깥 밝은 상) — 위성 같은 움직이는 빛용
    void Image(double& dx, double& dy) const {
        const double beta = std::hypot(dx, dy) / pxPerB_;
        if (beta < 1e-9) return;
        const double k = lens_.ImageB(beta) / beta;
        dx *= k;
        dy *= k;
    }

private:
    phys::SkyLens lens_;
    double cx_, cy_, pxPerB_;
};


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

// JSON 숫자: digits 자리에서 반올림 (0.850 → 0.85)
std::string Num(double v, int digits) {
    const double k = std::pow(10.0, digits);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.12g", std::round(v * k) / k);
    return buf;
}

// 깃허브 값 → status.json 내용 (output 브랜치에 같이 올라감)
//   streak·idle_h·today 는 잔디에서 (--contrib 로 정하면 빠짐. 읽는 쪽은 없는 값을 기본값으로 씀)
std::string StatusJson(const lnx::ProfileValues& v) {
    std::string js = "{\"languages\": {";
    for (size_t i = 0; i < v.langs.size(); ++i) {
        js += (i ? ", " : "") + JsonQuote(v.langs[i].first) + ": " + Num(v.langs[i].second, 3);
    }
    js += "}, \"languages_text\": " + JsonQuote(v.langs.empty() ? "" : DescribeLangs(v.langs)) +
          ", \"contributions_7d\": " + std::to_string(v.contrib) + ", \"scale\": " + Num(ContribToScale(v.contrib), 3) +
          ", \"updated_at\": " + JsonQuote(IsoUtc(UnixNow()));
    if (!v.calendar.empty()) {
        js += ", \"streak\": " + std::to_string(v.streak) + ", \"idle_h\": " + Num(v.idleH, 2) +
              ", \"today\": " + std::to_string(v.calendar.back().count) +
              ", \"date\": " + JsonQuote(DayToIso(v.calendar.back().day));
    }
    return js + "}\n";
}

// 언어 비중 → --lang 모양 글 (유효 숫자 6자리)
std::string LangText(const LangShares& langs) {
    std::string s;
    for (const auto& [name, w] : langs) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), ":%.6g", static_cast<double>(w));
        s += (s.empty() ? "" : ",") + name + buf;
    }
    return s;
}

// 한 판 그리기 설정
struct Variant {
    int W = 840, H = 300, fps = 12, n = 60;
    double seconds = 5;
    std::string lang;
    int contrib = 0;
    bool band = false, einstein = true;
    int bandH = 84;
    GithubState gs;   // band: 잔디·스트릭·쉰 시간
};

// GLES 로 프레임 n 장을 그림 (RGB, 결과 높이 = 세로 (+ 띠 높이))
bool RenderFrames(const Variant& vr, RgbFrames& out, std::string& err) {
    const int W = vr.W, H = vr.H, bandH = vr.bandH;
    const bool band = vr.band, einstein = vr.band && vr.einstein;
    const double seconds = vr.seconds;
    const int outH = band ? H + bandH : H;
    const int size = static_cast<int>(H * 1.9) / 2 * 2;
    const int cw = std::max(W, size), ch = std::max({H, size, band ? H + 2 * bandH : 0});
    const float scale = ContribToScale(vr.contrib) * 0.72f;
    const Palette palette = MakePalette(ParseLangs(vr.lang));

    EglOffscreen egl;   // 판마다 그림판 크기가 달라서 따로
    if (!egl.Init(cw, ch, err)) return false;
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
        err = "렌더러: " + r.error();
        return false;
    }
    r.SetTint(PaletteAverage(palette));
    const int ox = (cw - W) / 2, oy = (ch - H) / 2;   // 블랙홀은 위쪽 세로 H 의 가운데 그대로
    const double hc = (size - 1) / 2.0;
    const double hx = cw / 2 - size / 2 + hc, hy = ch / 2 - size / 2 + hc;   // 블랙홀 중심 (그림판 px)
    // 충돌 변수 1 이 몇 px 인지 (BakeGeometry 와 같은 눈금)
    std::unique_ptr<SkyLens> lens;
    if (einstein) lens = std::make_unique<SkyLens>(hx, hy, hc * scale * (phys::HORIZON / phys::B_CRIT));
    BandLayout diag{};   // 비스듬한 띠 (결과 그림 좌표)
    BandLook look;
    if (band) {
        look = MakeBandLook(vr.gs, true);
        // 그림이 낮고 넓어서 배경화면(모니터 높이 22%)보다 두껍게: 결과 높이의 약 31%
        diag = MakeBandLayout(0, W, static_cast<int>(outH * 1.4f), outH, true);
        if (einstein) BandThrough(diag, W / 2.0f, H / 2.0f);   // 띠 가운데 줄이 블랙홀 중심을 지나게
        std::vector<uint32_t> local(static_cast<size_t>(diag.w) * diag.h);
        PaintBand(look, diag.w, diag.h, local.data(), static_cast<size_t>(diag.w));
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
                err = "렌즈 입힌 배경을 올리지 못함";
                return false;
            }
        } else if (!r.AddToBackground(add)) {
            err = "은하수 띠를 배경에 더하지 못함";
            return false;
        }
    }

    // 멈춰 있는 띠는 배경에 이미 있음. 위성만 프레임마다 더함
    BandEffects bandFx;
    float todayX = 0, todayY = 0;
    std::vector<FxSplat> splats;
    std::vector<float> acc;
    if (band) {
        float aspect = 1;
        BandFxFrame(diag, look, aspect, todayX, todayY);
        bandFx.SetSatellite(vr.gs.streak >= 7);
        bandFx.SetSatellitePeriod(seconds);
        acc.resize(static_cast<size_t>(W) * outH * 3);
    }
    out.w = W;
    out.h = outH;
    out.frames.clear();
    const int n = vr.n;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / n * seconds;
        r.Draw((t + seconds) * phys::SPIN_SPEED);
        const std::vector<uint32_t> a = r.ReadPixelsBgra();
        r.Draw(t * phys::SPIN_SPEED);
        const std::vector<uint32_t> b = r.ReadPixelsBgra();
        const double k = t / seconds;   // (1 - k) × 한 바퀴 뒤 + k × 지금
        if (band) {   // 위성: 띠 자기 좌표 → 결과 그림 좌표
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
        }
        std::vector<uint8_t> rgb(static_cast<size_t>(W) * outH * 3);
        uint8_t* p = rgb.data();
        for (int y = 0; y < outH; ++y) {
            const size_t row = static_cast<size_t>(y + oy) * cw + ox;
            for (int x = 0; x < W; ++x) {
                const uint32_t pa = a[row + x], pb = b[row + x];
                const float* add = band ? &acc[(static_cast<size_t>(y) * W + x) * 3] : nullptr;
                int ci = 0;
                for (int sh : {16, 8, 0}) {   // BGRA → R, G, B
                    double v = (1 - k) * ((pa >> sh) & 255) + k * ((pb >> sh) & 255);
                    if (add) v += add[ci] * 255.0;
                    ++ci;
                    *p++ = static_cast<uint8_t>(std::lround(std::min(v, 255.0)));
                }
            }
        }
        out.frames.push_back(std::move(rgb));
    }
    if (glGetError() != GL_NO_ERROR) {
        err = "GLES 오류";
        return false;
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("프레임 %d 장 (%dx%d, 블랙홀 %dpx%s, %s, %.0fms)\n", n, W, outH, size,
                band ? (", 은하수 띠 " + std::to_string(look.calendar.size()) + "일").c_str() : "", egl.Renderer().c_str(), ms);
    return true;
}

// 쓸 파일 하나 (다 만든 뒤에 한꺼번에 씀)
struct OutFile {
    std::string path;
    std::vector<uint8_t> bytes;
    std::string note;
};

// 프레임 → GIF (1/ss 로 줄여서) + 같은 이름의 WebP (그대로)
bool Encode(const RgbFrames& big, const std::string& gifPath, int fps, int ss, std::vector<OutFile>& files,
            std::string& err) {
    const RgbFrames small = Downscale(big, ss);
    const size_t n = big.frames.size();
    files.push_back({gifPath, EncodeGif(small, fps), std::to_string(n) + " 프레임"});
    OutFile wp{std::filesystem::path(gifPath).replace_extension(".webp").string(), {},
               std::to_string(n) + " 프레임, " + std::to_string(big.w) + "x" + std::to_string(big.h)};
    if (!EncodeWebp(big, fps, wp.bytes, err)) return false;
    files.push_back(std::move(wp));
    return true;
}

bool WriteAll(const std::vector<OutFile>& files) {
    for (const OutFile& f : files) {
        std::error_code ec;
        const auto dir = std::filesystem::absolute(f.path).parent_path();
        std::filesystem::create_directories(dir, ec);
        std::ofstream o(f.path, std::ios::binary | std::ios::trunc);
        if (!o.write(reinterpret_cast<const char*>(f.bytes.data()), static_cast<std::streamsize>(f.bytes.size())) ||
            !(o.flush())) {
            std::fprintf(stderr, "쓰지 못함: %s\n", f.path.c_str());
            return false;
        }
        if (!f.note.empty()) std::printf("저장: %s (%.2f MB, %s)\n", f.path.c_str(), f.bytes.size() / 1e6, f.note.c_str());
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    std::string out = "dist/blackhole.gif", galaxyOut, login;
    std::optional<std::string> lang;
    std::optional<int> contrib;
    int W = 840, H = 300, fps = 12, bandH = 84, ss = 2;
    double seconds = 5.0;
    bool einstein = true;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--out") out = next();
        else if (a == "--galaxy-out") galaxyOut = next();
        else if (a == "--login") login = next();
        else if (a == "--lang") lang = next();
        else if (a == "--contrib") contrib = std::atoi(next().c_str());
        else if (a == "--width") W = std::atoi(next().c_str());
        else if (a == "--height") H = std::atoi(next().c_str());
        else if (a == "--fps") fps = std::atoi(next().c_str());
        else if (a == "--seconds") seconds = std::atof(next().c_str());
        else if (a == "--band-height") bandH = std::atoi(next().c_str());
        else if (a == "--einstein") einstein = true;
        else if (a == "--no-einstein") einstein = false;
        else if (a == "--webp-scale") ss = std::atoi(next().c_str());
        else {
            std::fprintf(stderr, "모르는 옵션: %s\n", a.c_str());
            return 2;
        }
    }
    if (out.empty() || W < 16 || H < 16 || W > 4096 || H > 4096 || fps < 1 || fps > 60 || !std::isfinite(seconds) ||
        seconds <= 0 || seconds > 60 || bandH < 8 || bandH > 512 || (ss != 1 && ss != 2)) {
        std::fprintf(stderr, "크기·fps·seconds·--webp-scale(1 또는 2) 가 맞는 범위여야 함\n");
        return 2;
    }
    setenv("EGL_PLATFORM", "surfaceless", 0);   // 화면 없는 곳(Actions)에서도 Mesa 로 돌게

    // 1) 깃허브 조회 (그리기 전에 전부)
    lnx::ProfileFixed fixed;
    fixed.lang = lang;
    fixed.contrib = contrib;
    lnx::ProfileValues v;
    std::string err;
    if (!lnx::FetchProfileValues(login, fixed, v, err)) {
        std::fprintf(stderr, "깃허브 확인 실패, 아무것도 만들지 않음: %s\n", err.c_str());
        return 1;
    }
    std::printf("언어: %s  최근 %d일 contribution: %d  크기: %.2f", DescribeLangs(v.langs).c_str(), phys::CONTRIB_DAYS,
                v.contrib, ContribToScale(v.contrib));
    if (!v.calendar.empty()) std::printf("  스트릭: %d일  쉰 시간: %.1fh", v.streak, v.idleH);
    std::printf("\n");

    // 2) 두 판을 모두 그리고 인코딩한 뒤에 저장 (하나라도 실패하면 아무 파일도 쓰지 않음)
    Variant vr;
    vr.W = W * ss;
    vr.H = H * ss;
    vr.fps = fps;
    vr.seconds = seconds;
    vr.n = std::max(2, static_cast<int>(std::lround(fps * seconds)));
    vr.lang = lang ? *lang : LangText(v.langs);
    vr.contrib = v.contrib;
    std::vector<OutFile> files;
    {
        RgbFrames frames;
        if (!RenderFrames(vr, frames, err) || !Encode(frames, out, fps, ss, files, err)) {
            std::fprintf(stderr, "%s\n", err.c_str());
            return 1;
        }
    }
    if (!galaxyOut.empty()) {
        vr.band = true;
        vr.bandH = bandH * ss;
        vr.einstein = einstein;
        GithubState& gs = vr.gs;
        if (!v.calendar.empty()) {   // 빈 날은 0 으로 (깃허브 잔디는 빈 날도 0 으로 줌)
            gs.calendarStart = v.calendar.front().day;
            for (const auto& dc : v.calendar) {
                while (gs.calendarStart + static_cast<int>(gs.calendar.size()) < dc.day) gs.calendar.push_back(0);
                gs.calendar.push_back(std::max(dc.count, 0));
            }
            if (gs.calendar.size() > 400) gs.calendar.resize(400);
        } else {   // --contrib 로 정함: 가짜 잔디 1년치 (일요일부터)
            const int td = LocalToday(), start = td - ((td + 4) % 7) - 52 * 7;
            gs.calendarStart = start;
            gs.calendar = DemoCalendar(td - start + 1, 7);
        }
        gs.streak = std::max(v.streak, 0);
        gs.idleH = std::max(v.idleH, 0.0f);
        gs.langs = ParseLangs(vr.lang);
        RgbFrames frames;
        if (!RenderFrames(vr, frames, err) || !Encode(frames, galaxyOut, fps, ss, files, err)) {
            std::fprintf(stderr, "%s\n", err.c_str());
            return 1;
        }
    }
    files.push_back({(std::filesystem::absolute(out).parent_path() / "status.json").string(),
                     {}, ""});
    const std::string js = StatusJson(v);
    files.back().bytes.assign(js.begin(), js.end());
    return WriteAll(files) ? 0 : 1;
}
