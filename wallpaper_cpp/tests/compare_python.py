"""C++ 판 블랙홀이 Python 판(render.py)과 같은 모습인지 비교

같은 조건(언어·contribution·스트릭·쉰 시간·크기·시각)으로
  - Python: render.BlackHoleRenderer(...).compute(...)  (리눅스 배경화면 blackhole_linux.py 와 같은 계산)
  - C++   : blackhole.exe --snapshot ... --black
를 검은 배경 위에 그려 픽셀 차이를 재고, 나란히 놓은 그림과 차이 그림을 저장한다.

  python wallpaper_cpp/tests/compare_python.py --out <폴더> [--lang Python:85,Kotlin:15] [--contrib 39] ...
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

DEFAULT_EXE = os.path.join(os.environ.get("LOCALAPPDATA", ""), "github_blackhole", "build_cpp", "Release", "blackhole.exe")


def python_image(size, scale, kerr, palette, dim, t):
    r = render.BlackHoleRenderer(size, scale, spin=kerr)
    B, G, R, a = r.compute(t, palette)
    img = np.zeros((size * size, 3), np.float32)
    img[r.act] = np.stack([R, G, B], 1) * dim
    return (np.clip(img, 0, 1) * 255).astype(np.uint8).reshape(size, size, 3)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=DEFAULT_EXE)
    ap.add_argument("--out", required=True)
    ap.add_argument("--lang", default="Python:85,Kotlin:15")
    ap.add_argument("--contrib", type=int, default=39)
    ap.add_argument("--streak", type=int, default=105)
    ap.add_argument("--idle", type=float, default=0.0)
    ap.add_argument("--size", type=int, default=864)
    ap.add_argument("--t", type=float, default=1.3)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    # Python 판과 같은 방식으로 값 정하기 (triggers.py / C++ HoleController 의 목표값)
    shares = tg.parse_langs(a.lang)
    scale = tg.contrib_to_scale(a.contrib)
    spin = tg.streak_to_spin(a.streak)
    kerr = round(render.SPIN_A_MAX * min(max((spin - 1.0) / (tg.MAX_SPIN - 1.0), 0.0), 1.0), 3)
    heat = round(tg.idle_to_heat(a.idle) * 50) / 50
    palette = render.cool_palette(tg.lang_palette(shares), heat)
    dim = render.cool_dim(heat)
    print(f"조건: {tg.describe_langs(shares)}, 크기 {scale:.3f}, 자전 {kerr}, 열기 {heat}, t={a.t}, {a.size}px")

    py = python_image(a.size, scale, kerr, palette, dim, a.t)

    bmp = os.path.join(a.out, "cpp.bmp")
    subprocess.run([a.exe, "--snapshot", bmp, "--black", "--size", str(a.size), "--t", str(a.t), "--lang", a.lang,
                    "--contrib", str(a.contrib), "--streak", str(a.streak), "--idle", str(a.idle)], check=True)
    cpp = np.asarray(Image.open(bmp).convert("RGB"))

    diff = np.abs(py.astype(np.int16) - cpp.astype(np.int16))
    mse = float((diff.astype(np.float64) ** 2).mean())
    psnr = 10 * np.log10(255 ** 2 / mse) if mse > 0 else float("inf")
    # 원반 무늬(난수로 만든 결)는 Python 과 난수가 달라서 모양이 조금 다름 → 전체 밝기·색 분포도 따로 봄
    lum = lambda im: im.astype(np.float32).mean(axis=2)
    print(f"PSNR {psnr:.1f} dB, 평균 차이 {diff.mean():.2f}/255, 큰 차이(>32) 픽셀 {(diff.max(2) > 32).mean() * 100:.2f}%")
    print(f"평균 밝기 Python {lum(py).mean():.2f} / C++ {lum(cpp).mean():.2f}, "
          f"평균 색 Python {py.reshape(-1, 3).mean(0).round(1)} / C++ {cpp.reshape(-1, 3).mean(0).round(1)}")

    side = np.concatenate([py, cpp, np.clip(diff * 4, 0, 255).astype(np.uint8)], axis=1)
    Image.fromarray(side).save(os.path.join(a.out, "python_cpp_diff.png"))
    print("저장:", os.path.join(a.out, "python_cpp_diff.png"), "(왼쪽 Python · 가운데 C++ · 오른쪽 차이×4)")


if __name__ == "__main__":
    main()
