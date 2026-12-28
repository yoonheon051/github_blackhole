#include "scene/effects.h"

#include <algorithm>
#include <cmath>

#include "physics/constants.h"

namespace bh {
namespace {

using namespace phys;

const double TILT = std::sin(DISK_INCL_DEG * kPi / 180);   // 원반 기울기
constexpr double ISCO = HORIZON * 1.3;                     // 가장 안쪽 안정 궤도. 여기서부터 곤두박질침
constexpr Rgb REDSHIFT_TINT{1.0f, 0.25f, 0.08f};           // 지평선 근처에서 붉어지는 색
constexpr size_t MAX_PARTICLES = 24;
constexpr int TRAIL = 28;               // 꼬리 점 개수
constexpr double TRAIL_STEP = 0.0035;   // 꼬리 점 사이 간격 (경로 진행 비율)
constexpr int SPOT_TRAIL = 24;
constexpr double SPOT_ARC = 0.05;       // 핫스팟 꼬리 점 사이 각도
constexpr int AMBIENT_MAX = 24;
constexpr double AMBIENT_DUR_LO = 55.0, AMBIENT_DUR_HI = 85.0;   // 들어와서 사라질 때까지 (초)
constexpr double AMBIENT_GAP = 1.5;     // 여럿이 들어올 때 사이 시간 (한꺼번에 몰리지 않게)
constexpr int AMBIENT_TRAIL = 8;
constexpr int PATH_N = 400;             // 빨려 드는 빛 경로 칸 수

double DiskIn() { return R_IN * HORIZON / B_CRIT; }   // 원반 안쪽 끝 (그림 좌표)

double Smooth(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

// 원반 위 각도에서의 도플러 밝기 배율. 다가오는 쪽(cos φ < 0, 화면 왼쪽)이 밝음
double Doppler(double phi, double s) {
    const double b = 1.0 + s * -std::cos(phi);
    return b * b * b / (1.0 + s * s * 3);
}

Rgb Mix(const Rgb& a, float ka, float add) {   // a·ka + add
    return {a[0] * ka + add, a[1] * ka + add, a[2] * ka + add};
}

}  // namespace

// ---------------- 사건 → 효과 ----------------
void HoleEffects::Trigger(const std::string& kind, int n, double now) {
    if (kind == "commit") Infall(std::min(n, 8), now);
    else if (kind == "repo") Infall(6, now);
    else if (kind == "merge") Flare(now, 1.0, 7.0, 1);
    else if (kind == "release") Flare(now, 1.5, 10.0, 2);
    else if (kind == "prune") {   // 확인용 (스냅숏 --fx prune:n): 브랜치 n 개를 지운 것처럼
        int left = 0;
        for (const auto& r : rocks_) left += r.fall == kInBelt ? 1 : 0;
        SetBelt(left - n);
    }
}

void HoleEffects::Infall(int k, double now) {
    const double h = HORIZON, knee = 0.8;
    for (int i = 0; i < k; ++i) {
        if (particles_.size() >= MAX_PARTICLES) break;
        Particle p;
        p.r0 = rng_.Uniform(0.8, 1.0);
        // 경로: 천천히 감겨 들어오다(u < knee) ISCO 를 넘으면 빠르게 떨어짐
        std::vector<double> rad(PATH_N), phi(PATH_N);
        for (int j = 0; j < PATH_N; ++j) {
            const double u = static_cast<double>(j) / (PATH_N - 1);
            const double s1 = std::clamp(u / knee, 0.0, 1.0), s2 = std::clamp((u - knee) / (1 - knee), 0.0, 1.0);
            rad[j] = u < knee ? ISCO + (p.r0 - ISCO) * std::pow(1 - s1, 1.3) : ISCO - (ISCO - h * 0.97) * std::pow(s2, 1.4);
        }
        // 각속도는 케플러 회전처럼 안쪽일수록 빠름 (반지름^-1.5). 전체 바퀴 수를 맞춰 적분
        phi[0] = 0;
        double wPrev = std::pow(std::max(rad[0], h), -1.5);
        for (int j = 1; j < PATH_N; ++j) {
            const double w = std::pow(std::max(rad[j], h), -1.5);
            phi[j] = phi[j - 1] + (w + wPrev) / 2 / (PATH_N - 1);
            wPrev = w;
        }
        const double turns = rng_.Uniform(1.4, 1.9);
        const double off = rng_.Uniform(0, 2 * kPi);
        const double total = phi[PATH_N - 1];
        p.rad.resize(PATH_N);
        p.phi.resize(PATH_N);
        for (int j = 0; j < PATH_N; ++j) {
            p.rad[j] = static_cast<float>(rad[j]);
            p.phi[j] = static_cast<float>(phi[j] / total * 2 * kPi * turns + off);
        }
        p.start = now + i * 0.55 + rng_.Uniform(0, 0.3);
        p.dur = rng_.Uniform(4.6, 5.8);
        p.bright = rng_.Uniform(0.85, 1.15);
        particles_.push_back(std::move(p));
    }
}

void HoleEffects::Flare(double now, double bright, double dur, int count) {
    const double base = rng_.Uniform(0, 2 * kPi);
    for (int k = 0; k < count; ++k) {
        Spot s;
        s.start = now + k * 0.8;
        s.dur = dur - k * 0.8;
        s.r = ISCO * rng_.Uniform(1.02, 1.12);
        s.phi0 = base + k * kPi;                 // 점이 둘이면 반대편에서 시작
        s.period = rng_.Uniform(2.6, 3.0);       // 한 바퀴 시간 (초)
        s.bright = bright;
        spots_.push_back(s);
    }
}

void HoleEffects::SetToday(int n) {
    // 줄면 (날이 바뀌면) 이미 돌던 빛만 마저 돌고 사라짐
    const int add = std::clamp(n - today_, 0, AMBIENT_MAX - static_cast<int>(ambient_.size()));
    today_ = n;
    for (int i = 0; i < add; ++i) {
        Ambient a;
        a.age = -rng_.Uniform(0, AMBIENT_GAP * add);
        a.dur = rng_.Uniform(AMBIENT_DUR_LO, AMBIENT_DUR_HI);
        a.r0 = rng_.Uniform(0.75, 0.98);
        a.phi = rng_.Uniform(0, 2 * kPi);
        a.bright = rng_.Uniform(0.7, 1.2);
        ambient_.push_back(a);
    }
}

std::vector<HoleEffects::SStarSpec> SStarsFromRepos(const std::vector<RepoActivity>& repos) {
    // 저장소 하나 = S별 하나. 색 = 저장소 주 언어 색, 크기·밝기 = 활동 비중, 궤도 = 저장소 이름으로 정함 (켤 때마다 같게)
    std::vector<HoleEffects::SStarSpec> out;
    int mx = 0;
    for (const auto& r : repos) mx = std::max(mx, r.n);
    for (const auto& r : repos) {
        if (out.size() >= kMaxRepos || r.n <= 0) break;
        const Palette p = MakePalette({{r.lang.empty() ? std::string("?") : r.lang, 1.0f}});
        uint32_t hsh = 2166136261u;   // FNV-1a
        for (unsigned char ch : r.name) hsh = (hsh ^ ch) * 16777619u;
        out.push_back({p.empty() ? kDefaultTint : p.front().color, static_cast<float>(r.n) / std::max(mx, 1), hsh});
    }
    return out;
}

void HoleEffects::SetSStars(const std::vector<SStarSpec>& stars) {
    // 궤도는 별 순서로 정해짐 (켤 때마다 같게). 근점은 그림자 가까이, 원점은 그림 가장자리 안쪽
    sstars_.clear();
    for (size_t i = 0; i < stars.size() && i < kMaxRepos; ++i) {
        const double sd = (stars[i].seed % 100003u) * 0.0137 + 1.0;
        auto h = [&](int k) { return std::fmod(std::sin(sd * 12.9898 + k * 78.233) * 43758.5453, 1.0) * 0.5 + 0.5; };
        SStar s{};
        const double peri = HORIZON * (1.35 + 0.9 * h(1)), apo = 0.80 + 0.12 * h(2);
        s.a = 0.5 * (peri + apo);
        s.e = (apo - peri) / (apo + peri);
        const double inc = (35 + 110 * h(3)) * kPi / 180, w = 2 * kPi * h(4), node = 2 * kPi * h(5);
        s.cosI = std::cos(inc); s.sinI = std::sin(inc);
        s.cosW = std::cos(w); s.sinW = std::sin(w);
        s.cosO = std::cos(node); s.sinO = std::sin(node);
        s.period = 45.0 * std::pow(s.a / 0.6, 1.5) * (0.85 + 0.3 * h(6));   // 케플러 3법칙 (큰 궤도일수록 느림)
        s.phase = h(7);
        const float wt = std::clamp(stars[i].weight, 0.0f, 1.0f);
        s.amp = 0.55f + 0.65f * wt;
        s.sig = 0.0065f + 0.0045f * wt;
        s.color = {0.55f + 0.45f * stars[i].color[0], 0.55f + 0.45f * stars[i].color[1], 0.55f + 0.45f * stars[i].color[2]};
        sstars_.push_back(s);
    }
}

void HoleEffects::SStarAt(const SStar& s, double t, double& x, double& y, double& z) const {
    // 케플러 방정식 E − e sin E = M 을 뉴턴법으로 → 궤도면 좌표 → 기울여서 하늘에 (z > 0 = 블랙홀 앞)
    const double M = 2 * kPi * (t / s.period + s.phase);
    double E = M;
    for (int k = 0; k < 6; ++k) E -= (E - s.e * std::sin(E) - M) / (1 - s.e * std::cos(E));
    const double ox = s.a * (std::cos(E) - s.e), oy = s.a * std::sqrt(1 - s.e * s.e) * std::sin(E);
    const double px = ox * s.cosW - oy * s.sinW, py = ox * s.sinW + oy * s.cosW;
    const double qy = py * s.cosI, qz = py * s.sinI;
    x = px * s.cosO - qy * s.sinO;
    y = px * s.sinO + qy * s.cosO;
    z = qz;
}

void HoleEffects::LensImages(double x, double y, double z, Image (&im)[2]) const {
    // 점 렌즈 식: 바깥쪽 밝은 상 + 반대편 안쪽 흐린 상
    const double h = HORIZON;
    im[0] = im[1] = Image{};
    if (z >= 0) {
        ToPicture(x, y, im[0].x, im[0].y);
        im[0].mag = 1;
        return;
    }
    const double r = std::max(std::hypot(x, y), 1e-4);
    const double thE = h * 1.05 * std::sqrt(std::min(1.0, -z / 0.25));   // 뒤로 멀수록 렌즈가 셈
    const double root = std::sqrt(r * r + 4 * thE * thE);
    const double u = r / std::max(thE, 1e-4), mu = (u * u + 2) / (u * std::sqrt(u * u + 4));
    const double bp = 0.5 * (r + root), bm = 0.5 * (root - r);
    if (bp > h * 1.02) {
        ToPicture(x / r * bp, y / r * bp, im[0].x, im[0].y);
        im[0].mag = static_cast<float>(std::min(0.5 * (mu + 1), 4.0));
    }
    if (bm > h * 1.02 && mu > 1.04) {
        ToPicture(-x / r * bm, -y / r * bm, im[1].x, im[1].y);
        im[1].mag = static_cast<float>(std::min(0.5 * (mu - 1), 3.0));
    }
}

void HoleEffects::LensSplat(const Image (&im)[2], float sig, float amp, const Rgb& color) {
    if (im[0].mag > 0) Splat(im[0].x, im[0].y, sig, amp * im[0].mag, color);
    if (im[1].mag > 0) Splat(im[1].x, im[1].y, sig * 0.8f, amp * im[1].mag, color);
}

void HoleEffects::Streak(const Image (&a)[2], const Image (&b)[2], float sig, float ampA, float ampB, const Rgb& color) {
    // 점 밝기는 간격에 비례 → 빠르든 느리든 선 밝기가 같음
    for (int m = 0; m < 2; ++m) {
        if (a[m].mag <= 0 || b[m].mag <= 0) continue;
        const float dx = b[m].x - a[m].x, dy = b[m].y - a[m].y, len = std::hypot(dx, dy);
        const int n = std::clamp(static_cast<int>(std::ceil(len / (1.1f * sig))), 1, 24);
        const float unit = len / (n * 2.5066f * sig);   // √(2π)·σ
        for (int q = 0; q < n; ++q) {
            const float f = (q + 0.5f) / n;
            const float mag = a[m].mag + (b[m].mag - a[m].mag) * f, amp = ampA + (ampB - ampA) * f;
            Splat(a[m].x + dx * f, a[m].y + dy * f, sig, unit * mag * amp, color);
        }
    }
}

void HoleEffects::DrawSStars(double now, float bright) {
    constexpr int kSeg = 24;               // 꼬리를 나눠 위치를 계산하는 칸 수
    constexpr double kTailSpan = 0.04;     // 꼬리 길이 (주기 대비 지나온 시간)
    constexpr float kTailAmp = 0.34f;      // 꼬리 시작 밝기 (별 대비)
    for (const auto& s : sstars_) {
        const float amp = s.amp * bright;   // 오래 쉬면 원반처럼 별도 어두워짐
        const float sig = static_cast<float>(s.sig * scale_);
        double x, y, z;
        Image prev[2], cur[2];
        SStarAt(s, now, x, y, z);
        LensImages(x, y, z, prev);
        LensSplat(prev, sig, amp, s.color);
        if (prev[0].mag > 0) Splat(prev[0].x, prev[0].y, sig * 3.5f, 0.10f * amp * prev[0].mag, s.color);
        for (int k = 1; k <= kSeg; ++k) {
            SStarAt(s, now - kTailSpan * s.period * k / kSeg, x, y, z);
            LensImages(x, y, z, cur);
            const float ts = sig * (0.75f - 0.35f * k / kSeg);   // 끝으로 갈수록 가늘고 흐리게
            Streak(prev, cur, ts, kTailAmp * amp * (1 - (k - 1.0f) / kSeg), kTailAmp * amp * (1 - 1.0f * k / kSeg), s.color);
            prev[0] = cur[0];
            prev[1] = cur[1];
        }
    }
}

// ---------------- 소행성대 (남은 작업 브랜치) ----------------
namespace {
constexpr int BELT_MAX = 120;
constexpr double BELT_INCL = 36 * kPi / 180;   // 고리 기울기 (원반보다 많이 기울어 따로 보이게)
constexpr double BELT_NODE = -9 * kPi / 180;   // 고리를 화면에서 살짝 돌린 각도
constexpr double BELT_R0 = 0.70, BELT_R1 = 0.86;
constexpr double FALL_DUR = 4.5;               // 돌이 원반까지 감겨 드는 시간
constexpr double FALL_GAP = 0.35;              // 여러 개가 한꺼번에 떨어질 때 사이 시간
}  // namespace

void HoleEffects::SetBelt(int branches) {
    // 자리는 순서로 정해서 수가 바뀌어도 나머지 돌은 그대로
    const size_t n = static_cast<size_t>(std::clamp(branches, 0, BELT_MAX));
    size_t have = 0;
    for (const auto& r : rocks_) have += r.fall == kInBelt ? 1 : 0;
    for (auto it = rocks_.rbegin(); it != rocks_.rend() && have > n; ++it) {   // 줄었으면 나중 것부터 떨어뜨림
        if (it->fall != kInBelt) continue;
        it->fall = kPending;
        --have;
    }
    for (size_t i = have; i < n; ++i) {
        auto h = [&](int k) { return std::fmod(std::sin((i + 1) * 91.7 + k * 47.3) * 43758.5453, 1.0) * 0.5 + 0.5; };
        rocks_.push_back({BELT_R0 + (BELT_R1 - BELT_R0) * (h(1) * 0.7 + h(2) * 0.3), 2 * kPi * h(3), 0.6 + 0.8 * h(4), h(5), kInBelt});
    }
}

void HoleEffects::BeltPoint(double r, double phi, double incl, double& x, double& y, double& z) const {
    // 고리 면 (r, φ) → 하늘 좌표. 원반처럼 앞쪽이 φ = −90° 라서, φ 가 늘면 원반과 같은 쪽으로 돎.
    // 그림 y 는 아래가 + 이고, 앞쪽(z > 0)이 아래로 오게
    const double px = r * std::cos(phi), pz = -r * std::sin(phi), sy = pz * std::sin(incl);
    x = px * std::cos(BELT_NODE) - sy * std::sin(BELT_NODE);
    y = px * std::sin(BELT_NODE) + sy * std::cos(BELT_NODE);
    z = pz * std::cos(incl);
}

void HoleEffects::DrawBelt(double now, float bright) {
    const Rgb rock{0.80f, 0.82f, 0.90f}, hot{1.0f, 0.75f, 0.45f};
    for (auto it = rocks_.begin(); it != rocks_.end();) {
        Rock& k = *it;
        if (k.fall == kPending) k.fall = lastFall_ = std::max(now, lastFall_ + FALL_GAP);
        const double w = 0.11 * std::pow(BELT_R0 / k.r, 1.5);   // 라디안/초. 케플러 회전 (바깥이 느림)
        double x, y, z;
        Image im[2];
        if (k.fall == kInBelt || now < k.fall) {
            // 고리에 있는 돌: 작은 회색빛 점, 굴러가며 밝기가 조금씩 바뀜
            BeltPoint(k.r, k.phi0 + w * now, BELT_INCL, x, y, z);
            LensImages(x, y, z, im);
            const double tumble = 0.7 + 0.3 * std::sin(now * (1.5 + 2 * k.seed) + k.seed * 40);
            LensSplat(im, static_cast<float>((0.0045 + 0.003 * k.size) * scale_),
                      static_cast<float>(0.65 * tumble * k.size) * bright, rock);
            ++it;
            continue;
        }
        // 떨어지는 돌: 고리에서 원반 면으로 기울며 빨라지고 뜨거워지다 원반 안쪽에서 반짝 하고 사라짐
        const double u = (now - k.fall) / FALL_DUR;
        if (u >= 1.2) {
            it = rocks_.erase(it);
            continue;
        }
        const auto at = [&](double t, Image (&out)[2]) {
            t = std::clamp(t, 0.0, 1.0);
            const double e = 1 - (1 - t) * (1 - t);
            BeltPoint(k.r + (ISCO * 1.2 - k.r) * e, k.phi0 + w * k.fall + (w * FALL_DUR) * t + 2 * kPi * 1.3 * std::pow(t, 1.6),
                      BELT_INCL + (DISK_INCL_DEG * kPi / 180 - BELT_INCL) * t, x, y, z);
            LensImages(x, y, z, out);
        };
        const float hu = static_cast<float>(std::min(u, 1.0));
        const Rgb c{rock[0] + (hot[0] - rock[0]) * hu, rock[1] + (hot[1] - rock[1]) * hu, rock[2] + (hot[2] - rock[2]) * hu};
        const float sig = static_cast<float>(0.006 * scale_), amp = (0.5f + 0.9f * hu) * bright;
        at(u, im);
        if (u < 1) LensSplat(im, sig, amp, c);
        constexpr int kSeg = 64;   // 블랙홀 뒤에서는 렌즈 때문에 화면 속 움직임이 빨라 잘게 나눠야 곡선이 매끈함
        constexpr double kSpan = 0.09;   // 꼬리 길이 (떨어지는 시간 대비). 다 떨어진 뒤에는 꼬리가 뒤따라 빨려 듦
        Image cur[2];
        for (int j = 1; j <= kSeg; ++j) {
            at(u - kSpan * j / kSeg, cur);
            Streak(im, cur, sig * (0.8f - 0.35f * j / kSeg), 0.45f * amp * (1 - (j - 1.0f) / kSeg),
                   0.45f * amp * (1 - 1.0f * j / kSeg), c);
            im[0] = cur[0];
            im[1] = cur[1];
        }
        if (u >= 0.9) {   // 원반에 닿는 순간 반짝
            const double f = std::clamp(1 - std::abs(u - 1.02) / 0.13, 0.0, 1.0);
            at(1.0, im);
            LensSplat(im, static_cast<float>(0.03 * scale_), static_cast<float>(1.2 * f) * bright, hot);
        }
        ++it;
    }
}

void HoleEffects::Clear() {
    particles_.clear();
    spots_.clear();
    ambient_.clear();
    ambLastSet_ = false;
}

// ---------------- 빛 점 만들기 ----------------
void HoleEffects::ToPicture(double x, double y, float& px, float& py) const {
    // 원반 좌표 → 그림 좌표
    const double cr = std::cos(ROLL_DEG * kPi / 180), sr = std::sin(ROLL_DEG * kPi / 180);
    px = static_cast<float>((x * cr + y * sr) * scale_);
    py = static_cast<float>((-x * sr + y * cr) * scale_);
}

void HoleEffects::Splat(float px, float py, float sig, float amp, const Rgb& color) {
    if (amp <= 1e-3f || out_->size() >= kMaxSplats) return;
    out_->push_back({px, py, sig, amp, color[0], color[1], color[2], 0});
}

bool HoleEffects::Point(float rad, float phi, float amp, float sig, const Rgb& color, float lens, float lens2,
                        float& px, float& py) {
    // 블랙홀 뒤로 간 점은 검은 원에 가려지고, 대신 중력렌즈로 휜 상이 위쪽 빛 고리를 따라 넘어감.
    // lens2 > 0 이면 앞쪽에 있는 동안 검은 원 바로 아래에 생기는 가는 두 번째 상도 그림
    const double h = HORIZON;
    const double x = rad * std::cos(phi), ys = -rad * std::sin(phi);   // 원반 앞쪽은 φ = −90°
    const double y = ys * TILT;
    const bool hidden = ys < 0 && std::hypot(x, y) < h * 1.03;
    ToPicture(x, y, px, py);
    if (!hidden) Splat(px, py, sig, amp, color);
    const double rr = std::max(static_cast<double>(rad), 1e-3);
    const double back = std::clamp(-ys / rr * 1.6, 0.0, 1.0);
    if (lens > 0 && back > 0) {
        const double ri = h * 1.32 + (rad - h) * 0.3;
        const double ang = std::atan2(-std::abs(std::sin(phi)), std::cos(phi));
        float lx, ly;
        ToPicture(ri * std::cos(ang), ri * std::sin(ang), lx, ly);
        Splat(lx, ly, sig * 0.85f, static_cast<float>(amp * lens * back), color);
    }
    const double front = std::clamp(ys / rr * 1.6, 0.0, 1.0);
    if (lens2 > 0 && front > 0) {
        const double ri = h * 1.07;
        const double ang = std::atan2(std::abs(std::sin(phi)), std::cos(phi));
        float lx, ly;
        ToPicture(ri * std::cos(ang), ri * std::sin(ang), lx, ly);
        Splat(lx, ly, sig * 0.6f, static_cast<float>(amp * lens2 * front), color);
    }
    return hidden;
}

void HoleEffects::Build(double now, float scale, const Rgb& tint, std::vector<FxSplat>& out, Rgb& glow) {
    out.clear();
    glow = {0, 0, 0};
    out_ = &out;
    scale_ = scale;
    DrawAmbient(now, tint);   // 오늘의 빛은 시간을 쌓아 가므로 효과가 없어도 시각을 기록
    if (!Active()) return;
    DrawSStars(now, std::clamp(std::max({tint[0], tint[1], tint[2]}), 0.35f, 1.0f));
    DrawBelt(now, std::clamp(std::max({tint[0], tint[1], tint[2]}), 0.35f, 1.0f));
    DrawParticles(now, tint);
    const double g = DrawSpots(now, tint);
    if (g >= 0.01) {
        // 플레어가 밝을 때 주변 빛 고리와 원반 안쪽도 은은하게 밝아짐 (도플러 깜빡임을 따라감)
        const float k = static_cast<float>(std::min(g, 2.5) * 0.35);
        glow = {k * (tint[0] * 0.5f + 0.5f), k * (tint[1] * 0.5f + 0.5f), k * (tint[2] * 0.5f + 0.5f)};
    }
    out_ = nullptr;
}

void HoleEffects::DrawAmbient(double now, const Rgb& tint) {
    // 오늘의 빛: 원반 무늬처럼 케플러 회전(안쪽이 빠름)하며 천천히 안쪽으로 감겨 들다 안쪽 끝에서 사라짐.
    // 시간은 그리는 동안만 흐름 → 창에 가려져 있던 동안 들어온 빛은 다시 보일 때부터 돎
    const double dt = ambLastSet_ ? std::min(now - ambLast_, 0.5) : 0.0;
    ambLast_ = now;
    ambLastSet_ = true;
    const float sig = static_cast<float>(0.009 * scale_);
    for (auto& a : ambient_) {
        a.age += dt;
        const double u = a.age / a.dur;
        if (u < 0 || u >= 1) continue;   // 아직 들어오기 전이거나 다 감겨 듦
        const double rad = ISCO + (a.r0 - ISCO) * std::pow(1 - u, 1.2);
        const double w = SPIN_SPEED * std::pow(DiskIn() / rad, 1.5);   // 각속도 (라디안/초)
        a.phi += w * dt;
        const double env = Smooth(u / 0.06) * Smooth((1 - u) / 0.08);
        const double heat = 1 - (rad - ISCO) / std::max(a.r0 - ISCO, 1e-3);
        const Rgb col = Mix(tint, static_cast<float>(0.75 - 0.25 * heat), static_cast<float>(0.25 + 0.25 * heat));
        double fall = 1;
        for (int k = 0; k < AMBIENT_TRAIL; ++k, fall *= 0.8) {
            const double phi = a.phi - k * w * 0.12;   // 꼬리: 조금 전 위치들
            const double amp = 0.45 * a.bright * env * (0.6 + 0.8 * heat) * Doppler(phi, 0.3) * fall;
            float px, py;
            Point(static_cast<float>(rad), static_cast<float>(phi), static_cast<float>(amp), sig, col, 0.6f, 0, px, py);
        }
    }
    std::erase_if(ambient_, [](const Ambient& a) { return a.age >= a.dur; });
}

void HoleEffects::DrawParticles(double now, const Rgb& tint) {
    const double h = HORIZON;
    std::vector<Particle> keep;
    keep.reserve(particles_.size());
    for (auto& p : particles_) {
        const double age = now - p.start;
        if (age < 0) {
            keep.push_back(std::move(p));
            continue;
        }
        const double u = age / p.dur;
        if (u >= 1) continue;   // 지평선 앞에서 이미 다 사라짐
        double fall = 1;
        for (int k = 0; k < TRAIL; ++k, fall *= 0.9) {   // 머리부터 꼬리까지
            const double uk = u - k * TRAIL_STEP;
            if (uk < 0) break;
            const double f = uk * (PATH_N - 1);
            const int j0 = std::min(static_cast<int>(f), PATH_N - 2);
            const double a = f - j0;
            const double rad = p.rad[j0] + (p.rad[j0 + 1] - p.rad[j0]) * a;
            const double phi = p.phi[j0] + (p.phi[j0 + 1] - p.phi[j0]) * a;
            // 안쪽으로 올수록 뜨거워짐 (ISCO 에서 가장 밝음)
            const double heat = std::clamp((p.r0 - rad) / (p.r0 - ISCO), 0.0, 1.0);
            // ISCO 안쪽: 중력 적색편이로 붉어지고 어두워짐 (지평선에서 0)
            const double g = std::sqrt(std::clamp((rad - h * 0.97) / (ISCO - h * 0.97), 0.0, 1.0));
            const double amp = p.bright * Smooth(u / 0.08) * (0.6 + 1.1 * heat) * g * g * Doppler(phi, 0.3) * fall;
            const Rgb hot = Mix(tint, static_cast<float>(1 - 0.45 * heat), static_cast<float>(0.45 * heat));
            const float red = static_cast<float>(std::pow(g, 2.5));   // 밝기보다 먼저 붉어지게
            Rgb color;
            for (int c = 0; c < 3; ++c) color[c] = hot[c] * red + REDSHIFT_TINT[c] * (1 - red);
            const float sig = static_cast<float>((0.012 + 0.006 * std::clamp((rad - h) / (p.r0 - h), 0.0, 1.0)) * scale_);
            float px, py;
            const bool hidden = Point(static_cast<float>(rad), static_cast<float>(phi), static_cast<float>(amp), sig,
                                      color, 0.75f, 0, px, py);
            if (k == 0 && !hidden) Splat(px, py, sig * 3.5f, static_cast<float>(amp * 0.2), color);   // 머리 주변 번짐
        }
        keep.push_back(std::move(p));
    }
    particles_ = std::move(keep);
}

double HoleEffects::DrawSpots(double now, const Rgb& tint) {
    double glow = 0;
    std::vector<Spot> keep;
    const float sig = static_cast<float>(0.018 * scale_);
    for (const auto& s : spots_) {
        const double age = now - s.start;
        if (age < 0) {
            keep.push_back(s);
            continue;
        }
        if (age > s.dur) continue;
        keep.push_back(s);
        const double env = Smooth(age / 0.8) * std::min(1.0, (s.dur - age) / 2.0) * s.bright;
        double fall = 1, dop0 = 0;
        for (int k = 0; k < SPOT_TRAIL; ++k, fall *= 0.9) {
            const double phi = s.phi0 + 2 * kPi * age / s.period - k * SPOT_ARC;
            const double dop = Doppler(phi, 0.55);   // 다가올 때 밝고, 멀어질 때 어두움
            if (k == 0) dop0 = dop;
            const double amp = env * 2.0 * dop * fall;
            // 다가오는 쪽은 푸르게(청색편이), 멀어지는 쪽은 붉게(적색편이)
            const double shift = std::clamp(-std::cos(phi), -1.0, 1.0);
            constexpr float kShift[3] = {-0.25f, 0.0f, 0.3f};
            Rgb color;
            for (int c = 0; c < 3; ++c) {
                color[c] = std::clamp(tint[c] * 0.45f + 0.55f + static_cast<float>(shift) * kShift[c], 0.05f, 1.2f);
            }
            float px, py;
            const bool hidden = Point(static_cast<float>(s.r), static_cast<float>(phi), static_cast<float>(amp), sig,
                                      color, 1.3f, 0.9f, px, py);
            if (k == 0 && !hidden) Splat(px, py, sig * 4.0f, static_cast<float>(amp * 0.3), color);
        }
        glow += env * dop0;
    }
    spots_ = std::move(keep);
    return glow;
}

}  // namespace bh
