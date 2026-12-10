"""블랙홀 배경화면 - 리눅스(GNOME) 판

GNOME(우분투 24.04, Wayland/X11)에서는 바탕화면 아이콘 뒤에 창을 붙일 수 없어서
Windows 판(wallpaper_cpp) 방식은 쓸 수 없다. 대신 깃허브 값(언어 색·7일 contribution 크기·
스트릭 자전·쉰 시간 식음)으로 화면 크기에 맞는 블랙홀을 그린다.
  - 기본: 한 장을 그려 GNOME 배경화면으로 지정 (그릴 때마다 원반이 조금씩 돌아간 모습)
  - --video: 이음매 없이 반복되는 영상을 만들어 Hanabi 확장(움직이는 배경화면)에 지정

깃허브 값 가져오기:
  - gh CLI 에 로그인돼 있으면 Windows 판과 같이 직접 조회 (비공개 포함, 스트릭·쉰 시간까지)
  - 없으면 Actions 가 만든 output 브랜치의 status.json (공개 값, 언어·크기만) 을 씀

실행:
  python3 blackhole_linux.py              # 한 번 그리고 배경화면으로 지정
  python3 blackhole_linux.py --loop       # 15분마다 다시 그림
  python3 blackhole_linux.py --video --loop   # 움직이는 배경 (값이 바뀔 때만 영상을 다시 만듦)
  python3 blackhole_linux.py --restore    # 원래 배경화면으로 되돌림
  테스트: --lang Python:3,Kotlin:2  --contrib 40  --streak 14  --idle 120  --size 2560x1440
"""
import argparse
import datetime as dt
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "_lib"))
sys.path.insert(0, HERE)
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

import render  # noqa: E402
import triggers as tg  # noqa: E402

SIZE_RATIO = 0.8                 # 화면 높이 대비 블랙홀 최대 크기 (Windows 판과 같음)
POLL_S = tg.GITHUB_POLL_S        # --loop 주기 (15분)
DATA_DIR = os.path.join(os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share"),
                        "github_blackhole")
BACKUP = os.path.join(DATA_DIR, "original_wallpaper.json")
BG_SCHEMA = "org.gnome.desktop.background"
BG_KEYS = ("picture-uri", "picture-uri-dark", "picture-options")


# ---------------- GNOME 배경화면 ----------------
def gs_get(key):
    return subprocess.run(["gsettings", "get", BG_SCHEMA, key], capture_output=True, text=True).stdout.strip()


def gs_set(key, value):
    subprocess.run(["gsettings", "set", BG_SCHEMA, key, value], check=True)


def backup_original():
    """처음 한 번만 원래 배경화면 설정을 저장 (이미 블랙홀이면 저장하지 않음)"""
    if os.path.exists(BACKUP):
        return
    cur = {k: gs_get(k) for k in BG_KEYS}
    if DATA_DIR in cur["picture-uri"]:
        return
    os.makedirs(DATA_DIR, exist_ok=True)
    with open(BACKUP, "w", encoding="utf-8") as f:
        json.dump(cur, f)


def restore_original():
    try:
        with open(BACKUP, encoding="utf-8") as f:
            cur = json.load(f)
    except OSError:
        print("저장된 원래 배경화면이 없음")
        return
    for k, v in cur.items():
        if v:
            gs_set(k, v)
    os.remove(BACKUP)
    print("원래 배경화면으로 되돌림")


def apply_wallpaper(img):
    """파일 이름을 매번 바꿔야 GNOME 이 새 그림을 다시 읽음. 예전 파일은 지움"""
    os.makedirs(DATA_DIR, exist_ok=True)
    path = os.path.join(DATA_DIR, f"wallpaper-{int(time.time())}.png")
    Image.fromarray(img).save(path)
    uri = "file://" + path
    gs_set("picture-options", "'zoom'")
    gs_set("picture-uri", f"'{uri}'")
    gs_set("picture-uri-dark", f"'{uri}'")
    for name in os.listdir(DATA_DIR):
        p = os.path.join(DATA_DIR, name)
        if name.startswith("wallpaper-") and p != path:
            try:
                os.remove(p)
            except OSError:
                pass
    return path


def screen_size():
    """가장 큰 모니터 해상도. 못 찾으면 1920x1080"""
    best = None
    try:   # Wayland 에서도 XWayland 로 해상도가 보임
        out = subprocess.run(["xrandr", "--current"], capture_output=True, text=True, timeout=5).stdout
        for w, h in re.findall(r"(\d+)x(\d+)\s+[\d.]+\*", out):
            w, h = int(w), int(h)
            if best is None or w * h > best[0] * best[1]:
                best = (w, h)
    except (OSError, subprocess.SubprocessError):
        pass
    return best or (1920, 1080)


# ---------------- 깃허브 값 ----------------
def repo_owner():
    try:
        url = subprocess.run(["git", "-C", HERE, "remote", "get-url", "origin"],
                             capture_output=True, text=True).stdout
        m = re.search(r"github\.com[:/]([^/]+)/", url)
        return m.group(1) if m else None
    except OSError:
        return None


def gh_ready():
    gh = shutil.which("gh")
    return bool(gh) and subprocess.run([gh, "auth", "status"], capture_output=True).returncode == 0


VALUES_CACHE = os.path.join(DATA_DIR, "values.json")   # 지난번에 다 받은 값 (C++ 판과 같은 파일·모양)


def _finite(x, default=0.0):
    try:
        x = float(x)
    except (TypeError, ValueError):
        return default
    return x if math.isfinite(x) else default


def _load_cache():
    try:
        with open(VALUES_CACHE, encoding="utf-8") as f:
            c = json.load(f)
        return c if isinstance(c, dict) else None
    except (OSError, ValueError):
        return None


def _save_cache(v):
    os.makedirs(DATA_DIR, exist_ok=True)
    tmp = VALUES_CACHE + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump({"langs": v["langs"], "contrib": v["contrib"], "streak": v["streak"], "idle_h": v["idle_h"],
                   "today": v["today"], "date": dt.date.today().isoformat(), "saved_at": time.time()}, f)
    os.replace(tmp, VALUES_CACHE)   # 한 번에 바꿔 끼움


def _fill_from_cache(v, got, c):
    """못 받은 값을 지난 값으로 채움 (C++ 판 FillFromCache 와 같음)"""
    if "contrib" not in got:
        v["contrib"] = int(min(max(_finite(c.get("contrib")), 0), 1e6))
    if "langs" not in got:
        langs = c.get("langs") if isinstance(c.get("langs"), dict) else {}
        v["langs"] = {k: _finite(w) for k, w in langs.items() if _finite(w) > 0}
    if "calendar" not in got:
        v["streak"] = int(min(max(_finite(c.get("streak")), 0), 1e6))
        saved = _finite(c.get("saved_at"))
        # 쉰 시간은 저장한 뒤로 지난 시간만큼 더함. 오늘 contribution 은 같은 날일 때만
        v["idle_h"] = min(max(_finite(c.get("idle_h")), 0), 1e6) + (max(time.time() - saved, 0) / 3600 if saved > 0 else 0)
        same_day = c.get("date") == dt.date.today().isoformat()
        v["today"] = int(min(max(_finite(c.get("today")), 0), 1e6)) if same_day else 0


def fetch_values(a):
    """{langs, contrib, streak, idle_h, today, source}. 받지 못한 값은 지난번 값 (그것도 없으면 기본값)"""
    v = {"langs": {}, "contrib": 0, "streak": 0, "idle_h": 0.0, "today": 0, "source": "기본값"}
    got = set()
    if gh_ready():
        v["source"] = "gh CLI"
        for key, get in (("contrib", lambda: tg.github_contributions()),
                         ("langs", lambda: tg.github_languages()),
                         ("calendar", lambda: tg.github_calendar())):
            try:
                r = get()
            except Exception as e:  # noqa: BLE001
                print(f"gh 조회 실패 ({key}): {e}", file=sys.stderr)
                continue
            if key == "calendar":
                v["streak"], v["idle_h"] = tg.streak_and_idle(r)
                v["today"] = r[-1][1] if r and r[-1][0] == dt.date.today() else 0
            else:
                v[key] = r
            got.add(key)
    else:
        login = a.login or repo_owner()
        url = f"https://raw.githubusercontent.com/{login}/github_blackhole/output/status.json"
        try:
            with urllib.request.urlopen(url, timeout=15) as r:
                st = json.load(r)
            v.update(langs=st.get("languages", {}), contrib=st.get("contributions_7d", 0),
                     source=f"status.json ({login}, {st.get('updated_at', '?')})")
            got.update(("contrib", "langs"))
            if "idle_h" in st:   # 쉰 시간: Actions 가 잰 값 + 그 뒤로 지난 시간 (C++·Android 판과 같음)
                upd = st.get("updated_at", "")
                try:
                    ago = time.time() - dt.datetime.fromisoformat(upd.replace("Z", "+00:00")).timestamp()
                except ValueError:
                    ago = 0
                v["streak"] = st.get("streak", 0)
                v["idle_h"] = st["idle_h"] + max(ago, 0) / 3600
                v["today"] = st.get("today", 0) if st.get("date") == dt.date.today().isoformat() else 0
                got.add("calendar")
        except Exception as e:  # noqa: BLE001
            print(f"status.json 받기 실패: {e}", file=sys.stderr)
    fixed = {k for k in ("lang", "contrib", "streak", "idle") if getattr(a, k) is not None}
    if a.lang is not None:
        got.add("langs")
    if a.contrib is not None:
        got.add("contrib")
    if {"streak", "idle"} <= fixed:
        got.add("calendar")
    if got >= {"contrib", "langs", "calendar"}:
        if not fixed:   # 옵션으로 정한 값은 저장하지 않음
            try:
                _save_cache(v)
            except OSError as e:
                print(f"지난 값 저장 실패: {e}", file=sys.stderr)
    elif (c := _load_cache()) is not None:
        _fill_from_cache(v, got, c)
        v["source"] += " + 지난 값"
        print(f"받지 못한 값은 지난번 값으로 씀 ({VALUES_CACHE})", file=sys.stderr)
    if a.lang is not None:
        v["langs"] = tg.parse_langs(a.lang)
    for k in ("contrib", "streak"):
        if getattr(a, k) is not None:
            v[k] = getattr(a, k)
    if a.idle is not None:
        v["idle_h"] = a.idle
    return v


# ---------------- 그리기 ----------------
class Scene:
    """배경·블랙홀 그림 준비 (한 번). frame(t) 는 원반만 다시 계산해서 빠름"""

    def __init__(self, W, H, v):
        self.W, self.H = W, H
        self.scale = tg.contrib_to_scale(v["contrib"])
        self.heat = tg.idle_to_heat(v["idle_h"])
        k = (tg.streak_to_spin(v["streak"]) - 1.0) / max(tg.MAX_SPIN - 1.0, 1e-6)
        self.kerr = round(render.SPIN_A_MAX * min(max(k, 0.0), 1.0), 3)
        self.tint = render.cool_palette(tg.lang_palette(v["langs"]), self.heat)   # 식을수록 붉은빛
        self.dim = render.cool_dim(self.heat)
        size = self.size = int(H * SIZE_RATIO) // 2 * 2
        w, h = max(W, size), max(H, size)
        cx, cy = w // 2, h // 2
        bg, glow = render.make_space_background(w, h, cx, cy, size / 2 * render.HORIZON * self.scale)
        self.bg = np.clip(bg + glow[..., None] * np.array(render.palette_avg(self.tint)[::-1], np.float32)
                          * self.dim, 0, 1)
        self.rd = render.BlackHoleRenderer(size, self.scale, spin=self.kerr)
        self.x0, self.y0 = cx - size // 2, cy - size // 2
        sl = (slice(self.y0, self.y0 + size), slice(self.x0, self.x0 + size))
        self.sl = sl
        self.region = self.rd.lens(self.bg[sl]).reshape(-1, 3)   # 별빛 휘기는 고정이라 한 번만
        self.crop = ((h - H) // 2, (w - W) // 2)

    def disk(self, t):
        """원반 부분 (act 픽셀) 을 합친 값 (BGR float)"""
        B, G, R, al = self.rd.compute(t, self.tint)
        return np.stack([B, G, R], 1) * self.dim + (1 - al)[:, None] * self.region[self.rd.act]

    def to_image(self, act_px):
        region = self.region.copy()
        region[self.rd.act] = act_px
        bg = self.bg.copy()
        bg[self.sl] = region.reshape(self.size, self.size, 3)
        oy, ox = self.crop
        bg = bg[oy:oy + self.H, ox:ox + self.W]
        return np.ascontiguousarray((np.clip(bg[..., ::-1], 0, 1) * 255).astype(np.uint8))   # RGB

    def frame(self, t):
        return self.to_image(self.disk(t))

    def loop_frame(self, t, T):
        """이음매 없는 반복: 지금 모습과 한 바퀴 전 모습을 섞어 마지막 프레임이 첫 프레임으로 이어짐
        (tools/make_profile.py 와 같은 방법)"""
        k = t / T
        return self.to_image((1 - k) * self.disk(t + T) + k * self.disk(t))

    def describe(self):
        return f"크기 {self.scale:.2f}, 자전 {self.kerr}, 열기 {self.heat:.2f}"


# ---------------- 움직이는 배경화면 (Hanabi) ----------------
HANABI_UUID = "hanabi-extension@jeffshee.github.io"
HANABI_SCHEMA = "io.github.jeffshee.hanabi-extension"
HANABI_SCHEMA_DIR = os.path.expanduser(f"~/.local/share/gnome-shell/extensions/{HANABI_UUID}/schemas")
VIDEO_FPS = 30
VIDEO_SECONDS = 12.0
VIDEO_BITRATE = 8000           # kbps


def make_video(scene, path, fps=VIDEO_FPS, seconds=VIDEO_SECONDS):
    """이음매 없이 반복되는 WebM(VP9) 영상. ffmpeg 없이 GStreamer 로 인코딩"""
    W, H = scene.W, scene.H
    n = max(2, int(round(fps * seconds)))
    tmp = path + ".part"
    cmd = ["gst-launch-1.0", "-q", "fdsrc", "fd=0", "!",
           "rawvideoparse", f"width={W}", f"height={H}", "format=rgb", f"framerate={fps}/1", "!",
           "videoconvert", "!", "video/x-raw,format=I420", "!",
           "vp9enc", "deadline=1", "cpu-used=6", "end-usage=vbr", f"target-bitrate={VIDEO_BITRATE * 1000}",
           "row-mt=true", f"threads={os.cpu_count() or 4}", f"keyframe-max-dist={fps * 2}", "!",
           "webmmux", "!", "filesink", f"location={tmp}"]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    try:
        for i in range(n):
            p.stdin.write(scene.loop_frame(i / n * seconds, seconds).tobytes())
        p.stdin.close()
    finally:
        if p.wait() != 0:
            raise RuntimeError("gst-launch 인코딩 실패")
    os.replace(tmp, path)
    return path


def hanabi_set(key, value):
    if not os.path.isdir(HANABI_SCHEMA_DIR):
        raise RuntimeError("Hanabi 확장이 설치돼 있지 않음 (" + HANABI_SCHEMA_DIR + ")")
    subprocess.run(["gsettings", "--schemadir", HANABI_SCHEMA_DIR, "set", HANABI_SCHEMA, key, value], check=True)


def video_once(a, state):
    """값이 바뀌었을 때만 영상을 다시 만듦 (state: 지난 키를 기억하는 dict)"""
    W, H = (int(x) for x in a.size.lower().split("x")) if a.size else screen_size()
    v = fetch_values(a)
    key = json.dumps([W, H, sorted((k, round(x, 2)) for k, x in v["langs"].items()),
                      round(tg.contrib_to_scale(v["contrib"]), 3), min(v["streak"], tg.STREAK_FULL),
                      round(tg.idle_to_heat(v["idle_h"]), 2)])
    if state.get("key") == key:
        return
    scene = Scene(W, H, v)
    os.makedirs(DATA_DIR, exist_ok=True)
    t0 = time.time()
    path = make_video(scene, os.path.join(DATA_DIR, f"loop-{int(time.time())}.webm"))
    hanabi_set("video-path", f"'{path}'")
    backup_original()
    apply_wallpaper(scene.frame(0.0))     # 개요 화면·일시정지 때 보이는 정지 배경도 같은 모습으로
    for name in os.listdir(DATA_DIR):     # 예전 영상 지우기
        if name.startswith("loop-") and os.path.join(DATA_DIR, name) != path:
            try:
                os.remove(os.path.join(DATA_DIR, name))
            except OSError:
                pass
    state["key"] = key
    print(f"{time.strftime('%Y-%m-%d %H:%M:%S')}  [{v['source']}]  "
          f"언어: {tg.describe_langs(v['langs']) if v['langs'] else '기본색'}  "
          f"7일 contribution: {v['contrib']}  스트릭: {v['streak']}일  쉰 시간: {v['idle_h']:.0f}h  "
          f"({scene.describe()})  영상 {W}x{H} {time.time() - t0:.0f}초 → {path}", flush=True)


def once(a, state):
    if a.video:
        video_once(a, state)
        return
    W, H = (int(x) for x in a.size.lower().split("x")) if a.size else screen_size()
    v = fetch_values(a)
    scene = Scene(W, H, v)
    t = (time.time() / 60.0) % 1000.0   # 그릴 때마다 원반이 조금씩 돌아간 모습
    backup_original()
    path = apply_wallpaper(scene.frame(t))
    print(f"{time.strftime('%Y-%m-%d %H:%M:%S')}  [{v['source']}]  "
          f"언어: {tg.describe_langs(v['langs']) if v['langs'] else '기본색'}  "
          f"7일 contribution: {v['contrib']}  스트릭: {v['streak']}일  쉰 시간: {v['idle_h']:.0f}h  "
          f"({scene.describe()})  {W}x{H} → {path}", flush=True)


def main():
    ap = argparse.ArgumentParser(description="GNOME 블랙홀 배경화면")
    ap.add_argument("--loop", action="store_true", help=f"{POLL_S // 60}분마다 다시 확인")
    ap.add_argument("--video", action="store_true",
                    help="움직이는 배경화면: 반복 영상을 만들어 Hanabi 확장에 지정 (값이 바뀔 때만 다시 만듦)")
    ap.add_argument("--restore", action="store_true", help="원래 배경화면으로 되돌림")
    ap.add_argument("--login", help="gh 가 없을 때 status.json 을 받을 깃허브 아이디 (기본: 저장소 주인)")
    ap.add_argument("--size", help="그림 크기 (예: 2560x1440). 기본: 모니터 해상도")
    ap.add_argument("--lang")
    ap.add_argument("--contrib", type=int)
    ap.add_argument("--streak", type=int)
    ap.add_argument("--idle", type=float)
    a = ap.parse_args()
    if a.restore:
        restore_original()
        return
    state = {}
    while True:
        try:
            once(a, state)
        except Exception as e:  # noqa: BLE001  루프는 계속
            if not a.loop:
                raise
            print(f"실패: {e}", file=sys.stderr, flush=True)
        if not a.loop:
            break
        time.sleep(POLL_S)


if __name__ == "__main__":
    main()
