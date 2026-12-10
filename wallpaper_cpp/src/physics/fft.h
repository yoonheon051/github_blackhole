#pragma once
// 2의 거듭제곱 크기용 간단한 FFT (원반 무늬 표를 만들 때만 씀, 켤 때 한 번)
#include <complex>
#include <vector>

namespace bh::phys {

using cd = std::complex<double>;

// 제자리 1D FFT. inverse 면 1/n 까지 곱함 (numpy ifft 와 같음)
void Fft1d(cd* data, int n, int stride, bool inverse);

// rows × cols (행 우선) 2D FFT. 둘 다 2의 거듭제곱
void Fft2d(std::vector<cd>& a, int rows, int cols, bool inverse);

// numpy.fft.fftfreq(n) * n : 0, 1, ..., n/2-1, -n/2, ..., -1
inline double FftFreqInt(int i, int n) { return i < n / 2 ? i : i - n; }

}  // namespace bh::phys
