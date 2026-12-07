"""블랙홀 모양을 바꾸는 트리거

- 색: 깃허브에서 최근 작업한 저장소들의 주 언어 (최근일수록 가중치 큼) → 그 언어의 깃허브 색
- 크기: 최근 5시간 동안 쓴 Claude Code 토큰 양 → 많이 쓸수록 블랙홀이 커지고, 시간이 지나면 다시 작아짐

백그라운드 스레드가 주기적으로 값을 갱신하고, 화면 쪽은 target_tint / target_scale 만 읽어 갑니다.
"""
import datetime as dt
import json
import math
import os
import shutil
import subprocess
import threading
import time

# ---------------- 설정 ----------------
USAGE_WINDOW_H = 5            # Claude 사용량을 셀 기간 (시간). Claude 사용 한도도 5시간 단위
USAGE_FULL = 2_000_000        # 이 토큰 수에 닿으면 최대 크기
MIN_SCALE, MAX_SCALE = 0.55, 1.0
USAGE_POLL_S = 60             # 사용량 확인 주기 (초)
GITHUB_POLL_S = 15 * 60       # 깃허브 확인 주기 (초)
GITHUB_DAYS = 14              # 이 기간 안에 푸시한 저장소만 봄
CLAUDE_LOG_DIR = os.path.expanduser(r"~\.claude\projects")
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
DEFAULT_TINT = (1.0, 0.55, 0.2)   # 언어를 모를 때: 주황
NO_WINDOW = 0x08000000


def lang_tint(lang):
    """언어 색을 빛나는 색으로 (가장 밝은 채널을 1로 맞춤)"""
    hx = LANG_COLORS.get(lang or "")
    if not hx:
        return DEFAULT_TINT
    r, g, b = (int(hx[i:i + 2], 16) / 255 for i in (1, 3, 5))
    m = max(r, g, b, 1e-3)
    return (r / m, g / m, b / m)


def usage_to_scale(tokens):
    f = math.log1p(tokens / 20_000) / math.log1p(USAGE_FULL / 20_000)
    f = min(max(f, 0.0), 1.0)
    return MIN_SCALE + (MAX_SCALE - MIN_SCALE) * f


class ClaudeUsage:
    """~/.claude/projects 의 대화 기록(jsonl)에서 최근 사용 토큰을 셈. 새로 추가된 줄만 이어서 읽음"""

    def __init__(self):
        self.offsets = {}     # 파일 경로 -> 읽은 위치
        self.events = {}      # (메시지 id, 요청 id) -> (시각, 토큰)

    def poll(self):
        now = time.time()
        start = now - USAGE_WINDOW_H * 3600
        for dp, _, files in os.walk(CLAUDE_LOG_DIR, onerror=lambda e: None):
            for fn in files:
                if fn.endswith(".jsonl"):
                    self._read_new(os.path.join(dp, fn), start)
        self.events = {k: v for k, v in self.events.items() if v[0] >= start}
        return sum(v[1] for v in self.events.values())

    def _read_new(self, path, start):
        try:
            st = os.stat(path)
        except OSError:
            return
        off = self.offsets.get(path, 0)
        if st.st_mtime < start or st.st_size <= off:
            if st.st_size < off:
                self.offsets[path] = 0
            return
        try:
            with open(path, "rb") as fh:
                fh.seek(off)
                data = fh.read()
        except OSError:
            return
        end = data.rfind(b"\n") + 1      # 아직 쓰는 중인 마지막 줄은 다음에 읽음
        self.offsets[path] = off + end
        for line in data[:end].splitlines():
            if b'"usage"' not in line:
                continue
            try:
                d = json.loads(line)
                m = d.get("message") or {}
                u = m.get("usage")
                if not u:
                    continue
                ts = dt.datetime.fromisoformat(d["timestamp"].replace("Z", "+00:00")).timestamp()
            except (ValueError, KeyError, TypeError):
                continue
            if ts < start:
                continue
            tokens = (u.get("input_tokens", 0) + u.get("cache_creation_input_tokens", 0)
                      + u.get("output_tokens", 0))   # 캐시에서 다시 읽은 토큰은 뺌
            self.events[(m.get("id"), d.get("requestId"))] = (ts, tokens)


def github_language():
    """최근 푸시한 저장소들의 주 언어 중 가장 비중 큰 것 (gh CLI 로그인 필요)"""
    gh = shutil.which("gh")
    if not gh:
        return None
    r = subprocess.run([gh, "api", "user/repos?sort=pushed&per_page=20"], capture_output=True,
                       text=True, encoding="utf-8", timeout=30, creationflags=NO_WINDOW)
    if r.returncode != 0:
        return None
    now = dt.datetime.now(dt.timezone.utc)
    score = {}
    for repo in json.loads(r.stdout):
        lang, pushed = repo.get("language"), repo.get("pushed_at")
        if not lang or not pushed:
            continue
        age = (now - dt.datetime.fromisoformat(pushed.replace("Z", "+00:00"))).total_seconds() / 86400
        if age > GITHUB_DAYS:
            continue
        score[lang] = score.get(lang, 0) + math.exp(-age / 3)   # 최근일수록 큰 가중치
    return max(score, key=score.get) if score else None


class Triggers:
    def __init__(self, lang_override=None, tokens_override=None):
        self.lang = lang_override
        self.tokens = tokens_override if tokens_override is not None else 0
        self.target_tint = lang_tint(self.lang)
        self.target_scale = usage_to_scale(self.tokens)
        self._lang_fixed = lang_override is not None
        self._tokens_fixed = tokens_override is not None
        self._usage = ClaudeUsage()

    def start(self):
        threading.Thread(target=self._loop, daemon=True).start()
        return self

    def _loop(self):
        last_gh = -1e9
        while True:
            now = time.time()
            if not self._tokens_fixed:
                try:
                    self.tokens = self._usage.poll()
                    self.target_scale = usage_to_scale(self.tokens)
                except Exception as e:  # noqa: BLE001  기록 읽기 실패해도 블랙홀은 계속 돌아가게
                    self._log(f"사용량 읽기 실패: {e}")
            if not self._lang_fixed and now - last_gh > GITHUB_POLL_S:
                last_gh = now
                try:
                    lang = github_language()
                    if lang:
                        self.lang = lang
                        self.target_tint = lang_tint(lang)
                except Exception as e:  # noqa: BLE001
                    self._log(f"깃허브 확인 실패: {e}")
            self._log()
            time.sleep(USAGE_POLL_S)

    def _log(self, err=None):
        line = (f"{time.strftime('%Y-%m-%d %H:%M:%S')}  언어: {self.lang or '모름(주황)'}  "
                f"최근 {USAGE_WINDOW_H}시간 Claude 토큰: {self.tokens:,}  크기: {self.target_scale:.2f}")
        if err:
            line += f"  ({err})"
        try:
            with open(STATUS_FILE, "w", encoding="utf-8") as f:
                f.write(line + "\n")
        except OSError:
            pass
