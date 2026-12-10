#include "image_io.h"

#include <cstdio>
#include <cstring>

#include <zlib.h>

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

namespace {
void PutBe32(std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 3; i >= 0; --i) b.push_back((v >> (8 * i)) & 255);
}
void Chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    PutBe32(out, static_cast<uint32_t>(data.size()));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    PutBe32(out, static_cast<uint32_t>(crc32(0, out.data() + start, static_cast<uInt>(out.size() - start))));
}
}  // namespace

bool WritePng(const std::string& path, int w, int h, const std::vector<uint32_t>& bgra) {
    // 줄마다 필터 0 + RGB
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(h) * (1 + w * 3));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        for (int x = 0; x < w; ++x) {
            const uint32_t p = bgra[static_cast<size_t>(y) * w + x];
            raw.push_back((p >> 16) & 255);
            raw.push_back((p >> 8) & 255);
            raw.push_back(p & 255);
        }
    }
    uLongf zlen = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> z(zlen);
    if (compress2(z.data(), &zlen, raw.data(), static_cast<uLong>(raw.size()), 6) != Z_OK) return false;
    z.resize(zlen);

    std::vector<uint8_t> out = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};   // PNG 서명
    std::vector<uint8_t> ihdr;
    PutBe32(ihdr, static_cast<uint32_t>(w));
    PutBe32(ihdr, static_cast<uint32_t>(h));
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});   // 8비트, RGB
    Chunk(out, "IHDR", ihdr);
    Chunk(out, "IDAT", z);
    Chunk(out, "IEND", {});
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(out.data(), 1, out.size(), f) == out.size();
    return std::fclose(f) == 0 && ok;
}

}  // namespace bh
