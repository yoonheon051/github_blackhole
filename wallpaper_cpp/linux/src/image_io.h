#pragma once
// 그림 파일 쓰기 (외부 라이브러리 없이)
#include <cstdint>
#include <string>
#include <vector>

namespace bh {

// BGRA(0xAARRGGBB), 위에서 아래 순서 → 32비트 BMP (Windows 판 스냅숏과 같은 모양)
bool WriteBmp(const std::string& path, int w, int h, const std::vector<uint32_t>& bgra);

}  // namespace bh
