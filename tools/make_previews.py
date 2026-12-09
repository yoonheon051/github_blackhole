"""README 용 미리보기 이미지 생성 (docs/hero.png, docs/colors/*.png, docs/gallery/sizes.png 등)

실행: python tools/make_previews.py
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
from PIL import Image  # noqa: E402

import render  # noqa: E402
import triggers as tg  # noqa: E402

OUT = os.path.join(ROOT, "docs")
os.makedirs(os.path.join(OUT, "colors"), exist_ok=True)


def save_png(path, rgb):
    Image.fromarray(rgb).save(path, optimize=True)


save_png(os.path.join(OUT, "hero.png"), render.render_still(1200, 560, 640, 0.86, tg.lang_tint("Python")))

langs = ["(기본)", "Python", "Kotlin", "Java", "JavaScript", "TypeScript", "Dart", "HTML", "CSS",
         "C", "C++", "C#", "Go", "Rust", "Swift", "Shell", "Jupyter Notebook", "Vue"]
for lang in langs:
    tint = tg.DEFAULT_TINT if lang == "(기본)" else tg.lang_tint(lang)
    name = "default" if lang == "(기본)" else lang.lower().replace("+", "p").replace("#", "sharp").replace(" ", "_")
    save_png(os.path.join(OUT, "colors", f"{name}.png"), render.render_still(360, 220, 300, 0.86, tint))
    print(lang, name)

# 여러 언어를 섞은 예시
for spec, name in [("Python:3,Kotlin:2", "mix_python_kotlin"), ("TypeScript:2,Rust:1,Shell:1", "mix_ts_rust_shell")]:
    save_png(os.path.join(OUT, f"{name}.png"),
             render.render_still(480, 240, 400, 0.86, tg.lang_palette(tg.parse_langs(spec))))
    print(spec, name)

# README 폰 미리보기 (줄인 크기)
_pal = tg.lang_palette(tg.parse_langs("Python:3,Kotlin:2"))
Image.fromarray(render.render_at(1080, 2400, 1620, 0.95 * 0.8, _pal, center=(0.5, 0.6))).resize((360, 800)).save(
    os.path.join(OUT, "phone_wallpaper.png"), optimize=True)
print("phone_wallpaper")

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_profile  # noqa: E402

_w = Image.fromarray(render.render_at(800, 800, 1280, tg.contrib_to_scale(64) * 0.7, _pal, center=(0.5, 0.42)))
make_profile.caption(_w, [(tg.describe_langs(tg.parse_langs("Python:3,Kotlin:2")), 1.0),
                          ("64 contributions / 7d", 0.7)]).resize((400, 400)).save(
    os.path.join(OUT, "phone_widget.png"), optimize=True)
print("phone_widget")

# contribution 수에 따른 크기 비교 (docs/gallery/sizes.png): 같은 색으로 0·7·30·70개일 때를 나란히
_tiles = []
for _n in (0, 7, 30, 70):
    _img = Image.fromarray(render.render_still(300, 200, 260, tg.contrib_to_scale(_n), _pal))
    _tiles.append(make_profile.caption(_img, [(f"{_n} contributions", 1.0)]))
_sheet = Image.new("RGB", (300 * len(_tiles), 200))
for _k, _t in enumerate(_tiles):
    _sheet.paste(_t, (300 * _k, 0))
_sheet.save(os.path.join(OUT, "gallery", "sizes.png"), optimize=True)
print("sizes")
