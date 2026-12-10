"""C++ 깃허브 트리거(github/triggers.*)가 Python 판(triggers.py)과 같은 값을 내는지 비교

같은 시각에 둘 다 깃허브를 확인해서 언어 비중·최근 7일 contribution·스트릭·쉰 시간·오늘 contribution 을 비교한다.
C++ 은 blackhole.exe --check-github 로 한 번 확인하고 state.json 에 저장한 값을 읽음 (옵션 없이 확인에 성공하면 저장하는 건 평소와 같음).
gh CLI 로그인이 필요하다.

  python wallpaper_cpp/tests/compare_triggers.py
"""
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "_lib"))
sys.path.insert(0, ROOT)

import triggers as tg  # noqa: E402

DEFAULT_EXE = os.path.join(os.environ.get("LOCALAPPDATA", ""), "github_blackhole", "build_cpp", "Release", "blackhole.exe")


def main():
    exe = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_EXE
    py = {
        "langs": tg.github_languages(),
        "contrib": tg.github_contributions(),
    }
    cal = tg.github_calendar()
    py["streak"], py["idle_h"] = tg.streak_and_idle(cal)
    py["today"] = dict(cal).get(tg.dt.date.today(), 0)

    t0 = time.time()
    r = subprocess.run([exe, "--check-github"])
    with open(tg.STATE_FILE, encoding="utf-8") as f:
        cpp = json.load(f)
    if r.returncode != 0 or cpp.get("saved_at", 0) < t0 - 1:
        print("C++ 확인 실패 (blackhole_cpp.log 참고)")
        sys.exit(1)

    ok = True
    for k in ("contrib", "streak", "today"):
        same = py[k] == cpp[k]
        ok &= same
        print(f"{k:8s} Python {py[k]!s:>8}  C++ {cpp[k]!s:>8}  {'같음' if same else '다름'}")
    same = abs(py["idle_h"] - cpp["idle_h"]) < 0.05   # 두 확인 사이 몇 초 차이
    ok &= same
    print(f"idle_h   Python {py['idle_h']:8.3f}  C++ {cpp['idle_h']:8.3f}  {'같음' if same else '다름'}")
    same = py["langs"].keys() == cpp["langs"].keys() and all(abs(py["langs"][k] - cpp["langs"][k]) < 1e-3 for k in py["langs"])
    ok &= same
    print(f"langs    Python {tg.describe_langs(py['langs'])}  C++ {tg.describe_langs(cpp['langs'])}  {'같음' if same else '다름'}")
    print("모두 같음" if ok else "다른 값이 있음")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
