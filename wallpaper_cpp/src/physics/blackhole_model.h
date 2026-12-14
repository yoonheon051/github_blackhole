#pragma once
// render.py 의 '무거운 계산'을 옮긴 것 (켤 때·크기나 자전이 바뀔 때만, GPU 와 무관)
//   PhotonTable   ← _photon_table   : 블랙홀 옆을 지나는 빛의 길 표
//   DiskTextures  ← _disk_textures  : 원반 무늬 표 (log r × 각도, 흐림 단계 5개)
//   BakeGeometry  ← BlackHoleRenderer._build : 픽셀마다 빛이 원반 어디에 닿는지
// 결과는 매 프레임 셰이더가 읽는 값들 (render.py 의 _SAVED 와 같은 것)
#include <atomic>
#include <vector>

namespace bh::phys {

struct PhotonTable {
    std::vector<double> bgrid;   // 충돌 변수 b (빛이 블랙홀 중심에서 얼마나 비켜 가는지)
    double dpsi = 0;             // 빛이 돈 각도 간격
    int nPsi = 0, nB = 0;
    std::vector<float> U;        // [psi][b] u = Rs/r. 빨려 들어간 빛 2, 빠져나간 빛 0
    std::vector<double> defl;    // b 마다 빛이 꺾인 각 (빠져나가지 못하면 NaN)
};
// 메모리에 계속 들고 있지 않도록 필요할 때 계산해서 돌려줌 (상주 메모리 최소. 계산은 수십~수백 ms)
PhotonTable ComputePhotonTable();

// 원반 무늬 한 장(layer 0/1): [단계 L][반지름 TEX_R][각도 TEX_P]
std::vector<float> ComputeDiskTexture(int layer);
// 위 결과를 프로세스에 한 번만 계산해 두고 씀 (2장 약 10MB, 스레드 안전). 장면을 다시 만들 때 다시 계산하지 않게
const std::vector<float>& DiskTexture(int layer);

struct HoleGeometry {
    int size = 0;          // 정사각형 한 변 (px)
    double scale = 1, spin = 0;
    // size*size 픽셀, 행 우선
    std::vector<float> dAmp;     // 원반 밝기 (DISK_GAIN 포함, 원반이 없으면 0)
    std::vector<float> dPhi;     // 원반 위 각도 (−90°: 앞쪽, +90°: 뒤쪽)
    std::vector<float> dOm;      // 케플러 회전 빠르기
    std::vector<float> texRow;   // 무늬 표의 행 = 단계 × TEX_R + 반지름 칸
    std::vector<float> shadow;   // 그림자
    std::vector<float> glow;     // 번짐 + 빛 고리
    std::vector<float> th;       // 화면 기준 각도 (고정 빛 색)
    std::vector<float> lensX, lensY;   // 이 픽셀에 보이는 별이 원래 있던 곳 (영역 좌표)
};

// size: 그림 크기(px), scale: 블랙홀 크기 비율, spin: 블랙홀 자전 빠르기 (0~1)
// cancel 이 true 가 되면 곧 멈추고 빈 그림(size 0)을 돌려줌 (화면이 없어졌을 때 기다리지 않게)
// fullLens: 별빛 휘기를 정사각형 가장자리에서 줄이지 않음 (정사각형 밖도 같은 렌즈로 그릴 때: 아인슈타인 고리, SkyLens)
HoleGeometry BakeGeometry(int size, double scale, double spin, const std::atomic<bool>* cancel = nullptr,
                          bool fullLens = false);

// 커 블랙홀 가장 안쪽 안정 궤도
double KerrIsco(double a);

}  // namespace bh::phys
