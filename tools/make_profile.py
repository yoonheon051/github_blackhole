"""깃허브 프로필(README)용 움직이는 블랙홀 GIF·WebP 만들기

깃허브 조회와 그리기는 C++ 프로그램 blackhole_profile_frames 가 하고, 여기서는 그 결과를 GIF·WebP 로 묶기만 함.
- 색: 최근 7일 동안 contribution 을 남긴 저장소들의 언어 비중대로 섞은 색, 크기: 최근 7일 contribution 수
- 강착원반이 도는 모습을 이음매 없이 반복되는 GIF 로 저장
- 같은 이름의 움직이는 WebP 도 함께 저장 (blackhole.gif → blackhole.webp). GIF 는 256색이라 원반의 부드러운 빛이
  층져 보이는데, WebP 는 색 제한이 없어 매끈하고 크기도 약 1/3
- 기본으로 2배 크기(1680×600)로 그려서 WebP 는 그대로(화면 배율 125~200% 에서도 선명), GIF 는 반으로 줄여 840×300
- 같은 폴더에 현재 값(status.json)도 저장 (리눅스 배경화면이 gh 없을 때 씀)

실행 예:
  python tools/make_profile.py --login yoonheon051 --out dist/blackhole.gif
  python tools/make_profile.py --lang Kotlin --contrib 40 --out test.gif    # 깃허브 조회 없이 테스트
  python tools/make_profile.py --out dist/blackhole.gif --galaxy-out dist/blackhole_galaxy.gif
      # 두 가지 판을 한 번에: 블랙홀만 / 아래에 은하수 띠(잔디 1년치)를 붙인 판 (조회는 한 번)
필요: numpy, Pillow, (조회할 때) gh CLI, C++ 프로그램 blackhole_profile_frames (wallpaper_cpp/linux 에서 빌드)
  찾는 곳: 환경 변수 BLACKHOLE_PROFILE_FRAMES → build_linux/ → PATH.
  조회·그리기가 하나라도 실패하면 아무 파일도 쓰지 않고 실패로 끝냄 (Actions 가 올리지 않아서 지난번 그림이 그대로 남음)
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--login", help="깃허브 아이디. 없으면 gh 로그인한 본인(비공개 포함)")
    ap.add_argument("--lang", help="언어를 직접 지정 (조회 안 함). 예: Kotlin  /  Python:3,Kotlin:1")
    ap.add_argument("--contrib", type=int, help="최근 7일 contribution 수를 직접 지정 (조회 안 함. 잔디도 가짜로)")
    ap.add_argument("--out", default="dist/blackhole.gif")
    ap.add_argument("--width", type=int, default=840)
    ap.add_argument("--height", type=int, default=300)
    ap.add_argument("--fps", type=int, default=12)
    ap.add_argument("--seconds", type=float, default=5.0, help="한 바퀴(반복) 길이")
    ap.add_argument("--galaxy-out", help="은하수 띠 판도 만들어 이 경로에 저장")
    ap.add_argument("--band-height", type=int, default=84, help="은하수 띠 높이 (px, GIF 기준)")
    ap.add_argument("--einstein", action=argparse.BooleanOptionalAction, default=True,
                    help="은하수 판: 띠가 블랙홀 바로 뒤를 지나고 렌즈를 그림 전체에 입혀 아인슈타인 고리가 생기게 "
                         "(기본. --no-einstein: 렌즈는 블랙홀 둘레에만, 띠는 비켜 지나감)")
    ap.add_argument("--webp-scale", type=int, choices=[1, 2], default=2,
                    help="WebP 를 GIF 의 몇 배 크기로 (2: 2배로 그려 WebP 는 그대로, GIF 는 반으로 줄임)")
    a = ap.parse_args()

    exe = find_cpp()
    if exe is None:
        print("C++ 프로그램(blackhole_profile_frames)을 찾지 못함", file=sys.stderr)
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        # 1) 깃허브 조회 (그리기 전에 전부. 하나라도 실패하면 아무 파일도 쓰지 않고 끝냄)
        cmd = [exe, "--fetch-github", tmp]
        if a.login:
            cmd += ["--login", a.login]
        if a.lang is not None:
            cmd += ["--lang", a.lang]
        if a.contrib is not None:
            cmd += ["--contrib", str(a.contrib)]
        if not run(cmd):
            return 1
        with open(os.path.join(tmp, "status.json"), encoding="utf-8") as f:
            status = json.load(f)
        cal_path = os.path.join(tmp, "calendar.txt")
        cal_path = cal_path if os.path.exists(cal_path) else None   # --contrib 로 정하면 없음 (가짜 잔디)
        with open(os.path.join(tmp, "lang.txt"), encoding="utf-8") as f:
            lang = a.lang if a.lang is not None else f.read().strip()   # 비중 유효 숫자 6자리 (status.json 은 3자리)
        contrib = status["contributions_7d"]
        streak, idle_h = status.get("streak", 0), status.get("idle_h", 0.0)

        # 2) 두 판을 모두 그린 뒤에 저장 (하나라도 실패하면 아무 파일도 쓰지 않음)
        ss = a.webp_scale
        W, H = a.width * ss, a.height * ss
        n = max(2, int(round(a.fps * a.seconds)))
        frames = cpp_frames(exe, tmp, W, H, a.fps, a.seconds, n, lang, contrib)
        if frames is None:
            return 1
        gframes = None
        if a.galaxy_out:
            gframes = cpp_frames(exe, tmp, W, H, a.fps, a.seconds, n, lang, contrib,
                                 band=(a.band_height * ss, cal_path, streak, idle_h), einstein=a.einstein)
            if gframes is None:
                return 1

        save_gif(frames, a.out, a.fps, ss)
        if gframes is not None:
            save_gif(gframes, a.galaxy_out, a.fps, ss)
        # 리눅스 배경화면(gh 가 없을 때)이 쓸 수 있게 현재 값도 같이 저장
        #   streak·idle_h·today 는 잔디에서 (--contrib 로 직접 지정하면 빠짐. 읽는 쪽은 없는 값을 기본값으로 씀)
        shutil.copyfile(os.path.join(tmp, "status.json"),
                        os.path.join(os.path.dirname(os.path.abspath(a.out)), "status.json"))
    return 0


def run(cmd):
    """C++ 프로그램 실행. 표준 출력은 그대로 보여 줌. 성공하면 True"""
    env = dict(os.environ)
    env.setdefault("EGL_PLATFORM", "surfaceless")   # 화면 없는 곳(Actions)에서도 Mesa 로 돌게
    try:
        r = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=300, check=False)
    except (OSError, subprocess.TimeoutExpired) as e:
        print(f"C++ 프로그램 실행 실패: {e}", file=sys.stderr)
        return False
    if r.stdout.strip():
        print(r.stdout.strip())
    if r.returncode != 0:
        print(f"C++ 프로그램 실패 (코드 {r.returncode}): {r.stderr.strip()}", file=sys.stderr)
        return False
    return True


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
    """C++ 프로그램 경로 (없으면 None)"""
    for p in (os.environ.get("BLACKHOLE_PROFILE_FRAMES"),
              os.path.join(ROOT, "build_linux", "blackhole_profile_frames"),
              shutil.which("blackhole_profile_frames")):
        if p and os.path.isfile(p) and os.access(p, os.X_OK):
            return p
    return None


def cpp_frames(exe, tmp, W, H, fps, seconds, n, lang, contrib, band=None, einstein=False):
    """C++ 프로그램(GLES)으로 그린 프레임 목록. 실패하면 None
    band: (띠 높이, 달력 파일 또는 None(가짜 잔디), 스트릭, 쉰 시간) → 아래에 은하수 띠를 붙인 판"""
    raw = os.path.join(tmp, "frames.rgb")
    cmd = [exe, "--out", raw, "--width", str(W), "--height", str(H), "--fps", str(fps),
           "--seconds", repr(seconds), "--frames", str(n), "--lang", lang, "--contrib", str(contrib)]
    out_h = H
    if band is not None:
        band_h, cal_path, streak, idle_h = band
        out_h = H + band_h
        cmd += ["--band", "--band-height", str(band_h), "--streak", str(streak), "--idle", repr(idle_h)]
        if einstein:
            cmd += ["--einstein"]
        cmd += ["--calendar", cal_path] if cal_path else ["--fake-calendar"]
    if not run(cmd):
        return None
    data = np.fromfile(raw, np.uint8)
    os.remove(raw)
    if data.size != n * out_h * W * 3:
        print(f"C++ 프로그램 프레임 크기가 맞지 않음 ({data.size} 바이트)", file=sys.stderr)
        return None
    return list(data.reshape(n, out_h, W, 3))


if __name__ == "__main__":
    sys.exit(main())
