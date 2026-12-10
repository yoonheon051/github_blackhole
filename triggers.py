"""블랙홀 모양을 바꾸는 트리거

- 색: 최근 7일 동안 내가 한 contribution(커밋·이슈·PR·리뷰)이 있는 저장소들의 주 언어 → 언어별 비중대로 깃허브 색을 섞음
  (크기와 같은 기간·기준. 언어마다 비중만큼 원반 둘레를 맡아서 같이 돌고, 경계에서 섞임)
- 크기: 최근 7일 동안의 깃허브 contribution 수 → 많을수록 강착원반(블랙홀)이 커지고, 쉬면 다시 작아짐
- 사건(배경화면만): 커밋을 푸시하면 가스 덩어리가 감겨 들어 사라지고, PR 머지·릴리스면 핫스팟 플레어가 돎
- 열기·회전: 오래 쉬면 원반이 식어서 붉고 어두워지고, 연속으로 작업한 날(스트릭)이 길수록 빨리 돎

둘 다 gh CLI 로 가져옵니다. 리눅스 배경화면(blackhole_linux.py)과 프로필 GIF(tools/make_profile.py)가 같은 함수를 쓰고, Windows 배경화면(wallpaper_cpp)은 이것을 C++ 로 옮긴 것입니다.
- login 없이 부르면 로그인한 본인(viewer) 기준: 비공개 저장소·비공개 contribution 까지 셈
- login 을 주면 그 사용자의 공개 정보 기준 (GitHub Actions 기본 토큰으로도 동작)

백그라운드 스레드가 주기적으로 값을 갱신하고, 화면 쪽은 target_weights / target_scale 만 읽어 갑니다.
"""
import collections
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
LANG_FALLBACK_DAYS = 30       # 색: 최근 CONTRIB_DAYS 일에 언어를 알 수 있는 contribution 이 없으면 이 기간으로 봄
MIX_TOP = 3                   # 색을 섞을 때 비중 큰 언어 몇 개까지 쓸지
MIX_MIN_SHARE = 0.12          # 이보다 비중이 작은 언어는 섞지 않음 (색이 탁해지지 않게)
WATCH_POLL_S = 60             # 새 커밋·PR 머지·릴리스 확인 주기 (초)
WATCH_REPOS = 10              # 최근 푸시한 저장소 몇 개를 지켜볼지
COOL_START_H = 24             # 마지막 활동 뒤 이 시간(시간)이 지나면 식기 시작
COOL_FULL_H = 24 * 7          # 이 시간이 지나면 완전히 식음
STREAK_FULL = 14              # 스트릭이 이 날 수에 닿으면 가장 빨리 돎
MAX_SPIN = 1.6                # 가장 빠를 때 회전 속도 배율
STATUS_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "status.txt")
# 마지막으로 확인한 깃허브 값. 다음에 켤 때 이 값으로 바로 시작해서, 작은 기본 블랙홀에서 커지는 과정을 건너뜀
STATE_FILE = os.path.join(os.environ.get("LOCALAPPDATA") or os.path.join(os.path.expanduser("~"), ".cache"),
                          "github_blackhole", "state.json")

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
    """언어 점수 → 섞을 언어와 비중 (합 1). 색을 아는 언어 중 비중 큰 MIX_TOP 개, 그중 MIX_MIN_SHARE 이상만.
    비중은 모르는 언어까지 합한 전체에 대해 잼 (모르는 언어가 대부분이면 작은 언어가 색을 차지하지 않게)"""
    pos = sorted(((k, v) for k, v in score.items() if v > 0), key=lambda kv: -kv[1])
    tot = sum(v for _, v in pos)
    if not tot:
        return {}
    known = [(k, v) for k, v in pos if k in LANG_COLORS][:MIX_TOP]
    keep = [(k, v) for k, v in known if v / tot >= MIX_MIN_SHARE] or pos[:1]   # 모르는 언어면 기본색(주황)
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
    f = math.log1p(max(count, 0) / 2) / math.log1p(CONTRIB_FULL / 2)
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


# 저장소별로 센 contribution 종류. 응답도 이 순서로 읽음 (C++ 판 github/contrib_languages.cpp 와 같은 순서)
_LANG_KINDS = ("commitContributionsByRepository", "issueContributionsByRepository",
               "pullRequestContributionsByRepository", "pullRequestReviewContributionsByRepository")
_LANG_QUERY = """
query($from: DateTime!, $to: DateTime!%s) {
  %s {
    contributionsCollection(from: $from, to: $to) {
      commitContributionsByRepository { repository { primaryLanguage { name } } contributions { totalCount } }
      issueContributionsByRepository { repository { primaryLanguage { name } } contributions { totalCount } }
      pullRequestContributionsByRepository { repository { primaryLanguage { name } } contributions { totalCount } }
      pullRequestReviewContributionsByRepository { repository { primaryLanguage { name } } contributions { totalCount } }
    }
  }
}"""


def contribution_language_scores(collection):
    """contributionsCollection 응답 → {저장소 주 언어: contribution 수}
    커밋 하나, 이슈 하나, PR 하나, 리뷰 하나를 똑같이 1로 셈 (커밋은 totalCount 가 커밋 수).
    주 언어가 없는 저장소(문서뿐인 저장소 등)는 뺌"""
    score = {}
    for kind in _LANG_KINDS:
        for item in collection.get(kind) or []:
            lang = ((item.get("repository") or {}).get("primaryLanguage") or {}).get("name")
            n = (item.get("contributions") or {}).get("totalCount") or 0
            if lang and n > 0:
                score[lang] = score.get(lang, 0) + n
    return score


def _language_collection(login, days):
    now = dt.datetime.now(dt.timezone.utc)
    iso = lambda t: t.strftime("%Y-%m-%dT%H:%M:%SZ")
    if login:
        q = _LANG_QUERY % (", $login: String!", "user(login: $login)")
        extra = ["-f", f"login={login}"]
    else:
        q = _LANG_QUERY % ("", "viewer")
        extra = []
    d = _gh("api", "graphql", "-f", f"query={q}",
            "-f", f"from={iso(now - dt.timedelta(days=days))}", "-f", f"to={iso(now)}", *extra)
    return d["data"]["user" if login else "viewer"]["contributionsCollection"]


def github_languages(login=None):
    """최근 CONTRIB_DAYS 일 동안 내가 한 contribution 의 저장소 주 언어별 비중 {언어: 0~1} (gh CLI 로그인 필요)
    크기와 같은 기간·기준이라 팀원만 푸시한 저장소는 안 들어감. 그 기간에 언어를 알 수 있는 contribution 이 없으면
    LANG_FALLBACK_DAYS 일로 보고, 그래도 없으면 {} (Triggers 는 원래 색을 그대로 두고, 한 번 그리는 쪽은 기본색)"""
    for days in (CONTRIB_DAYS, LANG_FALLBACK_DAYS):
        shares = pick_shares(contribution_language_scores(_language_collection(login, days)))
        if shares:
            return shares
    return {}


def idle_to_heat(idle_h):
    """마지막 활동 뒤 지난 시간 → 원반 열기 (1: 뜨거움, 0: 완전히 식음)"""
    f = (idle_h - COOL_START_H) / (COOL_FULL_H - COOL_START_H)
    return 1.0 - min(max(f, 0.0), 1.0)


def streak_to_spin(streak):
    """연속 작업 일수 → 회전 속도 배율 (1.0 ~ MAX_SPIN)"""
    return 1.0 + (MAX_SPIN - 1.0) * min(max(streak, 0), STREAK_FULL) / STREAK_FULL


_CALENDAR_QUERY = """
query($from: DateTime!, $to: DateTime!%s) {
  %s {
    contributionsCollection(from: $from, to: $to) {
      contributionCalendar { weeks { contributionDays { date contributionCount } } }
    }
  }
}"""


def github_calendar(days=365, login=None):
    """최근 days 일의 날짜별 contribution 수 [(date, count)] (오래된 날부터). login 이 없으면 로그인한 본인"""
    now = dt.datetime.now(dt.timezone.utc)
    iso = lambda t: t.strftime("%Y-%m-%dT%H:%M:%SZ")
    if login:
        q = _CALENDAR_QUERY % (", $login: String!", "user(login: $login)")
        extra = ["-f", f"login={login}"]
    else:
        q = _CALENDAR_QUERY % ("", "viewer")
        extra = []
    d = _gh("api", "graphql", "-f", f"query={q}",
            "-f", f"from={iso(now - dt.timedelta(days=days))}", "-f", f"to={iso(now)}", *extra)
    cal = d["data"]["user" if login else "viewer"]["contributionsCollection"]["contributionCalendar"]
    out = [(dt.date.fromisoformat(day["date"]), day["contributionCount"])
           for w in cal["weeks"] for day in w["contributionDays"]]
    return sorted(out)


def streak_and_idle(calendar, today=None):
    """날짜별 contribution → (연속 작업 일수, 마지막 활동 뒤 지난 시간(시간))
    오늘 아직 안 했어도 어제까지 이어졌으면 스트릭은 살아 있는 것으로 봄"""
    today = today or dt.date.today()
    active = {d for d, c in calendar if c > 0}
    if not active:
        return 0, float(COOL_FULL_H)
    day = today if today in active else today - dt.timedelta(days=1)
    streak = 0
    while day in active:
        streak += 1
        day -= dt.timedelta(days=1)
    last = max(active)
    if last >= today:
        idle = 0.0
    else:   # 마지막 활동한 날이 끝난 때부터 셈
        end = dt.datetime.combine(last + dt.timedelta(days=1), dt.time())
        idle = max((dt.datetime.now() - end).total_seconds() / 3600, 0.0)
    return streak, idle


def _parse_time(s):
    return dt.datetime.fromisoformat(s.replace("Z", "+00:00")) if s else None


class RepoWatcher:
    """최근 푸시한 저장소들을 지켜보다가 새 커밋·PR 머지·릴리스를 찾아 사건으로 알려 줌
    (깃허브 이벤트 피드는 몇 시간씩 늦을 때가 있어서, 저장소의 pushed_at 을 직접 봄)
    처음 볼 때는 지금 상태를 기준으로만 기억하고, 그 뒤에 생긴 것만 사건으로 침"""

    def __init__(self):
        self.login = None
        self.started = dt.datetime.now(dt.timezone.utc)
        self.pushed = {}      # 저장소 → 마지막으로 본 pushed_at
        self.seen = {}        # 저장소 → 이미 본 커밋 sha / PR 번호 / 릴리스 id

    def _baseline(self, name):
        seen = set()
        for c in _gh("api", f"repos/{name}/commits?per_page=50"):
            seen.add(c["sha"])
        for p in _gh("api", f"repos/{name}/pulls?state=closed&sort=updated&direction=desc&per_page=10"):
            seen.add(f"pr{p['number']}")
        for r in _gh("api", f"repos/{name}/releases?per_page=5"):
            seen.add(f"rel{r['id']}")
        self.seen[name] = seen

    def poll(self):
        """새로 생긴 사건 목록 [(종류, 세기)]. 종류: 'commit'(세기=커밋 수), 'merge', 'release', 'repo'"""
        if self.login is None:
            self.login = _gh("api", "user")["login"]
        out = []
        for repo in _gh("api", f"user/repos?sort=pushed&per_page={WATCH_REPOS}"):
            name, pushed = repo["full_name"], repo.get("pushed_at")
            if name not in self.pushed:
                self.pushed[name] = pushed
                created = _parse_time(repo.get("created_at"))
                if created and created > self.started:   # 실행 중에 새로 만든 저장소
                    out.append(("repo", 1))
                    self.seen[name] = set()
                else:
                    self._baseline(name)
                continue
            if pushed == self.pushed[name]:
                continue
            self.pushed[name] = pushed
            out.extend(self._changes(name))
        return out

    def _changes(self, name):
        seen = self.seen.setdefault(name, set())
        out = []
        mine = 0
        for c in _gh("api", f"repos/{name}/commits?per_page=50"):
            if c["sha"] in seen:
                continue
            seen.add(c["sha"])
            who = {(c.get("author") or {}).get("login"), (c.get("committer") or {}).get("login")}
            if self.login in who:
                mine += 1
        for p in _gh("api", f"repos/{name}/pulls?state=closed&sort=updated&direction=desc&per_page=10"):
            key = f"pr{p['number']}"
            if key not in seen:
                seen.add(key)
                if p.get("merged_at"):
                    out.append(("merge", 1))
        for r in _gh("api", f"repos/{name}/releases?per_page=5"):
            key = f"rel{r['id']}"
            if key not in seen:
                seen.add(key)
                if not r.get("draft"):
                    out.append(("release", 1))
        # 기본 브랜치가 아닌 곳에 푸시하면 새 커밋이 안 보이지만, 무언가 올라온 건 맞으니 하나로 침
        out.insert(0, ("commit", max(mine, 1)))
        return out


class Triggers:
    def __init__(self, lang_override=None, contrib_override=None, demo=False,
                 streak_override=None, idle_override=None, today_override=None):
        """lang_override: 'Kotlin' 또는 'Python:3,Kotlin:1' 처럼 지정하면 깃허브 대신 그 색을 씀
        demo: 깃허브 대신 몇 초마다 가짜 사건(커밋·머지·릴리스)을 일으킴 (효과 확인용)"""
        saved = self._load_state()
        self.langs = parse_langs(lang_override) if lang_override is not None else saved.get("langs", {})
        self.contrib = contrib_override if contrib_override is not None else saved.get("contrib", 0)
        self.target_weights = lang_weights(self.langs)
        self.target_scale = contrib_to_scale(self.contrib)
        self._lang_fixed = lang_override is not None
        self._contrib_fixed = contrib_override is not None
        self.streak = streak_override if streak_override is not None else saved.get("streak", 0)
        self.idle_h = idle_override if idle_override is not None else saved.get("idle_h", 0.0)
        self._streak_fixed = streak_override is not None
        self._idle_fixed = idle_override is not None
        self.target_heat = idle_to_heat(self.idle_h)
        self.target_spin = streak_to_spin(self.streak)
        self.today_contrib = (today_override if today_override is not None   # 오늘 contribution 수
                              else saved.get("today", 0) if saved.get("date") == dt.date.today().isoformat() else 0)
        self._today_fixed = today_override is not None
        self.events = collections.deque(maxlen=50)   # 화면 쪽이 꺼내 가는 사건 [(종류, 세기)]
        self.last_event = ""
        self.demo = demo
        self._refresh = threading.Event()
        self._errs = {}

    def _load_state(self):
        """지난번 값 (없거나 깨졌으면 빈 dict). 쉰 시간은 저장한 뒤 지난 시간만큼 늘림"""
        try:
            with open(STATE_FILE, encoding="utf-8") as f:
                st = json.load(f)
            if st.get("idle_h", 0) > 0:
                st["idle_h"] += max(time.time() - st.get("saved_at", time.time()), 0) / 3600
            return st
        except (OSError, ValueError):
            return {}

    def _save_state(self):
        try:
            os.makedirs(os.path.dirname(STATE_FILE), exist_ok=True)
            with open(STATE_FILE + ".tmp", "w", encoding="utf-8") as f:
                json.dump({"langs": self.langs, "contrib": self.contrib, "streak": self.streak,
                           "idle_h": self.idle_h, "today": self.today_contrib,
                           "date": dt.date.today().isoformat(), "saved_at": time.time()}, f)
            os.replace(STATE_FILE + ".tmp", STATE_FILE)
        except OSError:
            pass

    def start(self):
        threading.Thread(target=self._loop, daemon=True).start()
        target = self._demo_loop if self.demo else self._watch_loop
        threading.Thread(target=target, daemon=True).start()
        return self

    def pop_events(self):
        out = []
        while self.events:
            out.append(self.events.popleft())
        return out

    def _push(self, kind, n):
        self.events.append((kind, n))
        self.last_event = f"{time.strftime('%H:%M')} {kind}" + (f" x{n}" if n > 1 else "")
        if not self._idle_fixed:   # 방금 활동했으니 다시 뜨거워짐
            self.idle_h = 0.0
            self.target_heat = 1.0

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
            if not (self._streak_fixed and self._idle_fixed and self._today_fixed):
                try:
                    cal = github_calendar()
                    streak, idle = streak_and_idle(cal)
                    if not self._today_fixed:
                        self.today_contrib = dict(cal).get(dt.date.today(), 0)
                    if not self._streak_fixed:
                        self.streak = streak
                        self.target_spin = streak_to_spin(streak)
                    if not self._idle_fixed:
                        self.idle_h = idle
                        self.target_heat = idle_to_heat(idle)
                except Exception as e:  # noqa: BLE001
                    errs.append(f"스트릭 확인 실패: {e}")
            self._errs["main"] = "; ".join(errs)
            if not errs and not (self._lang_fixed or self._contrib_fixed or self._streak_fixed
                                 or self._idle_fixed or self._today_fixed):
                self._save_state()     # 테스트 옵션으로 띄운 값은 저장하지 않음
            self._log()
            self._refresh.wait(GITHUB_POLL_S)   # 새 사건이 생기면 바로 다시 확인
            self._refresh.clear()

    def _watch_loop(self):
        watcher = RepoWatcher()
        while True:
            try:
                found = watcher.poll()
                for kind, n in found:
                    self._push(kind, n)
                if found:
                    self._log()
                    # contribution 수는 조금 늦게 반영돼서 잠깐 기다렸다가 크기·색·스트릭을 다시 확인
                    threading.Timer(45, self._refresh.set).start()
                self._errs["watch"] = ""
            except Exception as e:  # noqa: BLE001
                self._errs["watch"] = f"사건 확인 실패: {e}"
            time.sleep(WATCH_POLL_S)

    def _demo_loop(self):
        """효과 확인용: 커밋 몇 개 → 머지 → 커밋 → 릴리스 순서로 계속 반복"""
        script = [(3, ("commit", 3)), (7, ("merge", 1)), (6, ("commit", 1)), (5, ("commit", 6)),
                  (9, ("release", 1)), (8, None)]
        while True:
            for wait, ev in script:
                time.sleep(wait)
                if ev:
                    self._push(*ev)

    def _log(self):
        line = (f"{time.strftime('%Y-%m-%d %H:%M:%S')}  언어: {describe_langs(self.langs)}  "
                f"최근 {CONTRIB_DAYS}일 contribution: {self.contrib}  크기: {self.target_scale:.2f}  "
                f"오늘 contribution: {self.today_contrib}  스트릭: {self.streak}일 (회전 x{self.target_spin:.2f})  "
                f"쉰 시간: {self.idle_h:.0f}시간 (열기 {self.target_heat:.2f})")
        if self.last_event:
            line += f"  마지막 사건: {self.last_event}"
        err = "; ".join(e for e in self._errs.values() if e)
        if err:
            line += f"  ({err})"
        try:
            with open(STATUS_FILE, "w", encoding="utf-8") as f:
                f.write(line + "\n")
        except OSError:
            pass
