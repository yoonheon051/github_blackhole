"""C++ 판 사건 효과가 Python 판(effects.py)과 같은 모습인지 비교

효과 모양은 난수로 정해지므로, Python 이 뽑은 난수를 기록했다가 C++ 에 그대로 넘겨(--fx-rand) 같은 모양을 그리게 한다.
  - Python: effects.HoleEffects 로 0초에 사건을 일으키고 t 초까지 30fps 로 진행 (tools/make_event_previews.py play 와 같음)
  - C++   : blackhole.exe --snapshot ... --black --fx 사건 --fx-rand 난수파일
Python 은 효과를 반 해상도로 계산해 2배로 키우고, C++ 은 GPU 에서 제 해상도로 그리므로 가장자리가 조금 다르다.

  python wallpaper_cpp/tests/compare_effects.py --out <폴더> --fx commit:3 --t 3.6
  python wallpaper_cpp/tests/compare_effects.py --out <폴더> --fx merge:1 --t 2.4
  python wallpaper_cpp/tests/compare_effects.py --out <폴더> --today 12 --t 3.0
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "_lib"))
sys.path.insert(0, ROOT)

import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

import render  # noqa: E402
import triggers as tg  # noqa: E402
from effects import HoleEffects  # noqa: E402

DEFAULT_EXE = os.path.join(os.environ.get("LOCALAPPDATA", ""), "github_blackhole", "build_cpp", "Release", "blackhole.exe")


class RecordingRng:
    """HoleEffects 가 쓰는 rng.uniform 을 가로채서 뽑은 값(0~1)을 기록"""

    def __init__(self, seed):
        self.rng = np.random.default_rng(seed)
        self.values = []

    def uniform(self, lo, hi):
        v = float(self.rng.random())
        self.values.append(v)
        return lo + (hi - lo) * v


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=DEFAULT_EXE)
    ap.add_argument("--out", required=True)
    ap.add_argument("--fx", default="", help="사건 (예: commit:3,merge:1)")
    ap.add_argument("--today", type=int, default=0)
    ap.add_argument("--lang", default="Python:60,Kotlin:40")
    ap.add_argument("--contrib", type=int, default=39)
    ap.add_argument("--streak", type=int, default=0)
    ap.add_argument("--idle", type=float, default=0.0)
    ap.add_argument("--size", type=int, default=864)
    ap.add_argument("--t", type=float, default=3.6)
    ap.add_argument("--seed", type=int, default=4)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    shares = tg.parse_langs(a.lang)
    scale = tg.contrib_to_scale(a.contrib)
    spin = tg.streak_to_spin(a.streak)
    kerr = round(render.SPIN_A_MAX * min(max((spin - 1.0) / (tg.MAX_SPIN - 1.0), 0.0), 1.0), 3)
    heat = round(tg.idle_to_heat(a.idle) * 50) / 50
    palette = render.cool_palette(tg.lang_palette(shares), heat)
    dim = render.cool_dim(heat)
    tint = np.array(render.palette_avg(palette), np.float32) * dim   # blackhole.py: hole.tint * dim

    # Python: 블랙홀 + 효과
    r = render.BlackHoleRenderer(a.size, scale, spin=kerr)
    B, G, R, al = r.compute(a.t, palette)
    img = np.zeros((a.size * a.size, 3), np.float32)
    img[r.act] = np.stack([R, G, B], 1) * dim
    img = img.reshape(a.size, a.size, 3)

    e = HoleEffects(a.size)
    e.rng = RecordingRng(a.seed)
    e.set_ambient(a.today, 0.0)
    for item in filter(None, a.fx.split(",")):
        kind, _, n = item.partition(":")
        e.trigger(kind, int(n or 1), 0.0)
    out = None
    for t in np.arange(0, a.t + 1e-6, 1 / 30):
        out = e.render(float(t), scale, tint)
    if out is not None:
        y0, x0, arr = out
        img[y0:y0 + arr.shape[0], x0:x0 + arr.shape[1]] += arr
    py = (np.clip(img, 0, 1) * 255).astype(np.uint8)
    rand_path = os.path.join(a.out, "fx_rand.txt")
    with open(rand_path, "w") as f:
        f.write("\n".join(repr(v) for v in e.rng.values))

    bmp = os.path.join(a.out, "cpp_fx.bmp")
    cmd = [a.exe, "--snapshot", bmp, "--black", "--size", str(a.size), "--t", str(a.t), "--lang", a.lang,
           "--contrib", str(a.contrib), "--streak", str(a.streak), "--idle", str(a.idle),
           "--today", str(a.today), "--fx-rand", rand_path]
    if a.fx:
        cmd += ["--fx", a.fx]
    subprocess.run(cmd, check=True)
    cpp = np.asarray(Image.open(bmp).convert("RGB"))

    diff = np.abs(py.astype(np.int16) - cpp.astype(np.int16))
    mse = float((diff.astype(np.float64) ** 2).mean())
    psnr = 10 * np.log10(255 ** 2 / mse) if mse > 0 else float("inf")
    lum = lambda im: im.astype(np.float32).mean(axis=2)
    print(f"사건 '{a.fx}', 오늘 {a.today}, t={a.t}: 난수 {len(e.rng.values)}개")
    print(f"PSNR {psnr:.1f} dB, 평균 차이 {diff.mean():.2f}/255, 큰 차이(>32) 픽셀 {(diff.max(2) > 32).mean() * 100:.2f}%")
    print(f"평균 밝기 Python {lum(py).mean():.2f} / C++ {lum(cpp).mean():.2f}")

    side = np.concatenate([py, cpp, np.clip(diff * 4, 0, 255).astype(np.uint8)], axis=1)
    name = (a.fx.replace(":", "").replace(",", "_") or f"today{a.today}") + ".png"
    Image.fromarray(side).save(os.path.join(a.out, name))
    print("저장:", os.path.join(a.out, name), "(왼쪽 Python · 가운데 C++ · 오른쪽 차이×4)")


if __name__ == "__main__":
    main()
