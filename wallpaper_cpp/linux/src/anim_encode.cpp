#include "anim_encode.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

#include <webp/encode.h>
#include <webp/mux.h>

namespace bh {

RgbFrames Downscale(const RgbFrames& in, int ss) {
    if (ss <= 1) return in;
    RgbFrames out;
    out.w = in.w / ss;
    out.h = in.h / ss;
    const int area = ss * ss;
    for (const auto& f : in.frames) {
        std::vector<uint8_t> o(static_cast<size_t>(out.w) * out.h * 3);
        for (int y = 0; y < out.h; ++y) {
            for (int x = 0; x < out.w; ++x) {
                for (int c = 0; c < 3; ++c) {
                    int sum = 0;
                    for (int dy = 0; dy < ss; ++dy)
                        for (int dx = 0; dx < ss; ++dx)
                            sum += f[(static_cast<size_t>(y * ss + dy) * in.w + x * ss + dx) * 3 + c];
                    o[(static_cast<size_t>(y) * out.w + x) * 3 + c] = static_cast<uint8_t>((sum + area / 2) / area);
                }
            }
        }
        out.frames.push_back(std::move(o));
    }
    return out;
}

namespace {

struct ColorCount {
    uint8_t c[3];
    uint32_t n;
};

// median cut: 픽셀이 가장 많은 상자를, 가장 넓게 퍼진 색 축의 중앙(픽셀 수 기준)에서 둘로 나누기를 반복
std::vector<std::array<uint8_t, 3>> MedianCut(std::vector<uint32_t> px, int colors) {
    std::sort(px.begin(), px.end());
    std::vector<ColorCount> cs;
    for (size_t i = 0; i < px.size();) {
        size_t j = i;
        while (j < px.size() && px[j] == px[i]) ++j;
        cs.push_back({{static_cast<uint8_t>(px[i] >> 16), static_cast<uint8_t>(px[i] >> 8), static_cast<uint8_t>(px[i])},
                      static_cast<uint32_t>(j - i)});
        i = j;
    }
    struct Box {
        size_t lo, hi;
        uint64_t n;
    };
    auto count = [&](size_t lo, size_t hi) {
        uint64_t n = 0;
        for (size_t i = lo; i < hi; ++i) n += cs[i].n;
        return n;
    };
    std::vector<Box> boxes{{0, cs.size(), count(0, cs.size())}};
    while (static_cast<int>(boxes.size()) < colors) {
        int pick = -1;
        for (int i = 0; i < static_cast<int>(boxes.size()); ++i)
            if (boxes[i].hi - boxes[i].lo > 1 && (pick < 0 || boxes[i].n > boxes[pick].n)) pick = i;
        if (pick < 0) break;   // 더 나눌 상자가 없음 (색이 colors 개보다 적음)
        const Box b = boxes[pick];
        int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
        for (size_t i = b.lo; i < b.hi; ++i)
            for (int c = 0; c < 3; ++c) lo[c] = std::min<int>(lo[c], cs[i].c[c]), hi[c] = std::max<int>(hi[c], cs[i].c[c]);
        int axis = 0;
        for (int c = 1; c < 3; ++c)
            if (hi[c] - lo[c] > hi[axis] - lo[axis]) axis = c;
        std::sort(cs.begin() + b.lo, cs.begin() + b.hi, [axis](const ColorCount& p, const ColorCount& q) {
            return std::tie(p.c[axis], p.c[0], p.c[1], p.c[2]) < std::tie(q.c[axis], q.c[0], q.c[1], q.c[2]);
        });
        size_t m = b.lo;
        for (uint64_t acc = 0; m < b.hi - 1; ++m) {
            acc += cs[m].n;
            if (acc * 2 >= b.n) break;
        }
        m = std::clamp(m + 1, b.lo + 1, b.hi - 1);
        boxes[pick] = {b.lo, m, count(b.lo, m)};
        boxes.push_back({m, b.hi, count(m, b.hi)});
    }
    std::vector<std::array<uint8_t, 3>> pal;
    for (const Box& b : boxes) {
        double s[3] = {0, 0, 0};
        for (size_t i = b.lo; i < b.hi; ++i)
            for (int c = 0; c < 3; ++c) s[c] += static_cast<double>(cs[i].c[c]) * cs[i].n;
        std::array<uint8_t, 3> e{};
        for (int c = 0; c < 3; ++c) e[c] = static_cast<uint8_t>(std::lround(s[c] / std::max<uint64_t>(b.n, 1)));
        pal.push_back(e);
    }
    pal.resize(colors, {0, 0, 0});
    return pal;
}

// GIF 이미지 데이터: LZW 부호를 낮은 비트부터 채워 255 바이트 블록으로
class BlockWriter {
public:
    explicit BlockWriter(std::vector<uint8_t>& out) : out_(out) {}
    void Put(int code, int bits) {
        acc_ |= static_cast<uint32_t>(code) << nbits_;
        nbits_ += bits;
        for (; nbits_ >= 8; nbits_ -= 8, acc_ >>= 8) Byte(static_cast<uint8_t>(acc_));
    }
    void Finish() {
        if (nbits_ > 0) Byte(static_cast<uint8_t>(acc_));
        acc_ = 0;
        nbits_ = 0;
        Flush();
        out_.push_back(0);
    }

private:
    void Byte(uint8_t b) {
        block_[len_++] = b;
        if (len_ == 255) Flush();
    }
    void Flush() {
        if (!len_) return;
        out_.push_back(static_cast<uint8_t>(len_));
        out_.insert(out_.end(), block_, block_ + len_);
        len_ = 0;
    }
    std::vector<uint8_t>& out_;
    uint8_t block_[255];
    int len_ = 0, nbits_ = 0;
    uint32_t acc_ = 0;
};

void Lzw(const std::vector<uint8_t>& idx, std::vector<uint8_t>& out) {
    constexpr int kMin = 8, kClear = 1 << kMin, kEnd = kClear + 1, kHash = 1 << 13;
    // (앞 부호, 다음 색) → 부호. 세대 번호로 비워서 지울 때 표를 다시 채우지 않음
    std::vector<int32_t> keys(kHash);
    std::vector<int16_t> vals(kHash);
    std::vector<uint32_t> gen(kHash, 0);
    uint32_t g = 1;
    auto slot = [&](int32_t key) {
        size_t h = (static_cast<uint32_t>(key) * 2654435761u) >> 19;
        while (gen[h] == g && keys[h] != key) h = (h + 1) & (kHash - 1);
        return h;
    };
    out.push_back(kMin);
    BlockWriter bw(out);
    int size = kMin + 1, maxCode = kEnd;
    bw.Put(kClear, size);
    int cur = idx.empty() ? 0 : idx[0];
    for (size_t i = 1; i < idx.size(); ++i) {
        const int32_t key = (cur << 8) | idx[i];
        const size_t h = slot(key);
        if (gen[h] == g) {
            cur = vals[h];
            continue;
        }
        bw.Put(cur, size);
        ++maxCode;
        gen[h] = g;
        keys[h] = key;
        vals[h] = static_cast<int16_t>(maxCode);
        if (maxCode >= (1 << size)) ++size;
        if (maxCode == 4095) {
            bw.Put(kClear, size);
            ++g;
            size = kMin + 1;
            maxCode = kEnd;
        }
        cur = idx[i];
    }
    bw.Put(cur, size);
    bw.Put(kClear, size);
    bw.Put(kEnd, kMin + 1);
    bw.Finish();
}

void Le16(std::vector<uint8_t>& o, int v) {
    o.push_back(static_cast<uint8_t>(v & 255));
    o.push_back(static_cast<uint8_t>((v >> 8) & 255));
}

}  // namespace

std::vector<uint8_t> EncodeGif(const RgbFrames& in, int fps) {
    // 팔레트: 프레임 6장쯤에서 가로세로 한 칸씩 건너 뽑은 픽셀로
    const size_t n = in.frames.size();
    std::vector<uint32_t> sample;
    for (size_t fi = 0; fi < n; fi += std::max<size_t>(1, n / 6)) {
        const auto& f = in.frames[fi];
        for (int y = 0; y < in.h; y += 2)
            for (int x = 0; x < in.w; x += 2) {
                const uint8_t* p = &f[(static_cast<size_t>(y) * in.w + x) * 3];
                sample.push_back(static_cast<uint32_t>(p[0]) << 16 | static_cast<uint32_t>(p[1]) << 8 | p[2]);
            }
    }
    // 255색 + 투명색 하나 (둘째 장부터 앞 장과 같은 픽셀. 한 색이 길게 이어져 LZW 가 잘 줄임)
    constexpr int kClear = 255;
    auto pal = MedianCut(std::move(sample), kClear);
    pal.push_back({0, 0, 0});

    std::vector<uint8_t> o;
    const char head[] = "GIF89a";
    o.insert(o.end(), head, head + 6);
    Le16(o, in.w);
    Le16(o, in.h);
    o.push_back(0xF7);   // 전체 팔레트 256색
    o.push_back(0);
    o.push_back(0);
    for (const auto& e : pal) o.insert(o.end(), e.begin(), e.end());
    const uint8_t loop[] = {0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 3, 1, 0, 0, 0};
    o.insert(o.end(), loop, loop + sizeof(loop));   // 무한 반복

    const int delay = static_cast<int>(std::lround(1000.0 / fps)) / 10;
    std::vector<int16_t> cache(1u << 24, -1);   // 색 → 팔레트 번호 (가장 가까운 색, 디더링 없음)
    std::vector<uint8_t> idx(static_cast<size_t>(in.w) * in.h), prev, sub;
    for (const auto& f : in.frames) {
        for (size_t i = 0; i < idx.size(); ++i) {
            const uint8_t* p = &f[i * 3];
            const uint32_t key = static_cast<uint32_t>(p[0]) << 16 | static_cast<uint32_t>(p[1]) << 8 | p[2];
            int16_t& c = cache[key];
            if (c < 0) {
                int best = 0, bestD = 1 << 30;
                for (int k = 0; k < kClear; ++k) {
                    const int dr = p[0] - pal[k][0], dg = p[1] - pal[k][1], db = p[2] - pal[k][2];
                    const int d = dr * dr + dg * dg + db * db;
                    if (d < bestD) bestD = d, best = k;
                }
                c = static_cast<int16_t>(best);
            }
            idx[i] = static_cast<uint8_t>(c);
        }
        // 둘째 장부터는 앞 장과 달라진 사각형만, 그 안에서도 같은 픽셀은 투명 (앞 장이 그대로 남음, disposal 1)
        int x0 = 0, y0 = 0, x1 = in.w - 1, y1 = in.h - 1;
        if (!prev.empty()) {
            x0 = in.w, y0 = in.h, x1 = -1, y1 = -1;
            for (int y = 0; y < in.h; ++y)
                for (int x = 0; x < in.w; ++x) {
                    const size_t i = static_cast<size_t>(y) * in.w + x;
                    if (idx[i] == prev[i]) continue;
                    x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
            if (x1 < 0) x0 = y0 = x1 = y1 = 0;   // 같은 장: 한 점만
        }
        const int rw = x1 - x0 + 1, rh = y1 - y0 + 1;
        sub.resize(static_cast<size_t>(rw) * rh);
        for (int y = 0; y < rh; ++y)
            for (int x = 0; x < rw; ++x) {
                const size_t i = static_cast<size_t>(y + y0) * in.w + x0 + x;
                sub[static_cast<size_t>(y) * rw + x] = !prev.empty() && idx[i] == prev[i] ? kClear : idx[i];
            }
        const uint8_t gce[] = {0x21, 0xF9, 4, static_cast<uint8_t>(1 << 2 | (prev.empty() ? 0 : 1))};
        o.insert(o.end(), gce, gce + 4);
        Le16(o, delay);
        o.push_back(kClear);
        o.push_back(0);
        o.push_back(0x2C);
        Le16(o, x0);
        Le16(o, y0);
        Le16(o, rw);
        Le16(o, rh);
        o.push_back(0);
        Lzw(sub, o);
        prev.swap(idx);
        idx.resize(prev.size());
    }
    o.push_back(0x3B);
    return o;
}

bool EncodeWebp(const RgbFrames& in, int fps, std::vector<uint8_t>& out, std::string& err) {
    WebPAnimEncoderOptions eo;
    WebPConfig cfg;
    if (!WebPAnimEncoderOptionsInit(&eo) || !WebPConfigInit(&cfg)) {
        err = "libwebp 버전이 맞지 않음";
        return false;
    }
    eo.anim_params.loop_count = 0;
    eo.anim_params.bgcolor = 0;
    eo.kmin = 3;   // 손실 압축의 키 프레임 간격 (gif2webp 기본값)
    eo.kmax = 5;
    cfg.quality = 90;
    cfg.method = 6;
    WebPAnimEncoder* enc = WebPAnimEncoderNew(in.w, in.h, &eo);
    if (!enc) {
        err = "WebP 인코더를 만들지 못함";
        return false;
    }
    const int dur = static_cast<int>(std::lround(1000.0 / fps));
    int ts = 0;
    bool ok = true;
    for (const auto& f : in.frames) {
        WebPPicture pic;
        WebPPictureInit(&pic);
        pic.width = in.w;
        pic.height = in.h;
        pic.use_argb = 1;
        ok = WebPPictureImportRGB(&pic, f.data(), in.w * 3) && WebPAnimEncoderAdd(enc, &pic, ts, &cfg);
        WebPPictureFree(&pic);
        if (!ok) break;
        ts += dur;
    }
    WebPData data;
    WebPDataInit(&data);
    ok = ok && WebPAnimEncoderAdd(enc, nullptr, ts, nullptr) && WebPAnimEncoderAssemble(enc, &data);
    if (ok) out.assign(data.bytes, data.bytes + data.size);
    else err = std::string("WebP 만들기 실패: ") + (WebPAnimEncoderGetError(enc) ? WebPAnimEncoderGetError(enc) : "?");
    WebPDataClear(&data);
    WebPAnimEncoderDelete(enc);
    return ok;
}

}  // namespace bh
