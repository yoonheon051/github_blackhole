"""C++ 판 계산이 Python 판(render.py·effects.py·triggers.py)과 같은지 수치로 확인. 다르면 1 로 끝남 (CI)

  cmake -S wallpaper_cpp/linux -B build_linux && cmake --build build_linux -j
  python wallpaper_cpp/tests/check_parity.py build_linux/bh_parity_dump

  - geom : 빛 길 표(BakeGeometry)·원반 무늬(ComputeDiskTexture) 배열을 원소마다
  - fx   : 사건 효과 빛 점 목록 (Python 이 쓴 난수를 C++ 에 그대로 넣어서)
  - calc : 크기·열기·자전·언어 비중·스트릭/쉰 시간
  - 설정값: render.py·triggers.py·constants.h·셰이더의 같은 이름 값
그림(래스터)이 아니라 배열·목록을 직접 비교해서 작은 차이도 잡음. 허용 오차는 float32 계산 차이 정도
"""
import datetime as dt
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
TMP = tempfile.mkdtemp(prefix="bh_parity_")
os.environ["LOCALAPPDATA"] = TMP          # render.py 디스크 캐시를 쓰지 않게 (매번 새로 계산)
sys.path.insert(0, ROOT)

import numpy as np  # noqa: E402

import effects  # noqa: E402
import render  # noqa: E402
import triggers as tg  # noqa: E402

EXE = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build_linux", "bh_parity_dump")
fails = []


def check(ok, what):
    print(f"{'OK  ' if ok else 'FAIL'} {what}")
    if not ok:
        fails.append(what)


# ---------------- 설정값 ----------------
def constants():
    """같은 이름의 설정값이 render.py·triggers.py·constants.h·두 셰이더에서 모두 같은지 (한 곳만 바꾸는 실수 막기)"""
    import re
    src = os.path.join(ROOT, "wallpaper_cpp", "src")
    num = r"([-+0-9.eE\s*/()]+?)f?"
    def read(path, pattern):
        text = open(os.path.join(src, path), encoding="utf-8-sig").read()
        out = {}
        for m in re.finditer(pattern, text, re.M):
            for name, val in re.findall(r"([A-Z_][A-Z0-9_]*)\s*=\s*" + num + r"\s*(?:,|;)", m.group(0)):
                try:
                    out[name] = float(eval(val, {}))   # 24 * 7 같은 식
                except Exception:  # noqa: BLE001
                    pass
        return out
    cpp = read("physics/constants.h", r"^constexpr [^\n]*;")
    hlsl = read("gfx/shaders/hole.hlsl", r"^static const [^\n]*;")
    glsl = read("gles/shaders/hole.frag", r"^const [^\n]*;")
    py = {k: float(v) for mod in (render, tg) for k, v in vars(mod).items()
          if k.isupper() and isinstance(v, (int, float)) and not isinstance(v, bool)}
    check(len(cpp) >= 25, f"설정값: constants.h 에서 {len(cpp)}개 읽음")
    for where, vals in (("constants.h", cpp), ("hole.hlsl", hlsl), ("hole.frag", glsl)):
        for k, v in vals.items():
            if k in py:
                check(abs(py[k] - v) < 1e-9, f"설정값 {k}: Python {py[k]} / {where} {v}")
    missing = sorted(k for k in cpp if k not in py and k not in ("kPi", "TEX_R", "TEX_LEVELS"))
    check(not missing, f"설정값: constants.h 에만 있는 이름 {missing}")
    check(set(hlsl) == set(glsl) and all(hlsl[k] == glsl[k] for k in hlsl), f"설정값: hole.hlsl {hlsl} = hole.frag {glsl}")


# ---------------- geom ----------------
GEOM_TOL = {   # 이름: 최대 절대 차이 (값 범위: dAmp ~1.5, lens ~400 px)
    "dAmp": 1e-3, "dOm": 1e-3, "shadow": 1e-4, "glow": 1e-3, "th": 1e-5, "lensX": 1e-2, "lensY": 1e-2,
}


def geom(size, scale, spin):
    prefix = os.path.join(TMP, f"g{size}")
    subprocess.run([EXE, "geom", str(size), str(scale), str(spin), prefix], check=True)
    ld = lambda name: np.fromfile(f"{prefix}.{name}.f32", np.float32).astype(np.float64)
    r = render.BlackHoleRenderer(size, scale, spin=spin)
    tag = f"geom {size}px scale {scale} spin {spin}"
    n = size * size
    dyn = r.act[:r.n_dyn]
    amp = ld("dAmp")
    cdyn = np.flatnonzero(amp > 0)
    cact = np.flatnonzero((amp > 0) | (ld("shadow") > 0) | (ld("glow") > 0))
    lim = max(2, n // 1000)   # 경계 픽셀 몇 개는 float 차이로 갈릴 수 있음
    check(len(np.setxor1d(dyn, cdyn)) <= lim, f"{tag}: 원반 픽셀 집합 (차이 {len(np.setxor1d(dyn, cdyn))})")
    check(len(np.setxor1d(r.act, cact)) <= lim, f"{tag}: 그리는 픽셀 집합 (차이 {len(np.setxor1d(r.act, cact))})")
    both = np.intersect1d(dyn, cdyn)
    full = lambda arr: (lambda f: (f.__setitem__(dyn, arr), f)[1])(np.zeros(n, np.float64))
    pairs = {"dAmp": (full(r.d_amp)[both], amp[both]), "dOm": (full(r.d_om)[both], ld("dOm")[both])}
    act_both = np.intersect1d(r.act, cact)
    pairs["shadow"] = (r.shadow.reshape(-1)[act_both], ld("shadow")[act_both])
    pairs["glow"] = (r.glow_base.reshape(-1)[act_both], ld("glow")[act_both])
    pairs["th"] = (r.th.reshape(-1), ld("th"))
    pairs["lensX"] = (r.lens_x.reshape(-1), ld("lensX"))
    pairs["lensY"] = (r.lens_y.reshape(-1), ld("lensY"))
    for name, (a, b) in pairs.items():
        d = float(np.abs(a - b).max()) if len(a) else 0.0
        check(d <= GEOM_TOL[name], f"{tag}: {name} 최대 차이 {d:.2e} (허용 {GEOM_TOL[name]:.0e})")
    dphi = (full(r.d_phi)[both] - ld("dPhi")[both] + np.pi) % (2 * np.pi) - np.pi   # 2π 감김
    d = float(np.abs(dphi).max()) if len(both) else 0.0
    check(d <= 1e-4, f"{tag}: dPhi 최대 차이 {d:.2e} (허용 1e-04)")
    rows = int((np.round(full(r.d_base.astype(np.float32))[both] / render.TEX_P) != np.round(ld("texRow")[both])).sum())
    check(rows <= lim, f"{tag}: 무늬 줄 다른 픽셀 {rows}")


def textures():
    prefix = os.path.join(TMP, "g64")
    subprocess.run([EXE, "geom", "64", "0.8", "0", prefix], check=True)
    tex = render._disk_textures()
    for k in range(2):
        d = float(np.abs(tex[k] - np.fromfile(f"{prefix}.tex{k}.f32", np.float32)).max())
        check(d <= 1e-5, f"원반 무늬 {k}: 최대 차이 {d:.2e} (허용 1e-05)")


# ---------------- fx ----------------
class RecordRng:
    """effects.py 가 쓰는 난수를 기록해서 C++ 에 그대로 넘김"""

    def __init__(self, seed):
        self.rng, self.values = np.random.default_rng(seed), []

    def uniform(self, lo, hi):
        v = float(self.rng.random())
        self.values.append(v)
        return lo + (hi - lo) * v


def fx(spec, scale, t, today, size=864):
    tint = np.array([0.8, 0.6, 1.0], np.float32)
    rec, on = [], [False]
    orig = effects.HoleEffects._splat

    def spy(self, i, j, sig, amp, color):
        if on[0]:
            keep = amp > 1e-3
            col = np.asarray(color, np.float32)
            col = np.broadcast_to(col, (len(amp), 3)) if col.ndim == 1 else col
            for a, b, s, m, cc in zip(i[keep], j[keep], sig[keep], amp[keep], col[keep]):
                rec.append((2 * a + 0.5, 2 * b + 0.5, 2 * s, m, *cc))   # 반 해상도 → 제 해상도 픽셀
        return orig(self, i, j, sig, amp, color)

    effects.HoleEffects._splat = spy
    try:
        e = effects.HoleEffects(size)
        e.rng = RecordRng(4)
        e.set_ambient(today, 0.0)
        for item in filter(None, spec.split(",")):
            kind, _, n = item.partition(":")
            e.trigger(kind, int(n or 1), 0.0)
        ts = np.arange(0, t + 1e-6, 1 / 30)
        for k, tt in enumerate(ts):
            on[0] = k == len(ts) - 1
            e.render(float(tt), scale, tint)
    finally:
        effects.HoleEffects._splat = orig
    rand = os.path.join(TMP, "fx_rand.txt")
    with open(rand, "w") as f:
        f.write("\n".join(repr(v) for v in e.rng.values))
    out = subprocess.run([EXE, "fx", str(size), str(scale), *map(str, tint), str(t), str(today), spec, rand],
                         capture_output=True, text=True, check=True).stdout.splitlines()
    cpp = np.array([list(map(float, ln.split())) for ln in out if not ln.startswith("#")]).reshape(-1, 7)
    py = np.array(rec).reshape(-1, 7)
    tag = f"fx '{spec or '(오늘만)'}' t={t}"
    check(len(py) == len(cpp) and len(py) > 0, f"{tag}: 빛 점 수 Python {len(py)} / C++ {len(cpp)}")
    if len(py) == len(cpp) and len(py):
        key = lambda a: a[np.lexsort((a[:, 1], a[:, 0]))]
        d = np.abs(key(py) - key(cpp)).max(0)
        check(d[:3].max() <= 1e-3 and d[3:].max() <= 1e-4,
              f"{tag}: 최대 차이 위치 {d[:2].max():.1e} px, 크기 {d[2]:.1e}, 세기 {d[3]:.1e}, 색 {d[4:].max():.1e}")


# ---------------- calc ----------------
def calc():
    today = dt.date.today()
    cases = []
    for n in (-3, 0, 1, 5, 20, 39, 200):
        cases.append((f"scale {n}", f"{tg.contrib_to_scale(n):.7f}"))
    for h in (-1.0, 0.0, 5.0, 30.0, 100.0, 500.0):
        cases.append((f"heat {h}", f"{tg.idle_to_heat(h):.7f}"))
    for s in (-2, 0, 3, 7, 30):
        cases.append((f"spin {s}", f"{tg.streak_to_spin(s):.7f}"))
    for sc in ({"Python": 3, "Kotlin": 1}, {"Haskell": 98, "Python": 2}, {"Haskell": 60, "Python": 40},
               {"Python": 5, "Go": 3, "Rust": 1, "C": 0.5}, {"Nix": 3, "Makefile": 1}, {"C++": 2, "C#": 2, "Go": 2, "Lua": 2},
               {}, {"Python": 0}):
        want = "".join(f"{k}={v:.7f};" for k, v in tg.pick_shares(sc).items())
        cases.append(("shares " + ";".join(f"{k}={v}" for k, v in sc.items()), want))
    for cal in ({0: 1, -1: 2, -3: 1}, {-1: 1, -2: 1}, {-4: 3}, {}, {0: 0, -1: 0}):
        py_cal = [(today + dt.timedelta(days=d), c) for d, c in sorted(cal.items())]
        st, idle = tg.streak_and_idle(py_cal, today)
        cases.append(("streak " + ",".join(f"{d}:{c}" for d, c in cal.items()), (st, idle)))
    r = subprocess.run([EXE, "calc"], input="\n".join(c for c, _ in cases) + "\n", capture_output=True, text=True,
                       check=True)
    got = r.stdout.splitlines()
    check(len(got) == len(cases), f"calc: 답 {len(got)}줄 / 질문 {len(cases)}줄")
    for (q, want), g in zip(cases, got):
        if q.startswith("streak"):
            s, i = g.split()
            ok = int(s) == want[0] and abs(float(i) - want[1]) < 0.01
            want = f"{want[0]} {want[1]:.4f}"
        elif q.startswith("shares"):
            pw = dict(kv.split("=") for kv in want.split(";") if kv)
            pg = dict(kv.split("=") for kv in g.split(";") if kv)
            ok = list(pw) == list(pg) and all(abs(float(pw[k]) - float(pg[k])) < 1e-6 for k in pw)
        else:
            ok = abs(float(g) - float(want)) < 1e-5
        check(ok, f"calc {q!r}: Python {want} / C++ {g}")


if __name__ == "__main__":
    constants()
    calc()
    textures()
    for args in ((256, 0.8, 0.3), (200, 0.55, 0.0), (240, 1.0, 0.6)):
        geom(*args)
    # 늦은 시각(release 9초)은 효과가 사그라지는 끝 부분까지 봄
    for spec, t in (("commit:3,merge:1", 1.5), ("release:1", 2.0), ("release:1,merge:1", 9.0), ("repo:1", 1.0),
                    ("commit:2", 4.5), ("", 0.7)):
        fx(spec, 0.8, t, 3)
    print(f"\n{'모두 같음' if not fails else f'다른 것 {len(fails)}개'}")
    sys.exit(1 if fails else 0)
