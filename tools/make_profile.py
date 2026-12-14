"""깃허브 프로필(README)용 움직이는 블랙홀 GIF 만들기

- 색: 최근 7일 동안 contribution 을 남긴 저장소들의 언어 비중대로 섞은 색, 크기: 최근 7일 contribution 수 (triggers.py 와 같은 기준)
- 강착원반이 도는 모습을 이음매 없이 반복되는 GIF 로 저장
- 같은 이름의 움직이는 WebP 도 함께 저장 (blackhole.gif → blackhole.webp). GIF 는 256색이라 원반의 부드러운 빛이
  층져 보이는데, WebP 는 색 제한이 없어 매끈하고 크기도 약 1/3
- 기본으로 2배 크기(1680×600)로 그려서 WebP 는 그대로(화면 배율 125~200% 에서도 선명), GIF 는 반으로 줄여 840×300
- 같은 폴더에 현재 값(status.json)도 저장 (리눅스 판이 gh 없을 때 씀)

실행 예:
  python tools/make_profile.py --login yoonheon051 --out dist/blackhole.gif
  python tools/make_profile.py --lang Kotlin --contrib 40 --out test.gif    # 깃허브 조회 없이 테스트
  python tools/make_profile.py --out dist/blackhole.gif --galaxy-out dist/blackhole_galaxy.gif
      # 두 가지 판을 한 번에: 블랙홀만 / 아래에 은하수 띠(잔디 1년치)를 붙인 판 (조회는 한 번)
필요: numpy, Pillow, (조회할 때) gh CLI
GIF 프레임은 C++ 판(blackhole_profile_frames, GLES)이 있으면 그것으로 그림 (리눅스 판과 같은 셰이더, CPU 로도 약 4배 빠름).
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
    ap.add_argument("--renderer", choices=["auto", "cpp", "python"], default="auto",
                    help="GIF 프레임을 그릴 판. auto: C++ 판이 있으면 쓰고, 없거나 실패하면 Python 판")
    ap.add_argument("--galaxy-out", help="은하수 띠 판도 만들어 이 경로에 저장 (C++ 판 필요. 못 그리면 블랙홀만 판을 복사)")
    ap.add_argument("--band-height", type=int, default=84, help="은하수 띠 높이 (px, GIF 기준)")
    ap.add_argument("--einstein", action=argparse.BooleanOptionalAction, default=True,
                    help="은하수 판: 띠가 블랙홀 바로 뒤를 지나고 렌즈를 그림 전체에 입혀 아인슈타인 고리가 생기게 "
                         "(기본. --no-einstein: 렌즈는 블랙홀 둘레에만, 띠는 비켜 지나감)")
    ap.add_argument("--webp-scale", type=int, choices=[1, 2], default=2,
                    help="WebP 를 GIF 의 몇 배 크기로 (2: 2배로 그려 WebP 는 그대로, GIF 는 반으로 줄임)")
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
            cal = tg.github_calendar(days=365, login=a.login)   # 스트릭·쉰 시간, 은하수 띠
    except Exception as e:  # noqa: BLE001
        print(f"깃허브 확인 실패, 아무것도 만들지 않음: {e}", file=sys.stderr)
        return 1
    tint = tg.lang_palette(langs)
    scale = tg.contrib_to_scale(contrib)
    print(f"언어: {tg.describe_langs(langs)}  최근 {tg.CONTRIB_DAYS}일 contribution: {contrib}  크기: {scale:.2f}")

    ss = a.webp_scale
    W, H = a.width * ss, a.height * ss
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

    save_gif(frames, a.out, a.fps, ss)

    streak, idle_h = (tg.streak_and_idle(cal, today=cal[-1][0]) if cal else (0, 0.0))
    if a.galaxy_out:
        gframes = None
        if a.renderer != "python":
            gframes = cpp_frames(W, H, a.fps, a.seconds, n, langs, contrib,
                                 band=(a.band_height * ss, cal, streak, idle_h), einstein=a.einstein)
        if gframes is None:
            if a.renderer == "cpp":
                return 1
            print("은하수 띠 판을 그리지 못해서 블랙홀만 판을 복사함", file=sys.stderr)
            os.makedirs(os.path.dirname(os.path.abspath(a.galaxy_out)), exist_ok=True)
            shutil.copyfile(a.out, a.galaxy_out)
            if os.path.exists(webp_path(a.out)):
                shutil.copyfile(webp_path(a.out), webp_path(a.galaxy_out))
        else:
            save_gif(gframes, a.galaxy_out, a.fps, ss)

    out_dir = os.path.dirname(os.path.abspath(a.out))
    # 리눅스 판(gh 가 없을 때)이 쓸 수 있게 현재 값도 같이 저장
    #   streak·idle_h·today 는 잔디 달력에서 (--contrib 로 직접 지정하면 빠짐. 읽는 쪽은 없는 값을 기본값으로 씀)
    status = {"languages": {k: round(v, 3) for k, v in langs.items()},
              "languages_text": tg.describe_langs(langs) if langs else "",
              "contributions_7d": contrib, "scale": round(scale, 3),
              "updated_at": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")}
    if cal is not None:
        status.update(streak=streak, idle_h=round(idle_h, 2),
                      today=cal[-1][1] if cal else 0, date=cal[-1][0].isoformat() if cal else "")
    with open(os.path.join(out_dir, "status.json"), "w", encoding="utf-8") as f:
        json.dump(status, f, ensure_ascii=False)


def webp_path(path):
    return os.path.splitext(path)[0] + ".webp"


def downscale(f, ss):
    """ss×ss 칸 평균으로 줄이기 (계단 없이 부드럽게)"""
    if ss == 1:
        return f
    h, w = f.shape[0] // ss * ss, f.shape[1] // ss * ss
    x = f[:h, :w].reshape(h // ss, ss, w // ss, ss, 3).astype(np.float32).mean(axis=(1, 3))
    return np.clip(x + 0.5, 0, 255).astype(np.uint8)


def save_gif(frames, path, fps, ss=1):
    """모든 프레임이 같은 팔레트를 쓰는 반복 GIF 로 저장 (깜빡임 방지). 같은 이름의 움직이는 WebP 도 저장
    ss: frames 가 GIF 의 몇 배 크기인지. WebP 는 frames 크기 그대로, GIF 는 1/ss 로 줄여 저장"""
    big = frames
    frames = [downscale(f, ss) for f in big]
    n = len(frames)
    sample = np.concatenate([f[::2, ::2] for f in frames[:: max(1, n // 6)]], axis=0)
    pal = Image.fromarray(sample).quantize(colors=256, method=Image.Quantize.MEDIANCUT)
    imgs = [Image.fromarray(f).quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    imgs[0].save(path, save_all=True, append_images=imgs[1:], duration=round(1000 / fps), loop=0,
                 optimize=False, disposal=1)
    print(f"저장: {path} ({os.path.getsize(path) / 1e6:.2f} MB, {n} 프레임)")

    wp = webp_path(path)
    rgb = [Image.fromarray(f) for f in big]
    rgb[0].save(wp, save_all=True, append_images=rgb[1:], duration=round(1000 / fps), loop=0, quality=90, method=6)
    print(f"저장: {wp} ({os.path.getsize(wp) / 1e6:.2f} MB, {n} 프레임, {rgb[0].width}x{rgb[0].height})")


def find_cpp():
    """C++ 프레임 프로그램 경로 (없으면 None)"""
    for p in (os.environ.get("BLACKHOLE_PROFILE_FRAMES"),
              os.path.join(ROOT, "build_linux", "blackhole_profile_frames"),
              shutil.which("blackhole_profile_frames")):
        if p and os.path.isfile(p) and os.access(p, os.X_OK):
            return p
    return None


def cpp_frames(W, H, fps, seconds, n, langs, contrib, band=None, einstein=False):
    """C++ 판(GLES)으로 그린 프레임 목록. 프로그램이 없거나 실패하면 None
    band: (띠 높이, 달력 [(date, count)] 또는 None(가짜 잔디), 스트릭, 쉰 시간) → 아래에 은하수 띠를 붙인 판"""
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
        out_h = H
        if band is not None:
            band_h, cal, streak, idle_h = band
            out_h = H + band_h
            cmd += ["--band", "--band-height", str(band_h), "--streak", str(streak), "--idle", repr(idle_h)]
            if einstein:
                cmd += ["--einstein"]
            if cal:
                cal_path = os.path.join(tmp, "calendar.txt")
                with open(cal_path, "w", encoding="utf-8") as f:
                    f.write(cal[0][0].isoformat() + "\n" + " ".join(str(c) for _, c in cal) + "\n")
                cmd += ["--calendar", cal_path]
            else:
                cmd += ["--fake-calendar"]
        try:
            r = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=300, check=False)
        except (OSError, subprocess.TimeoutExpired) as e:
            print(f"C++ 판 실행 실패: {e}", file=sys.stderr)
            return None
        if r.returncode != 0:
            print(f"C++ 판 실패 (코드 {r.returncode}): {r.stderr.strip()}", file=sys.stderr)
            return None
        data = np.fromfile(raw, np.uint8)
    if data.size != n * out_h * W * 3:
        print(f"C++ 판 프레임 크기가 맞지 않음 ({data.size} 바이트)", file=sys.stderr)
        return None
    print(r.stdout.strip())
    return list(data.reshape(n, out_h, W, 3))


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


if __name__ == "__main__":
    sys.exit(main())
