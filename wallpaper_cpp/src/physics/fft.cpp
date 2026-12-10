#include "physics/fft.h"

#include <utility>

#include "physics/constants.h"

namespace bh::phys {

void Fft1d(cd* data, int n, int stride, bool inverse) {
    // 비트 뒤집기 순서로 바꾼 뒤 나비 연산 (Cooley–Tukey)
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(data[i * stride], data[j * stride]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double ang = 2 * kPi / len * (inverse ? 1 : -1);
        const cd wl(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            cd w(1);
            for (int k = 0; k < len / 2; ++k) {
                cd& a = data[(i + k) * stride];
                cd& b = data[(i + k + len / 2) * stride];
                const cd t = b * w;
                b = a - t;
                a += t;
                w *= wl;
            }
        }
    }
    if (inverse) {
        for (int i = 0; i < n; ++i) data[i * stride] /= n;
    }
}

void Fft2d(std::vector<cd>& a, int rows, int cols, bool inverse) {
    for (int r = 0; r < rows; ++r) Fft1d(&a[static_cast<size_t>(r) * cols], cols, 1, inverse);
    for (int c = 0; c < cols; ++c) Fft1d(&a[c], rows, cols, inverse);
}

}  // namespace bh::phys
