"""깃허브 프로필(README)용 움직이는 블랙홀 GIF + 폰 배경화면·위젯 이미지 만들기

- 색: 최근 7일 동안 contribution 을 남긴 저장소들의 언어 비중대로 섞은 색, 크기: 최근 7일 contribution 수 (triggers.py 와 같은 기준)
- 강착원반이 도는 모습을 이음매 없이 반복되는 GIF 로 저장
- 같은 폴더의 phone/ 에 폰 배경화면(wallpaper.png)과 위젯 이미지(widget.png, widget_wide.png)도 저장

실행 예:
  python tools/make_profile.py --login yoonheon051 --out dist/blackhole.gif
  python tools/make_profile.py --lang Kotlin --contrib 40 --out test.gif    # 깃허브 조회 없이 테스트
필요: numpy, Pillow, (조회할 때) gh CLI
GIF 프레임은 C++ 판(blackhole_profile_frames, GLES)이 있으면 그것으로 그림 (안드로이드·리눅스 판과 같은 셰이더, CPU 로도 약 4배 빠름).
  찾는 곳: 환경 변수 BLACKHOLE_PROFILE_FRAMES → build_linux/ → PATH. 없거나 실패하면 Python 판으로 그림
  (--renderer python 으로 Python 판만, --renderer cpp 로 C++ 판만 쓰게 할 수 있음)
"""
import argparse
import datetime as dt
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw, ImageFont  # noqa: E402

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
    ap.add_argument("--phone-size", default="1080x2400", help="폰 배경화면 크기 (가로x세로)")
    ap.add_argument("--no-phone", action="store_true", help="폰 배경화면·위젯 이미지는 만들지 않음")
    ap.add_argument("--renderer", choices=["auto", "cpp", "python"], default="auto",
                    help="GIF 프레임을 그릴 판. auto: C++ 판이 있으면 쓰고, 없거나 실패하면 Python 판")
    a = ap.parse_args()

    # 깃허브 조회는 그림을 그리기 전에 전부 함. 하나라도 실패하면 아무 파일도 쓰지 않고 실패로 끝냄
    #   (Actions 가 output 브랜치에 올리지 않아서, 기본값 그림 대신 지난번 결과가 그대로 남음)
    langs = tg.parse_langs(a.lang)
    cal = None
    try:
        if a.lang is None:
            langs = tg.github_languages(a.login)
        contrib = a.contrib if a.contrib is not None else tg.github_contributions(a.login)
        if a.contrib is None:
            cal = tg.github_calendar(days=60, login=a.login)
    except Exception as e:  # noqa: BLE001
        print(f"깃허브 확인 실패, 아무것도 만들지 않음: {e}", file=sys.stderr)
        return 1
    tint = tg.lang_palette(langs)
    scale = tg.contrib_to_scale(contrib)
    print(f"언어: {tg.describe_langs(langs)}  최근 {tg.CONTRIB_DAYS}일 contribution: {contrib}  크기: {scale:.2f}")

    W, H = a.width, a.height
    n = max(2, int(round(a.fps * a.seconds)))
    frames = None
    if a.renderer != "python":
        frames = cpp_frames(W, H, a.fps, a.seconds, n, langs, contrib)
        if frames is None and a.renderer == "cpp":
            return 1
        if frames is None:
            print("Python 판으로 그림", file=sys.stderr)
    if frames is None:
        frames = python_frames(W, H, a.seconds, n, tint, scale)

    # 모든 프레임이 같은 팔레트를 쓰게 해서 깜빡임 방지
    sample = np.concatenate([f[::2, ::2] for f in frames[:: max(1, n // 6)]], axis=0)
    pal = Image.fromarray(sample).quantize(colors=256, method=Image.Quantize.MEDIANCUT)
    imgs = [Image.fromarray(f).quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    imgs[0].save(a.out, save_all=True, append_images=imgs[1:], duration=round(1000 / a.fps), loop=0,
                 optimize=False, disposal=1)
    print(f"저장: {a.out} ({os.path.getsize(a.out) / 1e6:.2f} MB, {n} 프레임)")

    out_dir = os.path.dirname(os.path.abspath(a.out))
    if not a.no_phone:
        pw, ph = (int(x) for x in a.phone_size.lower().split("x"))
        make_phone(os.path.join(out_dir, "phone"), pw, ph, tint, scale, langs, contrib)

    # 프로필·Android 라이브 배경화면에서 쓸 수 있게 현재 값도 같이 저장
    #   streak·idle_h·today 는 잔디 달력에서 (--contrib 로 직접 지정하면 빠짐. 앱은 없는 값을 기본값으로 씀)
    status = {"languages": {k: round(v, 3) for k, v in langs.items()},
              "languages_text": tg.describe_langs(langs) if langs else "",
              "contributions_7d": contrib, "scale": round(scale, 3),
              "updated_at": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")}
    if cal is not None:
        streak, idle_h = tg.streak_and_idle(cal, today=cal[-1][0] if cal else None)
        status.update(streak=streak, idle_h=round(idle_h, 2),
                      today=cal[-1][1] if cal else 0, date=cal[-1][0].isoformat() if cal else "")
    with open(os.path.join(out_dir, "status.json"), "w", encoding="utf-8") as f:
        json.dump(status, f, ensure_ascii=False)


def find_cpp():
    """C++ 프레임 프로그램 경로 (없으면 None)"""
    for p in (os.environ.get("BLACKHOLE_PROFILE_FRAMES"),
              os.path.join(ROOT, "build_linux", "blackhole_profile_frames"),
              shutil.which("blackhole_profile_frames")):
        if p and os.path.isfile(p) and os.access(p, os.X_OK):
            return p
    return None


def cpp_frames(W, H, fps, seconds, n, langs, contrib):
    """C++ 판(GLES)으로 그린 프레임 목록. 프로그램이 없거나 실패하면 None"""
    exe = find_cpp()
    if exe is None:
        print("C++ 판(blackhole_profile_frames)을 찾지 못함", file=sys.stderr)
        return None
    lang = ",".join(f"{k}:{v:.6g}" for k, v in langs.items())
    env = dict(os.environ)
    env.setdefault("EGL_PLATFORM", "surfaceless")   # 화면 없는 곳(Actions)에서도 Mesa 로 돌게
    with tempfile.TemporaryDirectory() as tmp:
        raw = os.path.join(tmp, "frames.rgb")
        cmd = [exe, "--out", raw, "--width", str(W), "--height", str(H), "--fps", str(fps),
               "--seconds", repr(seconds), "--frames", str(n), "--lang", lang, "--contrib", str(contrib)]
        try:
            r = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=300, check=False)
        except (OSError, subprocess.TimeoutExpired) as e:
            print(f"C++ 판 실행 실패: {e}", file=sys.stderr)
            return None
        if r.returncode != 0:
            print(f"C++ 판 실패 (코드 {r.returncode}): {r.stderr.strip()}", file=sys.stderr)
            return None
        data = np.fromfile(raw, np.uint8)
    if data.size != n * H * W * 3:
        print(f"C++ 판 프레임 크기가 맞지 않음 ({data.size} 바이트)", file=sys.stderr)
        return None
    print(r.stdout.strip())
    return list(data.reshape(n, H, W, 3))


def python_frames(W, H, T, n, tint, scale):
    """Python 판(numpy)으로 그린 프레임 목록"""
    size = int(H * 1.9) // 2 * 2          # 원반 선이 화면 양옆까지 길게 뻗도록 세로보다 크게 그림
    w, h = max(W, size), max(H, size)
    bgd = render.make_space_background(w, h, w // 2, h // 2, size / 2 * render.HORIZON)
    rd = render.BlackHoleRenderer(size, scale * 0.72)   # 최대 크기여도 블랙홀 고리가 위아래로 안 잘리게
    frames = []
    for i in range(n):
        t = i / n * T
        # 이음매 없는 반복: 지금 모습과 한 바퀴 전 모습을 섞어서 마지막 프레임이 첫 프레임으로 이어지게
        f0 = render.render_still(W, H, size, 0, tint, t=t + T, renderer=rd, background=bgd).astype(np.float32)
        f1 = render.render_still(W, H, size, 0, tint, t=t, renderer=rd, background=bgd).astype(np.float32)
        k = t / T
        frames.append(((1 - k) * f0 + k * f1).astype(np.uint8))
    return frames


def caption(img, lines):
    """이미지 아래쪽에 어두운 그라데이션을 깔고 글씨를 씀"""
    w, h = img.size
    fs = max(14, round(min(w, h) * 0.05))
    try:
        font = ImageFont.load_default(size=fs)
    except TypeError:                      # 오래된 Pillow: 크기 지정 불가
        font = ImageFont.load_default()
    band = int(fs * (len(lines) * 1.35 + 1.6))
    shade = np.linspace(0, 0.75, band, dtype=np.float32)[:, None, None]
    arr = np.asarray(img, np.float32)
    arr[h - band:] *= 1 - shade
    img = Image.fromarray(arr.astype(np.uint8))
    d = ImageDraw.Draw(img)
    y = h - band + int(fs * 0.9)
    for text, alpha in lines:
        d.text((int(fs * 0.9), y), text, font=font, fill=(int(235 * alpha), int(240 * alpha), int(255 * alpha)))
        y += int(fs * 1.35)
    return img


def make_phone(out, pw, ph, tint, scale, langs, contrib):
    """폰 배경화면(잠금화면 시계를 피해 블랙홀을 조금 아래에)과 위젯 이미지"""
    os.makedirs(out, exist_ok=True)
    size = int(pw * 1.5) // 2 * 2
    Image.fromarray(render.render_at(pw, ph, size, scale * 0.8, tint, center=(0.5, 0.6))).save(
        os.path.join(out, "wallpaper.png"), optimize=True)

    lines = [(tg.describe_langs(langs) if langs else "-", 1.0),
             (f"{contrib} contributions / {tg.CONTRIB_DAYS}d", 0.7)]
    for name, (w, h), center in [("widget.png", (800, 800), (0.5, 0.42)),
                                 ("widget_wide.png", (1200, 560), (0.5, 0.44))]:
        size = int(min(w, h) * 1.6) // 2 * 2
        img = Image.fromarray(render.render_at(w, h, size, scale * 0.7, tint, center=center))
        caption(img, lines).save(os.path.join(out, name), optimize=True)
    print(f"폰 이미지 저장: {out}")


if __name__ == "__main__":
    sys.exit(main())
