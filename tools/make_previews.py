"""README 용 미리보기 이미지 생성 (docs/hero.png, docs/colors/*.png)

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
