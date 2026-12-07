"""README 용 미리보기 이미지 생성 (docs/hero.png, docs/colors/*.png)

실행: python tools/make_previews.py
"""
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
import blackhole as b  # noqa: E402
import triggers as tg  # noqa: E402

np = b.np
OUT = os.path.join(ROOT, "docs")
os.makedirs(os.path.join(OUT, "colors"), exist_ok=True)


def save_png(path, rgb):
    h, w, _ = rgb.shape
    raw = b"".join(b"\x00" + rgb[y].tobytes() for y in range(h))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)


def render(w_out, h_out, size, scale, tint, t=1.3):
    w, h = max(w_out, size), max(h_out, size)   # 블랙홀 영역이 다 들어가게 크게 그린 뒤 가운데를 자름
    cx, cy = w // 2, h // 2
    bg, glow = b.make_space_background(w, h, cx, cy, size / 2 * b.HORIZON)
    bg = np.clip(bg + glow[..., None] * np.array(tint[::-1], np.float32), 0, 1)   # BGR
    r = b.BlackHoleRenderer(size, scale)
    B, G, R, a = r.compute(t, tint)
    x0, y0 = cx - size // 2, cy - size // 2
    region = bg[y0:y0 + size, x0:x0 + size].reshape(-1, 3).copy()
    px = np.stack([B, G, R], 1) + (1 - a)[:, None] * region[r.act]
    region[r.act] = px
    bg[y0:y0 + size, x0:x0 + size] = region.reshape(size, size, 3)
    ox, oy = (w - w_out) // 2, (h - h_out) // 2
    bg = bg[oy:oy + h_out, ox:ox + w_out]
    return np.ascontiguousarray((np.clip(bg[..., ::-1], 0, 1) * 255).astype(np.uint8))   # RGB


save_png(os.path.join(OUT, "hero.png"), render(1200, 560, 640, 0.86, tg.lang_tint("Python")))

langs = ["(기본)", "Python", "Kotlin", "Java", "JavaScript", "TypeScript", "Dart", "HTML", "CSS",
         "C", "C++", "C#", "Go", "Rust", "Swift", "Shell", "Jupyter Notebook", "Vue"]
for lang in langs:
    tint = tg.DEFAULT_TINT if lang == "(기본)" else tg.lang_tint(lang)
    name = "default" if lang == "(기본)" else lang.lower().replace("+", "p").replace("#", "sharp").replace(" ", "_")
    save_png(os.path.join(OUT, "colors", f"{name}.png"), render(360, 220, 300, 0.86, tint))
    print(lang, name)
