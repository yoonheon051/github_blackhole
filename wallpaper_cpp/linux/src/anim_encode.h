#pragma once
// 움직이는 그림 파일 만들기 (프로필 이미지용): RGB 프레임 → GIF / WebP 바이트
//   GIF : 모든 프레임이 같은 팔레트 (median cut 255색 + 투명색, 디더링 없음 → 깜빡이지 않음), 무한 반복.
//         둘째 장부터는 앞 장과 달라진 사각형만, 그 안에서 바뀌지 않은 픽셀은 투명
//   WebP: 손실 압축 (quality 90, method 6), 무한 반복. 색 제한이 없어 원반의 빛이 매끈함
#include <cstdint>
#include <string>
#include <vector>

namespace bh {

// RGB 프레임 (위에서 아래, 한 줄 = w × 3 바이트)
struct RgbFrames {
    int w = 0, h = 0;
    std::vector<std::vector<uint8_t>> frames;
};

// ss × ss 칸 평균으로 줄이기 (반올림. 계단 없이 부드럽게)
RgbFrames Downscale(const RgbFrames& in, int ss);

// 한 장 보여 주는 시간 = round(1000 / fps) ms (GIF 는 1/100 초 단위로 버림)
std::vector<uint8_t> EncodeGif(const RgbFrames& in, int fps);
bool EncodeWebp(const RgbFrames& in, int fps, std::vector<uint8_t>& out, std::string& err);

}  // namespace bh
