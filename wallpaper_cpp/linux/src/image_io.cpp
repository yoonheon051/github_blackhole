#include "image_io.h"

#include <cstdio>
#include <cstring>

namespace bh {
namespace {
void Put16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(v & 255);
    b.push_back(v >> 8);
}
void Put32(std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back((v >> (8 * i)) & 255);
}
}  // namespace

bool WriteBmp(const std::string& path, int w, int h, const std::vector<uint32_t>& bgra) {
    std::vector<uint8_t> head;
    const uint32_t pixBytes = static_cast<uint32_t>(w) * h * 4;
    // BITMAPFILEHEADER (14) + BITMAPINFOHEADER (40)
    Put16(head, 0x4D42);
    Put32(head, 54 + pixBytes);
    Put32(head, 0);
    Put32(head, 54);
    Put32(head, 40);
    Put32(head, static_cast<uint32_t>(w));
    Put32(head, static_cast<uint32_t>(-h));   // 음수 = 위에서 아래
    Put16(head, 1);
    Put16(head, 32);
    for (int i = 0; i < 6; ++i) Put32(head, 0);
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(head.data(), 1, head.size(), f) == head.size();
    ok = ok && std::fwrite(bgra.data(), 4, bgra.size(), f) == bgra.size();
    return std::fclose(f) == 0 && ok;
}

}  // namespace bh
