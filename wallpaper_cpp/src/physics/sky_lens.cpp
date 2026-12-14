#include "physics/sky_lens.h"

#include <algorithm>
#include <cmath>

#include "physics/blackhole_model.h"
#include "physics/constants.h"

namespace bh::phys {

SkyLens::SkyLens() {
    PhotonTable t = ComputePhotonTable();
    b_ = std::move(t.bgrid);
    a_ = std::move(t.defl);
}

bool SkyLens::Deflection(double b, double& a) const {
    if (b >= b_.back()) {   // 표보다 멀면 약한 렌즈
        a = 2.0 / b;
        return true;
    }
    const size_t j = std::upper_bound(b_.begin(), b_.end(), b) - b_.begin();
    if (j == 0 || std::isnan(a_[j - 1]) || std::isnan(a_[j])) return false;   // 빨려 들어감
    const double t = (b - b_[j - 1]) / (b_[j] - b_[j - 1]);
    a = a_[j - 1] + (a_[j] - a_[j - 1]) * t;
    return true;
}

bool SkyLens::SourceRatio(double b, double& k) const {
    double a = 0;
    if (b < 1e-9 || !Deflection(b, a)) return false;
    k = (b - LENS_A * a) / b;
    return true;
}

double SkyLens::ImageB(double beta) const {
    if (beta < 1e-9) return beta;
    double lo = B_CRIT * 1.001, hi = beta + LENS_A + 4;   // b − D·α(b) 는 고리 바깥에서 늘어남
    for (int i = 0; i < 60; ++i) {
        const double mid = 0.5 * (lo + hi);
        double a = 0;
        if (!Deflection(mid, a) || mid - LENS_A * a < beta) lo = mid;
        else hi = mid;
    }
    return hi;
}

std::vector<float> SkyLens::FactorTable(int n) const {
    std::vector<float> out(std::max(n, 2), 0.0f);
    float last = 0;
    for (size_t i = 1; i < out.size(); ++i) {
        const double u = static_cast<double>(i) / (out.size() - 1), b = B_CRIT / u;
        double a = 0;
        if (Deflection(b, a)) last = static_cast<float>(LENS_A * a / b);
        out[i] = last;   // 그림자 가장자리(빨려 들어감)는 바로 앞 값 (블랙홀 그림이 덮음)
    }
    return out;
}

}  // namespace bh::phys
