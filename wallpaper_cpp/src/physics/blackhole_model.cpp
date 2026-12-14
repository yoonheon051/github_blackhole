#include "physics/blackhole_model.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>

#include "physics/constants.h"
#include "physics/disk_noise_data.h"
#include "physics/fft.h"

namespace bh::phys {
namespace {

inline double Smooth01(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

// numpy.interp(x, xp, fp=0..n-1): xp 안에서의 '소수 칸 번호'. 범위 밖은 끝 값
double InterpIndex(const std::vector<double>& xp, double x) {
    if (x <= xp.front()) return 0;
    if (x >= xp.back()) return static_cast<double>(xp.size() - 1);
    const size_t j = static_cast<size_t>(std::upper_bound(xp.begin(), xp.end(), x) - xp.begin());   // xp[j-1] <= x < xp[j]
    return (j - 1) + (x - xp[j - 1]) / (xp[j] - xp[j - 1]);
}

// numpy.interp(x, xp, fp)
double Interp(const std::vector<double>& xp, const std::vector<double>& fp, double x) {
    if (x <= xp.front()) return fp.front();
    if (x >= xp.back()) return fp.back();
    const size_t j = static_cast<size_t>(std::upper_bound(xp.begin(), xp.end(), x) - xp.begin());
    const double t = (x - xp[j - 1]) / (xp[j] - xp[j - 1]);
    return fp[j - 1] + (fp[j] - fp[j - 1]) * t;
}

// numpy.gradient (2D, 행·열 방향): 안쪽은 중앙 차분, 가장자리는 한쪽 차분
template <class T>
void Gradient(const std::vector<T>& f, int n, std::vector<T>& gy, std::vector<T>& gx) {
    gy.resize(f.size());
    gx.resize(f.size());
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const size_t i = static_cast<size_t>(y) * n + x;
            if (y == 0) gy[i] = f[i + n] - f[i];
            else if (y == n - 1) gy[i] = f[i] - f[i - n];
            else gy[i] = (f[i + n] - f[i - n]) / 2.0;
            if (x == 0) gx[i] = f[i + 1] - f[i];
            else if (x == n - 1) gx[i] = f[i] - f[i - 1];
            else gx[i] = (f[i + 1] - f[i - 1]) / 2.0;
        }
    }
}

// 주기 경계 가우시안 흐림 (render.py 의 FFT 흐림과 같은 것: 표준편차 sig 픽셀)
std::vector<double> GaussianBlurWrap(const std::vector<double>& src, int n, double sig) {
    const int rad = static_cast<int>(std::ceil(sig * 4));
    std::vector<double> k(2 * rad + 1);
    double ks = 0;
    for (int i = -rad; i <= rad; ++i) ks += k[i + rad] = std::exp(-0.5 * i * i / (sig * sig));
    for (auto& v : k) v /= ks;
    // 경계를 넘는 자리를 미리 펼쳐 두고(나머지 연산 없이), 세로 흐림은 줄 단위로 더해서 메모리를 차례로 읽음.
    // 더하는 순서는 한 칸씩 계산하던 때와 같아서 결과는 비트까지 같음 (864px 에서 흐림 약 13배 빠름)
    const int span = n + 2 * rad;
    std::vector<int> idx(span);
    for (int i = 0; i < span; ++i) idx[i] = (((i - rad) % n) + n) % n;
    std::vector<double> tmp(src.size()), out(src.size(), 0.0), row(span);
    for (int y = 0; y < n; ++y) {
        const double* s = &src[static_cast<size_t>(y) * n];
        for (int i = 0; i < span; ++i) row[i] = s[idx[i]];
        double* t = &tmp[static_cast<size_t>(y) * n];
        for (int x = 0; x < n; ++x) {
            double acc = 0;
            for (int i = 0; i <= 2 * rad; ++i) acc += k[i] * row[x + i];
            t[x] = acc;
        }
    }
    for (int y = 0; y < n; ++y) {
        double* o = &out[static_cast<size_t>(y) * n];
        for (int i = 0; i <= 2 * rad; ++i) {
            const double* t = &tmp[static_cast<size_t>(idx[y + i]) * n];
            const double w = k[i];
            for (int x = 0; x < n; ++x) o[x] += w * t[x];
        }
    }
    return out;
}

// 자전하는 블랙홀(커 블랙홀)의 그림자 모양을 흉내 내는 좌표 비틀기 (render.py _kerr_warp)
void KerrWarp(double X, double Y, double a, bool flatten, double& ox, double& oy) {
    const double bPro = (6 * std::cos(std::acos(-a) / 3) - a) / 2;   // 같은 방향 빛 (왼쪽 끝)
    const double bRet = (6 * std::cos(std::acos(a) / 3) + a) / 2;    // 반대 방향 빛 (오른쪽 끝)
    const double xc = (bRet - bPro) / 2, hw = (bRet + bPro) / 2;
    const double Xs = (X - xc) * (B_CRIT / hw);
    const double rho = std::hypot(Xs, Y) + 1e-6;
    double f = 1.0;
    if (flatten) {
        const double c = std::abs(Xs) / rho, s = std::abs(Y) / rho;
        const double q = std::clamp(-Xs / rho, 0.0, 1.0);
        const double p = 2.0 + 3.0 * a * q * q;
        f = std::pow(std::pow(c, p) + std::pow(s, p), 1 / p);
    }
    const double r = std::hypot(X, Y) / (4 * B_CRIT);
    const double k = std::exp(-r * r);
    ox = X + (Xs * f - X) * k;
    oy = Y + (Y * f - Y) * k;
}

}  // namespace

PhotonTable ComputePhotonTable() {
    // 슈바르츠실트 블랙홀의 빛 궤도 방정식 u'' = -u + 1.5 u² 를 RK4 로 풂
    PhotonTable t;
    auto linspace = [&](double a, double b, int n, bool endpoint) {
        const double step = (b - a) / (endpoint ? n - 1 : n);
        for (int i = 0; i < n; ++i) t.bgrid.push_back(a + step * i);
    };
    linspace(0.01, 2.5, 250, false);
    linspace(2.5, 2.8, 900, false);
    linspace(2.8, 8.0, 700, false);
    for (int i = 0; i < 500; ++i) t.bgrid.push_back(8.0 * std::pow(300.0 / 8.0, i / 499.0));   // geomspace

    t.nB = static_cast<int>(t.bgrid.size());
    t.nPsi = 1700;
    t.dpsi = 3 * kPi / (t.nPsi - 1);
    t.U.assign(static_cast<size_t>(t.nPsi) * t.nB, 0.0f);
    t.defl.assign(t.nB, std::numeric_limits<double>::quiet_NaN());
    const double h = t.dpsi;
    auto f = [](double q) { return -q + 1.5 * q * q; };
    for (int j = 0; j < t.nB; ++j) {
        double u = 0, v = 1.0 / t.bgrid[j];
        bool dead = false, gone = false;
        for (int k = 1; k < t.nPsi; ++k) {
            const double k1u = v, k1v = f(u);
            const double k2u = v + 0.5 * h * k1v, k2v = f(u + 0.5 * h * k1u);
            const double k3u = v + 0.5 * h * k2v, k3v = f(u + 0.5 * h * k2u);
            const double k4u = v + h * k3v, k4v = f(u + h * k3u);
            const double uPrev = u;
            u = u + h / 6 * (k1u + 2 * k2u + 2 * k3u + k4u);
            v = v + h / 6 * (k1v + 2 * k2v + 2 * k3v + k4v);
            dead |= u > 1.0;
            if (u < 0 && !dead && !gone) {   // 다시 무한히 멀어진 각도 (꺾인 각 = psi_end − π)
                t.defl[j] = (k - 1) * h + h * uPrev / (uPrev - u) - kPi;
                gone = true;
            }
            if (dead) u = 2.0;
            else if (gone) u = 0.0;
            if (dead || gone) v = 0.0;
            t.U[static_cast<size_t>(k) * t.nB + j] = static_cast<float>(u);
        }
    }
    return t;
}

std::vector<float> ComputeDiskTexture(int layer) {
    // 반지름 방향으론 가늘고 원 둘레 방향으론 길게 늘어난 결. 멀리서 납작하게 보이는 곳에서 계단이 생기지 않게
    // 흐리게 한 단계들도 같이 만듦 (render.py _disk_textures)
    // 흰 노이즈를 거른 결과는 Python(numpy 난수)이 만든 낮은 주파수 성분을 그대로 씀 → 무늬가 Python 판과 같음
    const int R = TEX_R, P = TEX_P, N = R * P;
    static_assert(TEX_R == 256 && TEX_P == 1024, "disk_noise_data.h 를 gen_disk_noise.py 로 다시 만들 것");
    auto field = [&](int which) {
        std::vector<cd> a(N);
        const float* s = &noise::kSpectrum[static_cast<size_t>(layer * 2 + which) * noise::NR * noise::NC * 2];
        for (int i = 0; i < noise::NR; ++i) {
            const int r = i <= noise::KR ? i : R - (noise::NR - i);
            for (int j = 0; j < noise::NC; ++j) {
                const int p = j <= noise::KP ? j : P - (noise::NC - j);
                const float* v = &s[(static_cast<size_t>(i) * noise::NC + j) * 2];
                a[static_cast<size_t>(r) * P + p] = cd(v[0], v[1]);
            }
        }
        Fft2d(a, R, P, true);
        std::vector<double> out(N);
        double mean = 0, sq = 0;
        for (int i = 0; i < N; ++i) mean += out[i] = a[i].real();
        mean /= N;
        for (double v : out) sq += (v - mean) * (v - mean);
        const double sd = std::sqrt(sq / N);
        for (double& v : out) v /= sd;
        return out;
    };
    const std::vector<double> streak = field(0);   // 굵고 부드러운 빛의 길
    const std::vector<double> clump = field(1);    // 큰 덩어리
    std::vector<double> tex(N);
    double mean = 0;
    for (int i = 0; i < N; ++i) {
        mean += tex[i] = std::max(1.0 + 0.22 * streak[i], 0.35) * std::max(1.0 + 0.28 * clump[i], 0.5);
    }
    mean /= N;
    std::vector<cd> F(N);
    for (int i = 0; i < N; ++i) F[i] = tex[i] / mean - 1.0;
    Fft2d(F, R, P, false);

    std::vector<float> out(static_cast<size_t>(TEX_LEVELS) * N);
    std::vector<cd> L(N);
    for (int lv = 0; lv < TEX_LEVELS; ++lv) {
        const double s = lv == 0 ? 0.0 : 0.7 * std::pow(2.0, lv - 1);
        const double c = -0.5 * (2 * kPi * s) * (2 * kPi * s);
        for (int r = 0; r < R; ++r) {
            const double fr = FftFreqInt(r, R) / R;
            for (int p = 0; p < P; ++p) {
                const double fp = FftFreqInt(p, P) / P;
                const size_t i = static_cast<size_t>(r) * P + p;
                L[i] = F[i] * std::exp(c * (fr * fr + fp * fp));
            }
        }
        Fft2d(L, R, P, true);
        for (int i = 0; i < N; ++i) out[static_cast<size_t>(lv) * N + i] = static_cast<float>(L[i].real());
    }
    return out;
}

const std::vector<float>& DiskTexture(int layer) {
    static std::once_flag once[2];
    static std::vector<float> tex[2];
    const int k = layer ? 1 : 0;
    std::call_once(once[k], [k] { tex[k] = ComputeDiskTexture(k); });
    return tex[k];
}

double KerrIsco(double a) {
    const double z1 = 1 + std::cbrt(1 - a * a) * (std::cbrt(1 + a) + std::cbrt(1 - a));
    const double z2 = std::sqrt(3 * a * a + z1 * z1);
    return 3 + z2 - std::sqrt((3 - z1) * (3 + z1 + 2 * z2));
}

HoleGeometry BakeGeometry(int size, double scale, double spin, const std::atomic<bool>* cancel, bool fullLens) {
    // 화면의 각 픽셀에서 빛을 거꾸로 쏘아 블랙홀 옆을 휘어 가는 길을 따라가고, 그 빛이 강착원반의 어디에 닿는지 계산
    // (render.py BlackHoleRenderer._build 를 그대로 옮김)
    const int n = size;
    const size_t N = static_cast<size_t>(n) * n;
    const double c = (n - 1) / 2.0;
    const double cr = std::cos(ROLL_DEG * kPi / 180), sr = std::sin(ROLL_DEG * kPi / 180);
    const double rs = HORIZON / B_CRIT;   // 슈바르츠실트 반지름 (창 반지름 대비)
    const double rIn = R_IN * std::pow(KerrIsco(spin) / 6.0, 0.6);
    const double pxB = 1.0 / (c * scale * rs);   // 한 픽셀이 b 로 얼마인지
    const double rOut = 1.0 / rs;
    const double inc = DISK_INCL_DEG * kPi / 180, si = std::sin(inc), ci = std::cos(inc);
    const double uIn = 1.0 / rIn, uOut = 1.0 / rOut;
    // 취소되면 빈 그림(size 0)을 돌려줌. 한 줄·한 단계마다 확인해서 큰 그림도 수십 ms 안에 멈춤
    const auto stopped = [cancel] { return cancel && cancel->load(std::memory_order_relaxed); };
    const PhotonTable T = ComputePhotonTable();   // 굽기가 끝나면 해제됨
    if (stopped()) return {};

    HoleGeometry g;
    g.size = n;
    g.scale = scale;
    g.spin = spin;

    std::vector<double> bSh(N), alpha(N), frameEdge(N), pxv(N), pyv(N), psi1(N), j0v(N), cbv(N);
    g.th.resize(N);
    for (int yy = 0; yy < n; ++yy) {
        if (stopped()) return {};
        for (int xx = 0; xx < n; ++xx) {
            const size_t i = static_cast<size_t>(yy) * n + xx;
            const double px = (xx - c) / c / scale, py = (yy - c) / c / scale;
            const double x = px * cr - py * sr;
            const double yUp = -(px * sr + py * cr);   // 위쪽이 +
            double X = x / rs, Y = yUp / rs;
            double bs = std::hypot(X, Y);   // 그림자·별빛 휘기용
            if (spin > 1e-3) {   // 자전하면 그림자가 한쪽으로 납작해지고 원반 안쪽 끝이 더 가까이 붙음
                double wx, wy;
                KerrWarp(X, Y, spin, true, wx, wy);
                bs = std::hypot(wx, wy);
                KerrWarp(X, Y, spin, false, wx, wy);
                X = wx;
                Y = wy;
            }
            const double b = std::hypot(X, Y);
            alpha[i] = std::atan2(Y, X);
            bSh[i] = bs;
            g.th[i] = static_cast<float>(std::atan2(-yUp, x));
            pxv[i] = px;
            pyv[i] = py;
            frameEdge[i] = std::clamp((1.0 - std::max(std::abs(px), std::abs(py)) * scale) / 0.08, 0.0, 1.0);
            const double fb = InterpIndex(T.bgrid, b);
            const int j0 = std::clamp(static_cast<int>(fb), 0, T.nB - 2);
            j0v[i] = j0;
            cbv[i] = fb - j0;
            psi1[i] = std::atan2(std::sin(alpha[i]) * ci, si) + kPi / 2;   // 빛이 원반 면을 처음 지나는 각도
        }
    }

    // 1번째: 바로 보이는 원반, 2·3번째: 블랙홀을 돌아온 빛
    std::vector<double> cov[3], rr[3], phi[3];
    std::vector<double> u(N), gy, gx;
    for (int k = 0; k < 3; ++k) {
        if (stopped()) return {};
        rr[k].resize(N);
        phi[k].resize(N);
        cov[k].resize(N);
        for (size_t i = 0; i < N; ++i) {
            const double psi = psi1[i] + k * kPi;
            const double fk = psi / T.dpsi;
            const int k0 = std::clamp(static_cast<int>(fk), 0, T.nPsi - 2);
            const double a = fk - k0;
            const int j0 = static_cast<int>(j0v[i]);
            const double cb = cbv[i];
            auto U = [&](int p, int bj) { return static_cast<double>(T.U[static_cast<size_t>(p) * T.nB + bj]); };
            u[i] = U(k0, j0) * (1 - a) * (1 - cb) + U(k0 + 1, j0) * a * (1 - cb) + U(k0, j0 + 1) * (1 - a) * cb +
                   U(k0 + 1, j0 + 1) * a * cb;
            rr[k][i] = 1.0 / std::max(u[i], 1e-4);
            const double dx = std::sin(psi) * std::cos(alpha[i]);
            const double dv = std::sin(psi) * std::sin(alpha[i]) * si - std::cos(psi) * ci;
            phi[k][i] = std::atan2(dv, dx);   // 원반 위 각도 (−90°: 앞쪽, +90°: 뒤쪽)
        }
        Gradient(u, n, gy, gx);
        for (size_t i = 0; i < N; ++i) {
            const double gg = std::hypot(gx[i], gy[i]) + 1e-5;
            cov[k][i] = Smooth01((uIn - u[i]) / gg + 0.5) * Smooth01((u[i] - uOut) / gg + 0.5) * frameEdge[i];
        }
    }

    // 원반은 불투명: 앞에서 먼저 닿은 빛이 뒤의 것을 가림
    auto prof = [&](double r, double ph) {   // 안쪽 끝이 밝고 바깥으로 갈수록 어두워짐. 다가오는 왼쪽이 조금 밝음
        const double fade = std::pow(std::clamp((rOut - r) / (rOut * 0.3), 0.0, 1.0), 1.2);
        return std::pow(rIn / std::max(r, rIn), 0.4) * fade * (1.0 + DOPPLER * -std::cos(ph));
    };
    std::vector<double> diskAmp(N), rD(N), phiD(N), wsum(N);
    for (size_t i = 0; i < N; ++i) {
        double vis = 1, best = -1, ws = 0, amp = 0;
        int dom = 0;
        for (int k = 0; k < 3; ++k) {
            const double w = cov[k][i] * vis;
            vis *= 1 - cov[k][i];
            if (w > best) {
                best = w;
                dom = k;
            }
            ws += w;
            amp += w * prof(rr[k][i], phi[k][i]);
        }
        wsum[i] = ws;
        diskAmp[i] = amp;
        rD[i] = rr[dom][i];
        phiD[i] = phi[dom][i];
    }

    // 무늬 표에서 읽을 위치 (반지름 칸은 고정, 각도 칸은 매 프레임 회전)
    const double lr0 = std::log(rIn), lr1 = std::log(rOut);
    std::vector<double> rho(N);
    for (size_t i = 0; i < N; ++i) rho[i] = std::log(std::clamp(rD[i], rIn, rOut));
    Gradient(rho, n, gy, gx);
    std::vector<double> cR(N);
    for (size_t i = 0; i < N; ++i) cR[i] = std::hypot(gx[i], gy[i]) / ((lr1 - lr0) / TEX_R);
    std::vector<cd> ez(N), gzy, gzx;
    for (size_t i = 0; i < N; ++i) ez[i] = std::polar(1.0, phiD[i]);
    Gradient(ez, n, gzy, gzx);

    g.dAmp.resize(N);
    g.dPhi.resize(N);
    g.dOm.resize(N);
    g.texRow.resize(N);
    for (size_t i = 0; i < N; ++i) {
        const double cP = std::hypot(std::abs(gzx[i]), std::abs(gzy[i])) / (2 * kPi / TEX_P);
        const double lvl = std::clamp(std::nearbyint(std::log2(std::max(std::max(cR[i], cP * 0.7), 1.0))), 0.0,
                                      static_cast<double>(TEX_LEVELS - 1));
        const double ri =
            std::clamp(std::nearbyint((rho[i] - lr0) / (lr1 - lr0) * (TEX_R - 1)), 0.0, static_cast<double>(TEX_R - 1));
        const double amp = DISK_GAIN * diskAmp[i];
        const bool dyn = amp > 0.002;   // 원반이 보이는 픽셀
        g.dAmp[i] = dyn ? static_cast<float>(amp) : 0.0f;
        g.dPhi[i] = static_cast<float>(phiD[i]);
        g.dOm[i] = static_cast<float>(std::pow(rIn / std::max(rD[i], rIn), 1.5));   // 안쪽일수록 빨리 돎
        g.texRow[i] = static_cast<float>(lvl * TEX_R + ri);
    }

    // 가는 빛 고리 + 그림자 + 원반 둘레의 은은한 번짐
    const double sig = std::max(2.0, 0.05 * c * scale);
    if (stopped()) return {};
    const std::vector<double> blur = GaussianBlurWrap(diskAmp, n, sig);
    g.shadow.resize(N);
    g.glow.resize(N);
    for (size_t i = 0; i < N; ++i) {
        const double z = (bSh[i] - B_CRIT * 1.004) / (pxB * 0.9);
        const double photon = 0.6 * std::exp(-z * z) * (1 - wsum[i]);
        const double core = Smooth01((B_CRIT - bSh[i]) / pxB + 0.5);
        const double hq = std::clamp(1 - (bSh[i] - B_CRIT) / 1.2, 0.0, 1.0);
        const double halo = bSh[i] > B_CRIT ? 0.6 * hq * hq : 0.0;
        const double sh = std::max(core, halo);
        const double gl = (GLOW * std::max(blur[i], 0.0) + photon) * frameEdge[i];
        const bool keep = g.dAmp[i] > 0 || sh > 0.002 || gl > 0.002;   // render.py 의 act 픽셀만
        g.shadow[i] = keep ? static_cast<float>(sh) : 0.0f;
        g.glow[i] = keep ? static_cast<float>(gl) : 0.0f;
    }

    // 뒤쪽 별빛이 휘는 지도: 이 픽셀에 보이는 별은 원래 어디에 있던 별인지
    std::vector<double> defl0(T.defl.size());
    for (size_t j = 0; j < defl0.size(); ++j) defl0[j] = std::isnan(T.defl[j]) ? 0.0 : T.defl[j];
    g.lensX.resize(N);
    g.lensY.resize(N);
    for (int yy = 0; yy < n; ++yy) {
        if (stopped()) return {};
        for (int xx = 0; xx < n; ++xx) {
            const size_t i = static_cast<size_t>(yy) * n + xx;
            const double dfl = Interp(T.bgrid, defl0, bSh[i]);
            const double win = std::hypot(pxv[i], pyv[i]) * scale;   // 그림 중심에서 거리 (가장자리 1)
            const double fade = fullLens ? 1.0 : Smooth01((1.0 - win) / 0.45);
            const double ratio = bSh[i] > B_CRIT * 1.01 ? 1.0 - LENS_A * dfl * fade / std::max(bSh[i], 1e-3) : 1.0;
            g.lensX[i] = static_cast<float>(c + (xx - c) * ratio);
            g.lensY[i] = static_cast<float>(c + (yy - c) * ratio);
        }
    }
    return g;
}

}  // namespace bh::phys
