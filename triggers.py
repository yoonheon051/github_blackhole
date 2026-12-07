"""블랙홀 모양을 바꾸는 트리거

- 색: 깃허브에서 최근 작업한 저장소들의 주 언어 (최근일수록 가중치 큼) → 언어별 비중대로 깃허브 색을 섞음
  (언어마다 비중만큼 원반 둘레를 맡아서 같이 돌고, 경계에서 섞임)
- 크기: 최근 7일 동안의 깃허브 contribution 수 → 많을수록 강착원반(블랙홀)이 커지고, 쉬면 다시 작아짐

둘 다 gh CLI 로 가져옵니다. 바탕화면(blackhole.py)과 프로필 GIF(tools/make_profile.py)가 같은 함수를 씁니다.
- login 없이 부르면 로그인한 본인(viewer) 기준: 비공개 저장소·비공개 contribution 까지 셈
- login 을 주면 그 사용자의 공개 정보 기준 (GitHub Actions 기본 토큰으로도 동작)

백그라운드 스레드가 주기적으로 값을 갱신하고, 화면 쪽은 target_weights / target_scale 만 읽어 갑니다.
"""
import datetime as dt
import json
import math
import os
import shutil
import subprocess
import sys
import threading
import time

import numpy as np

from render import DEFAULT_TINT, palette_avg

# ---------------- 설정 ----------------
CONTRIB_DAYS = 7              # contribution 을 셀 기간 (일)
CONTRIB_FULL = 70             # 이 수에 닿으면 최대 크기 (하루 10개 꼴)
MIN_SCALE, MAX_SCALE = 0.55, 1.0
GITHUB_POLL_S = 15 * 60       # 깃허브 확인 주기 (초)
GITHUB_DAYS = 14              # 언어 계산: 이 기간 안에 푸시한 저장소만 봄
MIX_TOP = 3                   # 색을 섞을 때 비중 큰 언어 몇 개까지 쓸지
MIX_MIN_SHARE = 0.12          # 이보다 비중이 작은 언어는 섞지 않음 (색이 탁해지지 않게)
STATUS_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "status.txt")

# 깃허브(linguist) 언어 색
LANG_COLORS = {
    "Python": "#3572A5", "Kotlin": "#A97BFF", "Java": "#b07219", "JavaScript": "#f1e05a",
    "TypeScript": "#3178c6", "Dart": "#00B4AB", "HTML": "#e34c26", "CSS": "#663399",
    "C": "#555555", "C++": "#f34b7d", "C#": "#178600", "Go": "#00ADD8", "Rust": "#dea584",
    "Swift": "#F05138", "Shell": "#89e051", "PowerShell": "#012456", "Jupyter Notebook": "#DA5B0B",
    "Ruby": "#701516", "PHP": "#4F5D95", "Vue": "#41b883", "Svelte": "#ff3e00", "Lua": "#000080",
    "R": "#198CE7", "Scala": "#c22d40", "Objective-C": "#438eff", "Batchfile": "#C1F12E",
}
NO_WINDOW = 0x08000000 if sys.platform == "win32" else 0   # Windows 에서 콘솔 창 안 뜨게


def lang_tint(lang):
    """언어 색을 빛나는 색으로 (가장 밝은 채널을 1로 맞춤)"""
    hx = LANG_COLORS.get(lang or "")
    if not hx:
        return DEFAULT_TINT
    r, g, b = (int(hx[i:i + 2], 16) / 255 for i in (1, 3, 5))
    m = max(r, g, b, 1e-3)
    return (r / m, g / m, b / m)


def lang_weights(shares):
    """{언어: 비중} → ALL_LANGS 순서의 비중 벡터. 색 목록에 없는 언어는 뺌 (전부 모르면 기본색)
    언어 순서가 고정이라 비중만 서서히 바꿔도 색이 부드럽게 넘어감 (배경화면에서 씀)"""
    w = np.zeros(len(ALL_LANGS), np.float32)
    for lang, v in (shares or {}).items():
        if lang in LANG_COLORS and v > 0:
            w[ALL_LANGS.index(lang)] = v
    if w.sum() <= 0:
        w[-1] = 1.0
    return w / w.sum()


def weights_palette(w):
    """비중 벡터 → render 가 쓰는 팔레트 (K, 4)"""
    return np.column_stack([ALL_TINTS, w]).astype(np.float32)


def lang_palette(shares):
    """{언어: 비중} → 팔레트. 언어마다 비중만큼 원반 둘레를 맡아 같이 돌며 섞임"""
    return weights_palette(lang_weights(shares))


def mix_tint(shares):
    """{언어: 비중} → 빛처럼 섞은 한 가지 색 (배경 은은한 빛에 씀)"""
    return palette_avg(lang_palette(shares))


def pick_shares(score):
    """언어 점수 → 섞을 언어와 비중 (합 1). 비중 큰 MIX_TOP 개 중 MIX_MIN_SHARE 이상만"""
    known = {k: v for k, v in score.items() if k in LANG_COLORS and v > 0} or dict(score)
    tot = sum(known.values())
    if not tot:
        return {}
    top = sorted(known.items(), key=lambda kv: -kv[1])[:MIX_TOP]
    keep = [(k, v) for k, v in top if v / tot >= MIX_MIN_SHARE] or top[:1]
    s = sum(v for _, v in keep)
    return {k: v / s for k, v in keep}


def parse_langs(text):
    """테스트용 언어 지정 문자열 → 비중. 'Kotlin'  /  'Python,Kotlin'  /  'Python:3,Kotlin:1'"""
    if not text:
        return {}
    out = {}
    for part in text.split(","):
        name, _, w = part.strip().partition(":")
        if name:
            out[name.strip()] = float(w) if w else 1.0
    tot = sum(out.values()) or 1
    return {k: v / tot for k, v in out.items()}


def describe_langs(shares):
    if not shares:
        return "모름(주황)"
    return " · ".join(f"{k} {round(v * 100)}%" for k, v in sorted(shares.items(), key=lambda kv: -kv[1]))


ALL_LANGS = list(LANG_COLORS) + [None]          # None: 기본색(주황)
ALL_TINTS = np.array([lang_tint(k) for k in LANG_COLORS] + [DEFAULT_TINT], np.float32)


def contrib_to_scale(count):
    """contribution 수 → 블랙홀 크기. 처음 몇 개에 크게 반응하도록 로그 비율"""
    f = math.log1p(count / 2) / math.log1p(CONTRIB_FULL / 2)
    f = min(max(f, 0.0), 1.0)
    return MIN_SCALE + (MAX_SCALE - MIN_SCALE) * f


def _gh(*args):
    gh = shutil.which("gh")
    if not gh:
        raise RuntimeError("gh CLI 가 없음")
    r = subprocess.run([gh, *args], capture_output=True, text=True, encoding="utf-8",
                       timeout=30, creationflags=NO_WINDOW)
    if r.returncode != 0:
        raise RuntimeError((r.stderr or r.stdout).strip()[:200])
    return json.loads(r.stdout)


_CONTRIB_QUERY = """
query($from: DateTime!, $to: DateTime!%s) {
  %s {
    contributionsCollection(from: $from, to: $to) {
      contributionCalendar { totalContributions }
    }
  }
}"""


def github_contributions(login=None, days=CONTRIB_DAYS):
    """최근 days 일 동안의 contribution 수 (잔디 칸에 찍히는 것과 같은 기준)"""
    now = dt.datetime.now(dt.timezone.utc)
    frm = now - dt.timedelta(days=days)
    iso = lambda t: t.strftime("%Y-%m-%dT%H:%M:%SZ")
    if login:
        q = _CONTRIB_QUERY % (", $login: String!", "user(login: $login)")
        extra = ["-f", f"login={login}"]
    else:
        q = _CONTRIB_QUERY % ("", "viewer")
        extra = []
    d = _gh("api", "graphql", "-f", f"query={q}", "-f", f"from={iso(frm)}", "-f", f"to={iso(now)}", *extra)
    node = d["data"]["user" if login else "viewer"]
    return node["contributionsCollection"]["contributionCalendar"]["totalContributions"]


def github_languages(login=None):
    """최근 푸시한 저장소들의 주 언어별 비중 {언어: 0~1} (gh CLI 로그인 필요)"""
    path = f"users/{login}/repos?sort=pushed&per_page=20" if login else "user/repos?sort=pushed&per_page=20"
    now = dt.datetime.now(dt.timezone.utc)
    score = {}
    for repo in _gh("api", path):
        lang, pushed = repo.get("language"), repo.get("pushed_at")
        if not lang or not pushed:
            continue
        age = (now - dt.datetime.fromisoformat(pushed.replace("Z", "+00:00"))).total_seconds() / 86400
        if age > GITHUB_DAYS:
            continue
        score[lang] = score.get(lang, 0) + math.exp(-age / 3)   # 최근일수록 큰 가중치
    return pick_shares(score)


class Triggers:
    def __init__(self, lang_override=None, contrib_override=None):
        """lang_override: 'Kotlin' 또는 'Python:3,Kotlin:1' 처럼 지정하면 깃허브 대신 그 색을 씀"""
        self.langs = parse_langs(lang_override)
        self.contrib = contrib_override if contrib_override is not None else 0
        self.target_weights = lang_weights(self.langs)
        self.target_scale = contrib_to_scale(self.contrib)
        self._lang_fixed = lang_override is not None
        self._contrib_fixed = contrib_override is not None

    def start(self):
        threading.Thread(target=self._loop, daemon=True).start()
        return self

    def _loop(self):
        while True:
            errs = []
            if not self._contrib_fixed:
                try:
                    self.contrib = github_contributions()
                    self.target_scale = contrib_to_scale(self.contrib)
                except Exception as e:  # noqa: BLE001  실패해도 블랙홀은 계속 돌아가게
                    errs.append(f"contribution 확인 실패: {e}")
            if not self._lang_fixed:
                try:
                    langs = github_languages()
                    if langs:
                        self.langs = langs
                        self.target_weights = lang_weights(langs)
                except Exception as e:  # noqa: BLE001
                    errs.append(f"언어 확인 실패: {e}")
            self._log("; ".join(errs))
            time.sleep(GITHUB_POLL_S)

    def _log(self, err=None):
        line = (f"{time.strftime('%Y-%m-%d %H:%M:%S')}  언어: {describe_langs(self.langs)}  "
                f"최근 {CONTRIB_DAYS}일 contribution: {self.contrib}  크기: {self.target_scale:.2f}")
        if err:
            line += f"  ({err})"
        try:
            with open(STATUS_FILE, "w", encoding="utf-8") as f:
                f.write(line + "\n")
        except OSError:
            pass
