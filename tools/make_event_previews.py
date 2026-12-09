"""README 용 사건 효과 미리보기 (docs/gallery/events.png)

빨려 드는 빛 → 지평선 번쩍임 → PR 머지 제트 → 릴리스 제트 → 오래 쉬어 식은 모습을 한 줄로 그림.
실행: python tools/make_event_previews.py
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "_lib"))
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw, ImageFont  # noqa: E402

import render  # noqa: E402
import triggers as tg  # noqa: E402
from effects import HoleEffects  # noqa: E402

SIZE, SCALE = 420, 0.86           # 블랙홀 그림 크기, 크기 비율
TILE_W, TILE_H = 300, 380         # 칸 하나 크기 (제트가 들어가게 세로로 김)
PAL = tg.lang_palette({"Python": 0.6, "Kotlin": 0.4})


def still(pal, t, dim=1.0, fx=None):
    """배경 + 블랙홀 + 효과 한 장 (TILE_W×TILE_H, RGB uint8)"""
    w, h = max(TILE_W, SIZE), max(TILE_H, SIZE)
    bg, glow = render.make_space_background(w, h, w // 2, h // 2, SIZE / 2 * render.HORIZON)
    bg = np.clip(bg + glow[..., None] * np.array(render.palette_avg(pal)[::-1], np.float32), 0, 1)
    r = render.BlackHoleRenderer(SIZE, SCALE)
    B, G, R, a = r.compute(t, pal)
    x0, y0 = (w - SIZE) // 2, (h - SIZE) // 2
    region = bg[y0:y0 + SIZE, x0:x0 + SIZE].reshape(-1, 3).copy()
    region[r.act] = np.stack([B, G, R], 1) * dim + (1 - a)[:, None] * region[r.act]
    img = region.reshape(SIZE, SIZE, 3)[..., ::-1].copy()   # RGB
    if fx is not None:
        fy, fx0, arr = fx
        img[fy:fy + arr.shape[0], fx0:fx0 + arr.shape[1]] += arr
    bg = bg[..., ::-1].copy()
    bg[y0:y0 + SIZE, x0:x0 + SIZE] = img
    oy, ox = (h - TILE_H) // 2, (w - TILE_W) // 2
    return (np.clip(bg[oy:oy + TILE_H, ox:ox + TILE_W], 0, 1) * 255).astype(np.uint8)


def play(events, until):
    """사건들을 일으키고 until 초까지 30fps 로 진행한 뒤의 효과 빛"""
    e = HoleEffects(SIZE, seed=4)
    for kind, n, at in events:
        e.trigger(kind, n, at)
    tint = np.array(render.palette_avg(PAL), np.float32)
    out = None
    for t in np.arange(0, until + 1e-6, 1 / 30):
        out = e.render(float(t), SCALE, tint)
    return out


tiles = [
    ("커밋 3개: 빨려 드는 빛", still(PAL, 2.9, fx=play([("commit", 3, 0.0)], 2.9))),
    ("지평선에 닿으면 번쩍", still(PAL, 4.6, fx=play([("commit", 1, 0.0)], 4.4))),
    ("PR 머지: 제트", still(PAL, 2.4, fx=play([("merge", 1, 0.0)], 2.4))),
    ("릴리스: 더 큰 제트", still(PAL, 2.6, fx=play([("release", 1, 0.0)], 2.6))),
    ("7일 넘게 쉼: 식은 원반", still(render.cool_palette(PAL, 0.0), 1.3, dim=render.cool_dim(0.0))),
]

LABEL_H = 34
sheet = Image.new("RGB", (TILE_W * len(tiles), TILE_H + LABEL_H), (13, 17, 23))
draw = ImageDraw.Draw(sheet)
try:
    font = ImageFont.truetype("malgun.ttf", 15)
except OSError:
    font = ImageFont.load_default()
for k, (label, img) in enumerate(tiles):
    sheet.paste(Image.fromarray(img), (k * TILE_W, 0))
    tw = draw.textlength(label, font=font)
    draw.text((k * TILE_W + (TILE_W - tw) / 2, TILE_H + 8), label, fill=(201, 209, 217), font=font)
out = os.path.join(ROOT, "docs", "gallery", "events.png")
sheet.save(out, optimize=True)
print("saved", out)
