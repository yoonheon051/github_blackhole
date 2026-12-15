// 깃허브 프로필 GIF 의 프레임을 GLES 로 그림 (tools/make_profile.py 가 불러 씀)
//   blackhole_profile_frames --fetch-github <폴더> [--login 아이디] [--lang ...] [--contrib N]
//       깃허브 값만 조회해서 <폴더>/status.json, <폴더>/lang.txt(--lang 모양, 비중은 유효 숫자 6자리),
//       <폴더>/calendar.txt(아래 --calendar 모양)를 쓰고 끝냄.
//       --login 이 없으면 gh 로그인한 본인(비공개 포함). 하나라도 실패하면 아무것도 쓰지 않고 1 로 끝남.
//       --lang / --contrib 로 정한 값은 조회하지 않음 (--contrib 를 정하면 잔디도 조회하지 않아서 calendar.txt 가 없음)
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
// 그림 구성:
//   - 블랙홀 = int(세로 × 1.9) 짝수 px (원반 선이 화면 양옆까지 뻗게), 크기 비율 = contribution 크기 × 0.72
//   - 그림판 = max(가로, 블랙홀) × max(세로, 블랙홀) 에 가운데 두고 그린 뒤 가운데 가로 × 세로 를 자름
//   - 자전·식음·사건 효과 없음, 배경 빛 = 팔레트 평균색
//   - 이음매 없는 반복: t 의 모습과 t + 한 바퀴 의 모습을 t/한 바퀴 비율로 섞음
// GPU 가 없는 Actions 에서도 Mesa llvmpipe 로 돎.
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

// JSON 숫자: digits 자리에서 반올림 (0.850 → 0.85)
std::string Num(double v, int digits) {
    const double k = std::pow(10.0, digits);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.12g", std::round(v * k) / k);
    return buf;
}

// --fetch-github: 깃허브 값 → dir/status.json (output 브랜치에 같이 올라감. 리눅스 배경화면이 gh 없을 때 읽음),
//                 dir/calendar.txt (은하수 띠 판 --calendar 용)
int FetchGithub(const std::string& dir, const std::string& login, const std::string& lang, bool hasLang, int contrib,
                bool hasContrib) {
    lnx::ProfileFixed fixed;
    if (hasLang) fixed.lang = lang;
    if (hasContrib) fixed.contrib = contrib;
    lnx::ProfileValues v;
    std::string err;
    if (!lnx::FetchProfileValues(login, fixed, v, err)) {
        std::fprintf(stderr, "깃허브 확인 실패, 아무것도 만들지 않음: %s\n", err.c_str());
        return 1;
    }
    const float scale = ContribToScale(v.contrib);
    std::string js = "{\"languages\": {";
    for (size_t i = 0; i < v.langs.size(); ++i) {
        js += (i ? ", " : "") + JsonQuote(v.langs[i].first) + ": " + Num(v.langs[i].second, 3);
    }
    js += "}, \"languages_text\": " + JsonQuote(v.langs.empty() ? "" : DescribeLangs(v.langs)) +
          ", \"contributions_7d\": " + std::to_string(v.contrib) + ", \"scale\": " + Num(scale, 3) +
          ", \"updated_at\": " + JsonQuote(IsoUtc(UnixNow()));
    if (!v.calendar.empty()) {
        js += ", \"streak\": " + std::to_string(v.streak) + ", \"idle_h\": " + Num(v.idleH, 2) +
              ", \"today\": " + std::to_string(v.calendar.back().count) +
              ", \"date\": " + JsonQuote(DayToIso(v.calendar.back().day));
    }
    js += "}";
    std::string langText;   // 그리기용 (유효 숫자 6자리. status.json 은 소수 셋째 자리까지라 색이 아주 조금 달라짐)
    for (const auto& [name, w] : v.langs) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), ":%.6g", static_cast<double>(w));
        langText += (langText.empty() ? "" : ",") + name + buf;
    }
    std::string cal;
    if (!v.calendar.empty()) {   // 하루도 빠짐없이 이어진다고 보고 씀 (깃허브 잔디는 빈 날도 0 으로 줌)
        cal = DayToIso(v.calendar.front().day) + "\n";
        int day = v.calendar.front().day;
        for (const auto& dc : v.calendar) {
            for (; day < dc.day; ++day) cal += "0 ";
            cal += std::to_string(dc.count) + " ";
            day = dc.day + 1;
        }
        cal.back() = '\n';
    }
    // 다 만든 뒤에 씀
    {
        std::ofstream f(dir + "/status.json", std::ios::binary | std::ios::trunc);
        if (!(f << js << "\n")) {
            std::fprintf(stderr, "쓰지 못함: %s/status.json\n", dir.c_str());
            return 1;
        }
    }
    {
        std::ofstream f(dir + "/lang.txt", std::ios::binary | std::ios::trunc);
        if (!(f << langText << "\n")) {
            std::fprintf(stderr, "쓰지 못함: %s/lang.txt\n", dir.c_str());
            return 1;
        }
    }
    if (!cal.empty()) {
        std::ofstream f(dir + "/calendar.txt", std::ios::binary | std::ios::trunc);
        if (!(f << cal)) {
            std::fprintf(stderr, "쓰지 못함: %s/calendar.txt\n", dir.c_str());
            return 1;
        }
    }
    std::printf("언어: %s  최근 %d일 contribution: %d  크기: %.2f", DescribeLangs(v.langs).c_str(), phys::CONTRIB_DAYS,
                v.contrib, scale);
    if (!v.calendar.empty()) std::printf("  스트릭: %d일  쉰 시간: %.1fh", v.streak, v.idleH);
    std::printf("\n");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string out, lang, calendarPath, fetchDir, login;
    bool hasLang = false, hasContrib = false;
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
        else if (a == "--lang") lang = next(), hasLang = true;
        else if (a == "--contrib") contrib = std::atoi(next().c_str()), hasContrib = true;
        else if (a == "--fetch-github") fetchDir = next();
        else if (a == "--login") login = next();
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
    if (!fetchDir.empty()) return FetchGithub(fetchDir, login, lang, hasLang, contrib, hasContrib);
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
    if (einstein) lens = std::make_unique<SkyLens>(hx, hy, hc * scale * (phys::HORIZON / phys::B_CRIT));
    BandLayout diag{};   // 비스듬한 띠 (결과 그림 좌표)
    if (band && !flatBand) {
        // 그림이 낮고 넓어서 배경화면(모니터 높이 22%)보다 두껍게: 결과 높이의 약 31%
        diag = MakeBandLayout(0, W, static_cast<int>(outH * 1.4f), outH, true);
        if (einstein) BandThrough(diag, W / 2.0f, H / 2.0f);   // 띠 가운데 줄이 블랙홀 중심을 지나게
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
        const double k = t / seconds;   // (1 - k) × 한 바퀴 뒤 + k × 지금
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
