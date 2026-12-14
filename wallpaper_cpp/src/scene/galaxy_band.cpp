#include "scene/galaxy_band.h"

#include <algorithm>
#include <cmath>

namespace bh {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kMarginU = 0.015f;   // 띠 양 끝 여백 (너비 비율)
// 비스듬한 띠는 화면 양 끝보다 길이의 6%씩 더 길게 (돌린 띠의 끝 모서리가 화면 안에 비스듬히 보이지 않게).
// 별은 화면 안쪽에만 둠
constexpr float kMilkyEnd = 0.06f;
constexpr float kMilkyMarginU = kMilkyEnd + 0.015f;

uint64_t SplitMix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}
// 날마다 같은 값 (하루가 지나도 이미 있던 별이 움직이지 않게)
float Hash01(int day, int salt) {
    return static_cast<float>(SplitMix(static_cast<uint64_t>(day) * 131 + static_cast<uint64_t>(salt)) >> 40) /
           static_cast<float>(1 << 24);
}
int Weekday(int day) { return ((day + 4) % 7 + 7) % 7; }   // 0 = 일요일 (1970-01-01 은 목요일)

Rgb Mix(const Rgb& a, const Rgb& b, float t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

// 비중대로 r(0~1)에 해당하는 언어 색
Rgb Pick(const Palette& pal, float r) {
    if (pal.empty()) return kDefaultTint;
    float acc = 0;
    for (const auto& e : pal) {
        acc += e.weight;
        if (r <= acc) return e.color;
    }
    return pal.back().color;
}

// 날 i 의 별 자리 (띠 안 비율)
// 0 근처에 몰린 값 (-1.5 ~ 1.5 쯤, 표준 편차 약 0.5): 은하수 두께 방향으로 별이 가운데에 많게
float Bell(int day, int salt) { return Hash01(day, salt) + Hash01(day, salt + 1) + Hash01(day, salt + 2) - 1.5f; }
float MilkyWave(float u) { return 0.04f * std::sin(u * 2 * kPi * 0.8f + 0.9f); }   // 가운데 줄이 완만하게 휨

struct Grid {
    int weekStart = 0, cols = 1;
    bool milky = false;
    explicit Grid(const BandLook& look) : milky(look.milky) {
        weekStart = look.calendarStart - Weekday(look.calendarStart);
        const int last = look.calendarStart + static_cast<int>(look.calendar.size()) - 1;
        cols = std::max(1, (last - weekStart) / 7 + 1);
    }
    void Pos(int day, float& u, float& v) const {
        const int col = (day - weekStart) / 7, row = Weekday(day);
        if (milky) {   // 칸 없이: 주 순서대로 길이 방향, 두께 방향은 가운데에 몰리게 흩뿌림
            u = kMilkyMarginU + (col + 0.5f + (Hash01(day, 1) - 0.5f) * 0.95f) / cols * (1 - 2 * kMilkyMarginU);
            v = std::clamp(0.5f + MilkyWave(u) + Bell(day, 2) * 0.30f, 0.14f, 0.86f);
            return;
        }
        u = kMarginU + (col + 0.5f + (Hash01(day, 1) - 0.5f) * 0.75f) / cols * (1 - 2 * kMarginU);
        v = 0.14f + (row + 0.5f + (Hash01(day, 2) - 0.5f) * 0.8f) / 7 * 0.72f;
        v += 0.05f * std::sin(u * 2 * kPi * 1.5f + 0.6f);   // 반듯한 칸 대신 완만하게 흐르는 띠
    }
};

// 깃허브 잔디처럼: 0 이 아닌 날들의 4분위로 1~4단계
std::vector<int> Levels(const std::vector<int>& cal) {
    std::vector<int> nz;
    for (int c : cal) {
        if (c > 0) nz.push_back(c);
    }
    std::sort(nz.begin(), nz.end());
    auto q = [&](float p) { return nz.empty() ? 0 : nz[static_cast<size_t>(p * (nz.size() - 1))]; };
    const int q1 = q(0.25f), q2 = q(0.5f), q3 = q(0.75f);
    std::vector<int> lv(cal.size(), 0);
    for (size_t i = 0; i < cal.size(); ++i) {
        const int c = cal[i];
        lv[i] = c <= 0 ? 0 : c <= q1 ? 1 : c <= q2 ? 2 : c <= q3 ? 3 : 4;
    }
    return lv;
}

// 빛을 더해 가는 실수 그림판
class Canvas {
public:
    Canvas(int w, int h) : w_(w), h_(h), px_(static_cast<size_t>(w) * h * 3, 0.0f) {}

    // 앞 층: 먼지(암흑대)에 가려지지 않는 빛 (잔디 별). 처음엔 뒤 층(은하수 빛·흐린 별)
    void Front() {
        if (fg_.empty()) fg_.assign(px_.size(), 0.0f);
        cur_ = &fg_;
    }
    // 암흑대: 뒤 층 빛을 exp(-먼지) 만큼 가림
    void Dust(float x, float y, float sx, float sy, float amp) {
        if (dust_.empty()) dust_.assign(static_cast<size_t>(w_) * h_, 0.0f);
        const int x0 = std::max(0, static_cast<int>(std::floor(x - 3 * sx)));
        const int x1 = std::min(w_ - 1, static_cast<int>(std::ceil(x + 3 * sx)));
        const int y0 = std::max(0, static_cast<int>(std::floor(y - 3 * sy)));
        const int y1 = std::min(h_ - 1, static_cast<int>(std::ceil(y + 3 * sy)));
        const float ix = 1 / (2 * sx * sx), iy = 1 / (2 * sy * sy);
        for (int py = y0; py <= y1; ++py) {
            const float dy = py - y;
            for (int qx = x0; qx <= x1; ++qx) {
                const float dx = qx - x;
                dust_[static_cast<size_t>(py) * w_ + qx] += amp * std::exp(-dx * dx * ix - dy * dy * iy);
            }
        }
    }
    void SetFade(float frac) { fadeFrac_ = frac; }

    void Blob(float x, float y, float sx, float sy, float amp, const Rgb& c) {
        if (amp <= 0) return;
        std::vector<float>& buf = *cur_;
        const int x0 = std::max(0, static_cast<int>(std::floor(x - 3 * sx)));
        const int x1 = std::min(w_ - 1, static_cast<int>(std::ceil(x + 3 * sx)));
        const int y0 = std::max(0, static_cast<int>(std::floor(y - 3 * sy)));
        const int y1 = std::min(h_ - 1, static_cast<int>(std::ceil(y + 3 * sy)));
        const float ix = 1 / (2 * sx * sx), iy = 1 / (2 * sy * sy);
        for (int py = y0; py <= y1; ++py) {
            const float dy = py - y;
            float* row = &buf[(static_cast<size_t>(py) * w_) * 3];
            for (int qx = x0; qx <= x1; ++qx) {
                const float dx = qx - x;
                const float g = amp * std::exp(-dx * dx * ix - dy * dy * iy);
                row[qx * 3 + 0] += g * c[0];
                row[qx * 3 + 1] += g * c[1];
                row[qx * 3 + 2] += g * c[2];
            }
        }
    }
    void Dot(float x, float y, float s, float amp, const Rgb& c) { Blob(x, y, s, s, amp, c); }

    // 가는 선 (가장자리를 부드럽게)
    void Line(float ax, float ay, float bx, float by, float width, float alpha, const Rgb& c) {
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - 2)));
        const int x1 = std::min(w_ - 1, static_cast<int>(std::ceil(std::max(ax, bx) + 2)));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - 2)));
        const int y1 = std::min(h_ - 1, static_cast<int>(std::ceil(std::max(ay, by) + 2)));
        std::vector<float>& buf = *cur_;
        const float dx = bx - ax, dy = by - ay, len2 = std::max(dx * dx + dy * dy, 1e-6f);
        for (int py = y0; py <= y1; ++py) {
            for (int qx = x0; qx <= x1; ++qx) {
                const float t = std::clamp(((qx - ax) * dx + (py - ay) * dy) / len2, 0.0f, 1.0f);
                const float ex = qx - (ax + t * dx), ey = py - (ay + t * dy);
                const float a = alpha * std::clamp(1 - (std::sqrt(ex * ex + ey * ey) - width * 0.5f), 0.0f, 1.0f);
                if (a <= 0) continue;
                float* p = &buf[(static_cast<size_t>(py) * w_ + qx) * 3];
                p[0] += a * c[0];
                p[1] += a * c[1];
                p[2] += a * c[2];
            }
        }
    }

    void Ellipse(float cx, float cy, float rx, float ry, float alpha, const Rgb& c) {
        const int n = std::max(24, static_cast<int>((rx + ry) * 2));
        for (int i = 0; i < n; ++i) {
            const float a0 = 2 * kPi * i / n, a1 = 2 * kPi * (i + 1) / n;
            Line(cx + rx * std::cos(a0), cy + ry * std::sin(a0), cx + rx * std::cos(a1), cy + ry * std::sin(a1), 0.8f,
                 alpha, c);
        }
    }

    // 위아래 가장자리로 갈수록 흐려지게 (띠가 네모로 잘려 보이지 않게)
    void Store(uint32_t* out, size_t pitch) const {
        const float fade = std::max(h_ * fadeFrac_, 1.0f);
        for (int y = 0; y < h_; ++y) {
            const float e = std::clamp(std::min(y + 0.5f, h_ - 0.5f - y) / fade, 0.0f, 1.0f);
            const float f = e * e * (3 - 2 * e);
            for (int x = 0; x < w_; ++x) {
                const size_t i = static_cast<size_t>(y) * w_ + x;
                const float* p = &px_[i * 3];
                const float k = dust_.empty() ? 1.0f : std::exp(-dust_[i]);
                const float* q = fg_.empty() ? nullptr : &fg_[i * 3];
                auto b = [&](int ch) {
                    const float v = p[ch] * k + (q ? q[ch] : 0.0f);
                    return static_cast<uint32_t>(std::clamp(v * f, 0.0f, 1.0f) * 255 + 0.5f);
                };
                out[static_cast<size_t>(y) * pitch + x] = 0xFF000000u | (b(0) << 16) | (b(1) << 8) | b(2);
            }
        }
    }

private:
    int w_, h_;
    std::vector<float> px_, fg_, dust_;
    std::vector<float>* cur_ = &px_;
    float fadeFrac_ = 0.22f;
};

}  // namespace

BandLayout MakeBandLayout(int left, int width, int monitorHeight, int workBottom, bool diagonal) {
    const int h = std::clamp(static_cast<int>(std::lround(monitorHeight * 0.075)), 40, 220);
    if (diagonal) {
        // 가운데 줄: 왼쪽 끝 (작업 영역 아래에서 20% 위) → 오른쪽 끝 (위에서 16%). 모니터 가운데(블랙홀) 근처를 지남
        const float ax = static_cast<float>(left), ay = workBottom * 0.80f;
        const float bx = static_cast<float>(left + width), by = workBottom * 0.16f;
        const float vis = std::hypot(bx - ax, by - ay), ang = std::atan2(by - ay, bx - ax);
        const float len = vis / (1 - 2 * kMilkyEnd), ext = len * kMilkyEnd;   // 양 끝을 화면 밖으로 늘림
        const int thick = std::clamp(static_cast<int>(std::lround(monitorHeight * 0.22)), 100, 640);
        // 왼쪽 위 끝 = 왼쪽 끝 가운데에서 길이 방향으로 ext, 두께 방향(길이 방향을 시계 방향으로 90도)으로 반만큼 거슬러
        const float ux = std::cos(ang), uy = std::sin(ang), nx = -uy, ny = ux;
        BandLayout b{static_cast<int>(std::lround(ax - ux * ext - nx * thick * 0.5f)),
                     static_cast<int>(std::lround(ay - uy * ext - ny * thick * 0.5f)), static_cast<int>(std::lround(len)),
                     thick, ang, h};
        return b;
    }
    const int gap = std::max(2, static_cast<int>(std::lround(monitorHeight * 0.006)));
    return {left, workBottom - gap - h, width, h};
}

void BandThrough(BandLayout& b, float cx, float cy) {
    const float ux = std::cos(b.angle), uy = std::sin(b.angle), nx = -uy, ny = ux;
    const float mx = b.x + nx * b.h * 0.5f, my = b.y + ny * b.h * 0.5f;   // 가운데 줄 위 한 점
    const float off = (cx - mx) * nx + (cy - my) * ny;
    b.x = static_cast<int>(std::lround(b.x + nx * off));
    b.y = static_cast<int>(std::lround(b.y + ny * off));
}

void BandFxFrame(const BandLayout& b, const BandLook& look, float& aspect, float& tx, float& ty) {
    const float unit = static_cast<float>(b.FxUnit());
    float u = 1, v = 0.5f;
    BandTodayPos(look, u, v);
    aspect = b.w / unit;
    tx = u * b.w / unit;
    ty = v * b.h / unit;
}

BandLook MakeBandLook(const GithubState& s, bool milky) {
    BandLook l;
    l.milky = milky;
    l.calendar = s.calendar;
    l.calendarStart = s.calendarStart;
    l.streak = s.streak;
    l.heatStep = static_cast<int>(std::lround(IdleToHeat(s.idleH) * 20));
    l.langs = s.langs;
    return l;
}

std::vector<int> DemoCalendar(int days, unsigned seed) {
    std::mt19937 g(seed);
    std::uniform_real_distribution<float> u(0, 1);
    std::vector<int> cal(static_cast<size_t>(days));
    float mood = 0.5f;   // 바쁜 시기와 쉬는 시기가 몇 주씩 이어지게
    for (int i = 0; i < days; ++i) {
        if (i % 7 == 0) mood = std::clamp(mood + (u(g) - 0.5f) * 0.6f, 0.05f, 1.0f);
        const bool idle = i > days * 0.35 && i < days * 0.42;   // 한동안 쉰 때
        cal[static_cast<size_t>(i)] = (idle || u(g) > mood + 0.2f) ? 0 : static_cast<int>(u(g) * u(g) * 25 * mood) + 1;
    }
    for (int i = std::max(days - 30, 0); i < days; ++i) {   // 최근 한 달은 매일 (스트릭)
        int& c = cal[static_cast<size_t>(i)];
        c = std::max(c, 2);
    }
    return cal;
}

bool BandTodayPos(const BandLook& look, float& u, float& v) {
    if (look.calendar.empty()) return false;
    Grid(look).Pos(look.calendarStart + static_cast<int>(look.calendar.size()) - 1, u, v);
    return true;
}

void StampBand(const BandLayout& b, const uint32_t* src, int cw, int ch, uint32_t* dst) {
    const float c = std::cos(b.angle), s = std::sin(b.angle);
    auto ch8 = [](uint32_t v, int sh) { return static_cast<float>((v >> sh) & 255); };
    for (int y = 0; y < ch; ++y) {
        for (int x = 0; x < cw; ++x) {
            const float dx = x + 0.5f - b.x, dy = y + 0.5f - b.y;
            const float lx = dx * c + dy * s, ly = -dx * s + dy * c;
            if (lx < 0 || ly < 0 || lx >= b.w || ly >= b.h) continue;
            const float px = lx - 0.5f, py = ly - 0.5f, fx = px - std::floor(px), fy = py - std::floor(py);
            const int ax = std::clamp(static_cast<int>(std::floor(px)), 0, b.w - 1), bx = std::min(ax + 1, b.w - 1);
            const int ay = std::clamp(static_cast<int>(std::floor(py)), 0, b.h - 1), by = std::min(ay + 1, b.h - 1);
            const uint32_t p00 = src[static_cast<size_t>(ay) * b.w + ax], p10 = src[static_cast<size_t>(ay) * b.w + bx];
            const uint32_t p01 = src[static_cast<size_t>(by) * b.w + ax], p11 = src[static_cast<size_t>(by) * b.w + bx];
            uint32_t& d = dst[static_cast<size_t>(y) * cw + x];
            uint32_t outv = d & 0xFF000000u;
            for (int sh : {16, 8, 0}) {
                const float v = (ch8(p00, sh) * (1 - fx) + ch8(p10, sh) * fx) * (1 - fy) +
                                (ch8(p01, sh) * (1 - fx) + ch8(p11, sh) * fx) * fy;
                const int sum = std::min(255, static_cast<int>(ch8(d, sh) + v + 0.5f));
                outv |= static_cast<uint32_t>(sum) << sh;
            }
            d = outv;
        }
    }
}

namespace {
// 실제 은하수 모양: 은은한 빛 + 흐린 별 무리(뒤 층) → 가운데 암흑대 → 잔디 별(앞 층)
void PaintMilky(const BandLook& look, int w, int h, Canvas& cv) {
    const Grid grid(look);
    const Palette pal = MakePalette(look.langs);
    const float heat = look.heatStep / 20.0f, cool = 1 - heat;
    const float s = h / 224.0f;   // 1080p 띠(두께 238px) 에서 별 크기가 얇은 띠와 비슷하게
    const int n = static_cast<int>(look.calendar.size());
    const std::vector<int> lv = Levels(look.calendar);
    const float dim = 1 - 0.55f * cool;
    cv.SetFade(0.30f);

    // 주마다 활동량 (이웃 주와 섞음) → 은하수 밝기. 가장 바빴던 때가 은하 중심부(밝고 따뜻한 팽대부)
    std::vector<float> week(static_cast<size_t>(grid.cols), 0.0f), dens(week.size(), 0.0f);
    for (int i = 0; i < n; ++i) week[static_cast<size_t>((look.calendarStart + i - grid.weekStart) / 7)] += lv[i];
    float maxD = 1e-3f;
    for (int c = 0; c < grid.cols; ++c) {
        float acc = 0, wsum = 0;
        for (int k = -4; k <= 4; ++k) {
            const int j = c + k;
            if (j < 0 || j >= grid.cols) continue;
            const float wt = std::exp(-k * k / 8.0f);
            acc += wt * week[static_cast<size_t>(j)];
            wsum += wt;
        }
        dens[static_cast<size_t>(c)] = acc / wsum;
        maxD = std::max(maxD, dens[static_cast<size_t>(c)]);
    }
    int peak = 0;
    for (int c = 0; c < grid.cols; ++c) {
        dens[static_cast<size_t>(c)] /= maxD;
        if (dens[static_cast<size_t>(c)] > dens[static_cast<size_t>(peak)]) peak = c;
    }
    auto uOf = [&](float col) { return kMilkyMarginU + (col + 0.5f) / grid.cols * (1 - 2 * kMilkyMarginU); };
    auto densAt = [&](float u) {
        const float c =
            std::clamp((u - kMilkyMarginU) / (1 - 2 * kMilkyMarginU) * grid.cols - 0.5f, 0.0f, grid.cols - 1.0f);
        const int a = static_cast<int>(c), b = std::min(a + 1, grid.cols - 1);
        return dens[static_cast<size_t>(a)] + (dens[static_cast<size_t>(b)] - dens[static_cast<size_t>(a)]) * (c - a);
    };
    const float ub = uOf(static_cast<float>(peak));
    auto bulge = [&](float u) { const float d = (u - ub) / 0.10f; return std::exp(-d * d); };
    const Rgb blueWhite = Mix({0.62f, 0.68f, 0.95f}, {0.78f, 0.45f, 0.40f}, cool);
    const Rgb warm = Mix({1.0f, 0.80f, 0.58f}, {0.95f, 0.50f, 0.35f}, cool);

    // 1) 은은한 빛: 넓은 겉빛 + 가운데 빛 (중심부는 더 두껍고 따뜻하게)
    const float step = std::max(w / 140.0f, 4.0f);
    for (float x = 0; x <= w; x += step) {
        const float u = x / w, d = densAt(u), bg = bulge(u), cy = h * (0.5f + MilkyWave(u));
        cv.Blob(x, cy, step * 1.6f, h * 0.30f, (0.012f + 0.014f * d) * dim, blueWhite);
        cv.Blob(x, cy, step * 1.4f, h * (0.13f + 0.07f * bg), (0.018f + 0.034f * d + 0.060f * bg) * dim,
                Mix(blueWhite, warm, bg));
    }
    // 2) 성운: 활동이 많은 주에 붉은 수소 구름·언어 색 구름
    std::mt19937 rng(20251214u);
    std::uniform_real_distribution<float> U(0, 1);
    const Rgb hAlpha{1.0f, 0.36f, 0.52f};
    for (int c = 0; c < grid.cols; ++c) {
        const float d = dens[static_cast<size_t>(c)];
        if (d < 0.2f) continue;
        const int key = grid.weekStart + c * 7;
        const float u = uOf(c + Hash01(key, 10) - 0.5f);
        cv.Blob(u * w, h * (0.5f + MilkyWave(u) + (Hash01(key, 20) - 0.5f) * 0.35f), w / grid.cols * (1.2f + Hash01(key, 30)),
                h * (0.05f + 0.06f * Hash01(key, 40)), 0.030f * d * dim,
                Mix(hAlpha, Pick(pal, Hash01(key, 50)), 0.45f));
    }
    // 3) 흐린 별 무리: 가운데에 몰리고, 활동이 많은 곳·중심부에 더 촘촘
    const int nField = w * h / 70;
    for (int i = 0; i < nField; ++i) {
        const float u = U(rng), g = U(rng) + U(rng) + U(rng) - 1.5f, keep = U(rng), a = U(rng), tint = U(rng);
        const float d = densAt(u), bg = bulge(u);
        if (keep > 0.40f + 0.45f * d + 0.25f * bg) continue;
        const float y = h * (0.5f + MilkyWave(u) + g * (0.22f + 0.08f * bg));
        const Rgb c = tint < 0.3f ? Rgb{0.75f, 0.82f, 1.0f} : tint < 0.6f + 0.3f * bg ? warm : Rgb{0.95f, 0.95f, 1.0f};
        cv.Dot(u * w, y, 0.55f * s, (0.07f + 0.30f * a * a) * dim, c);
    }
    // 4) 암흑대: 가운데 줄을 따라 끊겼다 이어지는 먼지 (중심부에서 가장 짙게 갈라짐) + 흩어진 작은 먼지 구름
    const float ph1 = 6.28f * U(rng), ph2 = 6.28f * U(rng);
    for (float x = 0; x <= w; x += step * 0.7f) {
        const float u = x / w, bg = bulge(u);
        const float patch = 0.30f + 0.45f * std::sin(u * 23.0f + ph1) + 0.35f * std::sin(u * 57.0f + ph2);
        if (patch <= 0.05f) continue;
        const float cy = h * (0.5f + MilkyWave(u) + 0.035f * std::sin(u * 9.0f + ph2) - 0.02f);
        cv.Dust(x, cy, step * (1.0f + U(rng)), h * (0.022f + 0.012f * bg + 0.010f * U(rng)), patch * (0.6f + 0.5f * bg));
    }
    for (int i = 0; i < w / 40; ++i) {
        const float u = U(rng), g = U(rng) + U(rng) - 1.0f;
        cv.Dust(u * w, h * (0.5f + MilkyWave(u) + g * 0.22f), h * (0.02f + 0.05f * U(rng)), h * (0.015f + 0.03f * U(rng)),
                0.4f + 0.6f * U(rng));
    }

    // 5) 잔디 별 (앞 층: 먼지에 가려지지 않음)
    cv.Front();
    const Rgb starBase{0.82f, 0.88f, 1.0f}, cold{1.0f, 0.42f, 0.28f};
    for (int i = 0; i < n; ++i) {
        if (lv[i] == 0) continue;
        const int day = look.calendarStart + i;
        float u = 0, v = 0;
        grid.Pos(day, u, v);
        const float x = u * w, y = v * h;
        Rgb c = Mix(starBase, Pick(pal, Hash01(day, 3)), 0.35f);
        c = Mix(c, cold, cool * 0.75f);
        static constexpr float kCore[5] = {0, 0.65f, 0.80f, 0.95f, 1.15f};
        static constexpr float kAmp[5] = {0, 0.40f, 0.65f, 0.90f, 1.10f};
        static constexpr float kHaloS[5] = {0, 0, 2.2f, 3.0f, 4.4f};
        static constexpr float kHaloA[5] = {0, 0, 0.05f, 0.09f, 0.14f};
        const int L = lv[i];
        cv.Dot(x, y, kCore[L] * s, kAmp[L] * dim, c);
        if (kHaloA[L] > 0) cv.Dot(x, y, kHaloS[L] * s, kHaloA[L] * dim, c);
        if (L == 4) {
            for (int k = 0; k < 4; ++k) {
                const float a = 2 * kPi * Hash01(day, 60 + k), r = (2.5f + 2.5f * Hash01(day, 70 + k)) * s;
                cv.Dot(x + r * std::cos(a), y + r * std::sin(a), 0.6f * s, 0.5f * dim, c);
            }
        }
    }
    // 6) 오늘 별: 둘레에 옅은 고리 (스트릭 7일 이상이면 위성 궤도도). 크기는 얇은 띠와 같게
    float tu = 1, tv = 0.5f;
    BandTodayPos(look, tu, tv);
    const float r0 = 80 * s;
    cv.Dot(tu * w, tv * h, 2.0f * s, 0.25f * dim, {1.0f, 0.92f, 0.75f});
    cv.Ellipse(tu * w, tv * h, 0.10f * r0, 0.10f * r0, 0.30f * dim, {1.0f, 0.90f, 0.70f});
    if (look.streak >= 7) cv.Ellipse(tu * w, tv * h, 0.20f * r0, 0.12f * r0, 0.10f * dim, {0.70f, 0.85f, 1.0f});
}
}  // namespace

void PaintBand(const BandLook& look, int w, int h, uint32_t* out, size_t pitch) {
    Canvas cv(w, h);
    if (!look.calendar.empty() && look.milky) {
        PaintMilky(look, w, h, cv);
    } else if (!look.calendar.empty()) {
        const Grid grid(look);
        const Palette pal = MakePalette(look.langs);
        const float heat = look.heatStep / 20.0f, cool = 1 - heat;
        const float s = h / 80.0f;   // 1080p 띠(80px) 기준 크기
        const int n = static_cast<int>(look.calendar.size());
        const std::vector<int> lv = Levels(look.calendar);

        // 주마다 활동량 → 은하수 밝기·성운 (이웃 주와 부드럽게 섞음)
        std::vector<float> week(static_cast<size_t>(grid.cols), 0.0f), dens(week.size(), 0.0f);
        for (int i = 0; i < n; ++i) week[static_cast<size_t>((look.calendarStart + i - grid.weekStart) / 7)] += lv[i];
        float maxD = 1e-3f;
        for (int c = 0; c < grid.cols; ++c) {
            float acc = 0, wsum = 0;
            for (int k = -3; k <= 3; ++k) {
                const int j = c + k;
                if (j < 0 || j >= grid.cols) continue;
                const float wt = std::exp(-k * k / 4.0f);
                acc += wt * week[static_cast<size_t>(j)];
                wsum += wt;
            }
            dens[static_cast<size_t>(c)] = acc / wsum;
            maxD = std::max(maxD, dens[static_cast<size_t>(c)]);
        }
        for (float& d : dens) d /= maxD;
        const float dim = 1 - 0.55f * cool;   // 오래 쉬면 어두워짐
        const Rgb glowCol = Mix({0.50f, 0.58f, 0.95f}, {0.75f, 0.40f, 0.35f}, cool);

        // 1) 은은한 은하수 빛 (가운데 줄을 따라, 활동이 많은 곳이 더 밝음)
        const float colW = w * (1 - 2 * kMarginU) / grid.cols;
        for (int c = 0; c < grid.cols; ++c) {
            const float u = kMarginU + (c + 0.5f) / grid.cols * (1 - 2 * kMarginU);
            const float edge = std::clamp(std::min(u, 1 - u) / 0.03f, 0.0f, 1.0f);
            cv.Blob(u * w, h * (0.5f + 0.05f * std::sin(u * 2 * kPi * 1.5f + 0.6f)), colW * 0.9f, h * 0.26f,
                    (0.006f + 0.016f * dens[static_cast<size_t>(c)]) * dim * edge, glowCol);
        }
        // 2) 성운: 활동이 많은 주 뒤에 언어 색 구름
        for (int c = 0; c < grid.cols; ++c) {
            const float d = dens[static_cast<size_t>(c)];
            if (d < 0.15f) continue;
            const int key = grid.weekStart + c * 7;
            for (int k = 0; k < 2; ++k) {
                const float u = kMarginU + (c + Hash01(key, 10 + k)) / grid.cols * (1 - 2 * kMarginU);
                cv.Blob(u * w, h * (0.32f + 0.36f * Hash01(key, 20 + k)), colW * (1.0f + Hash01(key, 30 + k)),
                        h * (0.13f + 0.08f * Hash01(key, 40 + k)), 0.035f * d * dim, Pick(pal, Hash01(key, 50 + k)));
            }
        }
        // 3) 별자리: 오늘(또는 어제)까지 이어진 날들. 주마다 가장 밝은 별을 중심으로 그 주의 별들을 잇고,
        //    주의 중심끼리 차례로 이음. 오래된 주일수록 흐리게
        const int end = look.calendar.back() > 0 ? n - 1 : n - 2;
        int run = 0;
        while (end - run >= 0 && look.calendar[static_cast<size_t>(end - run)] > 0) ++run;
        const Rgb lineCol = Mix({0.60f, 0.75f, 1.0f}, {0.9f, 0.5f, 0.4f}, cool);
        float prevU = -1, prevV = 0;
        for (int i = end - run + 1; i <= end;) {   // 오래된 주부터
            const int col = (look.calendarStart + i - grid.weekStart) / 7;
            int j = i, hub = i;
            while (j <= end && (look.calendarStart + j - grid.weekStart) / 7 == col) {
                if (look.calendar[static_cast<size_t>(j)] >= look.calendar[static_cast<size_t>(hub)]) hub = j;
                ++j;
            }
            const float age = static_cast<float>((look.calendarStart + end - grid.weekStart) / 7 - col);
            const float a = 0.17f * std::exp(-age / 10) * dim;
            float hu = 0, hv = 0;
            grid.Pos(look.calendarStart + hub, hu, hv);
            for (int k = i; k < j; ++k) {
                if (k == hub) continue;
                float ku = 0, kv = 0;
                grid.Pos(look.calendarStart + k, ku, kv);
                cv.Line(hu * w, hv * h, ku * w, kv * h, 0.7f * s, a * 0.7f, lineCol);
            }
            if (prevU >= 0) cv.Line(prevU * w, prevV * h, hu * w, hv * h, 0.7f * s, a, lineCol);
            prevU = hu;
            prevV = hv;
            i = j;
        }
        // 4) 별: 하루에 하나
        const Rgb starBase{0.82f, 0.88f, 1.0f}, cold{1.0f, 0.42f, 0.28f};
        for (int i = 0; i < n; ++i) {
            const int day = look.calendarStart + i;
            float u = 0, v = 0;
            grid.Pos(day, u, v);
            const float x = u * w, y = v * h;
            if (lv[i] == 0) {   // 쉰 날: 어두운 먼지 (칸이 줄지어 보이지 않게 절반쯤만, 더 흩뿌려서)
                if (Hash01(day, 4) < 0.55f) {
                    const float jx = (Hash01(day, 5) - 0.5f) * 0.8f * colW, jy = (Hash01(day, 6) - 0.5f) * 0.06f * h;
                    cv.Dot(x + jx, y + jy, 0.5f * s, 0.06f, {0.60f, 0.50f, 0.45f});
                }
                continue;
            }
            Rgb c = Mix(starBase, Pick(pal, Hash01(day, 3)), 0.4f);
            c = Mix(c, cold, cool * 0.75f);
            static constexpr float kCore[5] = {0, 0.70f, 0.85f, 1.00f, 1.20f};
            static constexpr float kAmp[5] = {0, 0.45f, 0.70f, 0.95f, 1.10f};
            static constexpr float kHaloS[5] = {0, 0, 2.2f, 3.0f, 4.2f};
            static constexpr float kHaloA[5] = {0, 0, 0.05f, 0.09f, 0.13f};
            const int L = lv[i];
            cv.Dot(x, y, kCore[L] * s, kAmp[L] * dim, c);
            if (kHaloA[L] > 0) cv.Dot(x, y, kHaloS[L] * s, kHaloA[L] * dim, c);
            if (L == 4) {   // 성단: 둘레에 작은 별 몇 개
                for (int k = 0; k < 4; ++k) {
                    const float a = 2 * kPi * Hash01(day, 60 + k), r = (2.5f + 2.5f * Hash01(day, 70 + k)) * s;
                    cv.Dot(x + r * std::cos(a), y + r * std::sin(a), 0.6f * s, 0.5f * dim, c);
                }
            }
        }
        // 5) 오늘 별: 둘레에 옅은 고리 (스트릭 7일 이상이면 위성 궤도도)
        float tu = 1, tv = 0.5f;
        BandTodayPos(look, tu, tv);
        cv.Dot(tu * w, tv * h, 2.0f * s, 0.25f * dim, {1.0f, 0.92f, 0.75f});
        cv.Ellipse(tu * w, tv * h, 0.10f * h, 0.10f * h, 0.30f * dim, {1.0f, 0.90f, 0.70f});
        if (look.streak >= 7) cv.Ellipse(tu * w, tv * h, 0.20f * h, 0.12f * h, 0.10f * dim, {0.70f, 0.85f, 1.0f});
    }
    cv.Store(out, pitch);
}

// ---------------- 움직이는 부분 ----------------

void BandEffects::Trigger(const std::string& kind, int n, double now) {
    std::uniform_real_distribution<float> u(0, 1);
    auto add = [&](Kind k, double start, double dur) {
        if (items_.size() < 40) items_.push_back({k, start, dur, u(rng_), u(rng_), u(rng_)});
    };
    n = std::max(n, 1);
    if (kind == "commit") {
        for (int i = 0; i < std::min(n, 6); ++i) add(Kind::Meteor, now + i * 0.3, 1.5);
    } else if (kind == "merge") {
        for (int i = 0; i < std::min(n, 2); ++i) add(Kind::Nova, now + i * 1.5, 9.0);
    } else if (kind == "release") {
        add(Kind::Comet, now, 8.0);
    } else if (kind == "repo") {
        add(Kind::Planet, now, 60.0);
    }
}

BandEffects::Pace BandEffects::Activity(double now) {
    std::erase_if(items_, [&](const Item& it) { return now > it.start + it.dur; });
    Pace p = satellite_ ? Pace::Slow : Pace::None;
    for (const auto& it : items_) {
        if (it.kind != Kind::Planet || now - it.start < 3.5) return Pace::Fast;
        p = Pace::Slow;
    }
    return p;
}

void BandEffects::Build(double now, float aspect, float tx, float ty, const Palette& pal,
                        std::vector<FxSplat>& out) const {
    out.clear();
    auto splat = [&](float x, float y, float sigma, float amp, const Rgb& c) {
        if (amp > 1e-3f) out.push_back({x, y, sigma, amp, c[0], c[1], c[2], 0});
    };
    const Rgb white{1.0f, 0.97f, 0.92f}, ice{0.82f, 0.93f, 1.0f};

    for (const auto& it : items_) {
        const float t = static_cast<float>(now - it.start);
        if (t < 0) continue;
        switch (it.kind) {
        case Kind::Meteor: {   // 왼쪽 위에서 오늘 별로 떨어짐 → 닿으면 반짝
            const float sx = tx - 1.6f - 1.4f * it.p0, sy = -0.9f;   // 띠 위쪽(띠 높이만큼 더 그림)에서 시작
            auto at = [&](float e, float& x, float& y) {
                x = sx + (tx - sx) * e;
                y = sy + (ty - sy) * e;
            };
            const float p = std::min(t / 0.9f, 1.0f);
            if (p < 1) {
                const float e = std::pow(p, 1.7f);
                float x, y;
                at(e, x, y);
                splat(x, y, 0.028f, 1.3f, ice);
                for (int k = 1; k <= 32; ++k) {   // 꼬리: 빛 점 간격이 퍼짐보다 좁게 (점선으로 보이지 않게)
                    at(std::max(e - k * 0.006f, 0.0f), x, y);
                    splat(x, y, 0.016f, 0.45f * std::pow(1 - k / 33.0f, 1.5f), ice);
                }
            }
            if (t > 0.85f) {
                const float a = t - 0.85f;
                splat(tx, ty, 0.05f + 0.12f * a, 1.5f * std::exp(-a / 0.22f), white);
            }
            break;
        }
        case Kind::Nova: {   // 오늘 별에서 초신성 → 퍼지는 껍질 → 언어 색 성운이 피었다 사라짐
            splat(tx, ty, 0.05f + 0.05f * t, 2.2f * std::exp(-t / 0.4f), white);
            if (t < 4) {
                const float r = 0.85f * (1 - std::exp(-t / 0.7f));
                for (int i = 0; i < 48; ++i) {
                    const float a = 2 * kPi * i / 48;
                    splat(tx + r * 1.3f * std::cos(a), ty + r * 0.7f * std::sin(a), 0.035f + 0.02f * t,
                          0.6f * std::exp(-t / 1.2f), Mix(white, Pick(pal, i / 48.0f), std::min(t / 2, 1.0f)));
                }
            }
            for (int i = 0; i < 7; ++i) {
                const float a = 2 * kPi * (i / 7.0f + it.p0), d = 0.15f + 0.3f * Hash01(i, static_cast<int>(it.p1 * 1e6f));
                splat(tx + d * 1.4f * std::cos(a), ty + d * 0.6f * std::sin(a), 0.08f + 0.22f * std::min(t / 5, 1.0f),
                      0.10f * std::sin(kPi * t / static_cast<float>(it.dur)), Pick(pal, Hash01(i, 7)));
            }
            break;
        }
        case Kind::Comet: {   // 왼쪽에서 오른쪽으로 띠를 가로지름 (긴 꼬리)
            const float p = t / static_cast<float>(it.dur);
            const float x = -0.8f + (aspect + 1.6f) * p, y = 0.3f + 0.35f * it.p0 - 0.12f * std::sin(kPi * p);
            splat(x, y, 0.08f, 0.25f, ice);
            splat(x, y, 0.03f, 1.6f, ice);
            const Rgb tail = Pick(pal, it.p1);
            for (int k = 1; k <= 28; ++k) {
                splat(x - k * 0.085f, y + k * 0.004f, 0.022f + 0.0045f * k, 0.75f * std::exp(-k / 8.0f),
                      Mix(ice, tail, k / 28.0f));
            }
            break;
        }
        case Kind::Planet: {   // 먼지가 감겨 들어 행성이 생기고, 1분쯤 고리를 두른 채 있다가 사라짐
            const float cx = aspect * (0.55f + 0.35f * it.p0), cy = 0.3f + 0.4f * it.p1;
            const Rgb body = Mix(Pick(pal, it.p2), white, 0.25f);
            if (t < 3.5f) {
                const float q = t / 3.5f;
                for (int i = 0; i < 22; ++i) {
                    const float a = i * 2.39996f + 5 * t, r = 0.04f + 0.5f * std::pow(1 - q, 1.3f) * (0.6f + 0.4f * Hash01(i, 9));
                    splat(cx + r * 1.4f * std::cos(a), cy + r * 0.8f * std::sin(a), 0.018f, 0.5f * (0.3f + 0.7f * q),
                          Pick(pal, i / 22.0f));
                }
                splat(cx, cy, 0.065f * q + 0.01f, 0.9f * q, body);
            } else {
                const float fade = std::clamp((static_cast<float>(it.dur) - t) / 6, 0.0f, 1.0f);
                splat(cx, cy, 0.065f, 0.85f * fade, body);
                splat(cx - 0.02f, cy - 0.02f, 0.025f, 0.3f * fade, white);
                for (int j = 0; j < 20; ++j) {
                    const float a = 2 * kPi * j / 20 + 0.25f * t, c = std::cos(a), s = std::sin(a);
                    if (s < 0 && std::abs(c) < 0.4f) continue;   // 행성 뒤로 돈 부분
                    splat(cx + 0.17f * c, cy + 0.045f * s, 0.014f, 0.32f * fade, {0.9f, 0.85f, 0.75f});
                }
            }
            break;
        }
        }
    }
    if (satellite_) {   // 스트릭이 길면 오늘 별 둘레를 도는 위성 (기본 10초에 한 바퀴)
        const float a = 2 * kPi * static_cast<float>(std::fmod(now / satPeriod_, 1.0));
        for (int k = 0; k < 5; ++k) {
            const float b = a - k * 0.1f;
            splat(tx + 0.2f * std::cos(b), ty + 0.12f * std::sin(b), k ? 0.014f : 0.018f, k ? 0.5f * (1 - k / 5.0f) : 0.95f,
                  ice);
        }
    }
}

}  // namespace bh
