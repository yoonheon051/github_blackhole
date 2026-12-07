"""깃허브 프로필(README)용 움직이는 블랙홀 GIF 만들기

- 색: 최근 푸시한 저장소들의 언어 비중대로 섞은 색, 크기: 최근 7일 contribution 수 (triggers.py 와 같은 기준)
- 강착원반이 도는 모습을 이음매 없이 반복되는 GIF 로 저장

실행 예:
  python tools/make_profile.py --login yoonheon051 --out dist/blackhole.gif
  python tools/make_profile.py --lang Kotlin --contrib 40 --out test.gif    # 깃허브 조회 없이 테스트
필요: numpy, Pillow, (조회할 때) gh CLI
"""
import argparse
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

import render  # noqa: E402
import triggers as tg  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--login", help="깃허브 아이디. 없으면 gh 로그인한 본인(비공개 포함)")
    ap.add_argument("--lang", help="언어를 직접 지정 (조회 안 함). 예: Kotlin  /  Python:3,Kotlin:1")
    ap.add_argument("--contrib", type=int, help="최근 7일 contribution 수를 직접 지정 (조회 안 함)")
    ap.add_argument("--out", default="dist/blackhole.gif")
    ap.add_argument("--width", type=int, default=840)
    ap.add_argument("--height", type=int, default=300)
    ap.add_argument("--fps", type=int, default=12)
    ap.add_argument("--seconds", type=float, default=5.0, help="한 바퀴(반복) 길이")
    a = ap.parse_args()

    langs = tg.parse_langs(a.lang)
    if a.lang is None:
        try:
            langs = tg.github_languages(a.login)
        except Exception as e:  # noqa: BLE001  언어를 몰라도 기본색으로 계속
            print(f"언어 확인 실패: {e}", file=sys.stderr)
    contrib = a.contrib if a.contrib is not None else tg.github_contributions(a.login)
    tint = tg.lang_palette(langs)
    scale = tg.contrib_to_scale(contrib)
    print(f"언어: {tg.describe_langs(langs)}  최근 {tg.CONTRIB_DAYS}일 contribution: {contrib}  크기: {scale:.2f}")

    W, H = a.width, a.height
    size = int(H * 1.9) // 2 * 2          # 원반 선이 화면 양옆까지 길게 뻗도록 세로보다 크게 그림
    w, h = max(W, size), max(H, size)
    bgd = render.make_space_background(w, h, w // 2, h // 2, size / 2 * render.HORIZON)
    rd = render.BlackHoleRenderer(size, scale * 0.72)   # 최대 크기여도 블랙홀 고리가 위아래로 안 잘리게

    n = max(2, int(round(a.fps * a.seconds)))
    T = a.seconds
    frames = []
    for i in range(n):
        t = i / n * T
        # 이음매 없는 반복: 지금 모습과 한 바퀴 전 모습을 섞어서 마지막 프레임이 첫 프레임으로 이어지게
        f0 = render.render_still(W, H, size, 0, tint, t=t + T, renderer=rd, background=bgd).astype(np.float32)
        f1 = render.render_still(W, H, size, 0, tint, t=t, renderer=rd, background=bgd).astype(np.float32)
        k = t / T
        frames.append(((1 - k) * f0 + k * f1).astype(np.uint8))

    # 모든 프레임이 같은 팔레트를 쓰게 해서 깜빡임 방지
    sample = np.concatenate([f[::2, ::2] for f in frames[:: max(1, n // 6)]], axis=0)
    pal = Image.fromarray(sample).quantize(colors=256, method=Image.Quantize.MEDIANCUT)
    imgs = [Image.fromarray(f).quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    imgs[0].save(a.out, save_all=True, append_images=imgs[1:], duration=round(1000 / a.fps), loop=0,
                 optimize=False, disposal=1)
    print(f"저장: {a.out} ({os.path.getsize(a.out) / 1e6:.2f} MB, {n} 프레임)")

    # 프로필에서 쓸 수 있게 현재 값도 같이 저장
    with open(os.path.join(os.path.dirname(os.path.abspath(a.out)), "status.json"), "w", encoding="utf-8") as f:
        json.dump({"languages": {k: round(v, 3) for k, v in langs.items()}, "contributions_7d": contrib, "scale": round(scale, 3)}, f, ensure_ascii=False)


if __name__ == "__main__":
    main()
