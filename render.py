"""블랙홀 그림 (numpy 만 씀. Windows 배경화면과 깃허브 프로필 GIF 가 같이 씀)

- BlackHoleRenderer: 블랙홀(강착원반·빛 고리·그림자) 계산
- make_space_background: 별이 박힌 우주 배경
- render_still: 배경 + 블랙홀을 합친 한 장 (RGB uint8)

빛 색(tint)은 (R, G, B) 한 가지 색이거나, 여러 색을 섞는 팔레트 (K, 4) 배열 [R, G, B, 비중] 이다.
팔레트면 색마다 비중만큼 원반 둘레를 나눠 맡고, 원반과 함께 돌며 경계에서 부드럽게 섞인다.
"""
import hashlib
import math
import os

import numpy as np

DEFAULT_TINT = (1.0, 0.55, 0.2)   # 언어를 모를 때: 주황

# ---------------- 설정 ----------------
SPIN_SPEED = 0.9       # 회전 속도 (원반 안쪽 끝이 도는 빠르기, 라디안/초)
DISK_INCL_DEG = 7      # 원반 면을 올려다보는 각도. 클수록 앞쪽 원반 띠가 두껍고 위로 솟은 지붕이 낮아짐
DISK_TILT = math.sin(math.radians(DISK_INCL_DEG))
ROLL_DEG = 0           # 블랙홀 전체 기울기 (양수: 원반 선이 오른쪽 위로 올라감)
DOPPLER = 0.12         # 다가오는 쪽(왼쪽)이 더 밝은 정도
DISK_GAIN = 1.35       # 원반 밝기
GLOW = 0.06            # 원반 둘레 은은한 번짐 세기
LENS_A = 9.0           # 뒤쪽 별빛이 휘는 세기. 별빛 고리(아인슈타인 링) 반지름 ≈ √(2·LENS_A) (슈바르츠실트 반지름 단위)
SPIN_A_MAX = 0.75      # 가장 오래 이어진 스트릭일 때 블랙홀 자전 빠르기 (0: 안 돎, 1: 최대)
FLOW_PERIOD = 9.0      # 원반 무늬 두 장을 번갈아 섞는 주기 (회전 각도 기준)
HORIZON = 0.24         # 그림자(검은 원) 반지름, 창 반지름 대비
B_CRIT = 1.5 * math.sqrt(3)   # 그림자 반지름 (슈바르츠실트 반지름 단위)
R_IN = 2.3             # 원반 안쪽 끝 = 가장 안쪽 안정 궤도 (슈바르츠실트 반지름 단위)
STAR_DENSITY = 1 / 700  # 픽셀당 별 개수
MIX_SHARPNESS = 2.5    # 여러 색을 섞을 때 색 경계의 선명함 (클수록 또렷, 작을수록 뿌옇게 섞임)
COOL_TINT = (1.0, 0.30, 0.10)   # 오래 쉬어서 다 식었을 때 원반 색 (어두운 붉은빛)
COOL_MIX = 0.8         # 다 식었을 때 원래 색 대신 붉은빛을 섞는 비율
COOL_DIM = 0.5         # 다 식었을 때 밝기를 줄이는 비율


def as_palette(tint):
    """(R, G, B) 또는 팔레트 → (K, 4) float32 팔레트 [R, G, B, 비중]"""
    a = np.asarray(tint, np.float32)
    if a.ndim == 1:
        return np.array([[a[0], a[1], a[2], 1.0]], np.float32)
    return a


def palette_avg(tint):
    """팔레트 전체를 빛처럼 섞은 한 가지 색 (배경 은은한 빛 등에 씀). 가장 밝은 채널을 1로"""
    p = as_palette(tint)
    w = np.clip(p[:, 3], 0, None)
    if w.sum() <= 0:
        return DEFAULT_TINT
    lin = (p[:, :3] ** 2.2 * w[:, None]).sum(0) / w.sum()
    c = lin ** (1 / 2.2)
    return tuple(float(x) for x in c / max(c.max(), 1e-3))


def cool_palette(tint, heat):
    """원반 열기(1: 뜨거움 → 0: 다 식음)에 따라 색을 붉은빛 쪽으로 바꾼 팔레트"""
    p = as_palette(tint).copy()
    cool = 1.0 - heat
    if cool > 0:
        p[:, :3] = p[:, :3] * (1 - COOL_MIX * cool) + np.array(COOL_TINT, np.float32) * (COOL_MIX * cool)
    return p


def cool_dim(heat):
    """원반 열기에 따른 밝기 배율 (식을수록 어두워짐)"""
    return 1.0 - COOL_DIM * (1.0 - heat)


def palette_colors(tint, angle):
    """각도(라디안 배열)마다의 색 → (3, N) 배열. 한 가지 색이면 그 색 그대로 (스칼라 3개)"""
    p = as_palette(tint)
    w = np.clip(p[:, 3], 0, None)
    tot = w.sum()
    use = np.flatnonzero(w > tot * 1e-3) if tot > 0 else np.array([], int)
    if len(use) <= 1:
        c = p[use[0], :3] if len(use) else np.array(DEFAULT_TINT, np.float32)
        return tuple(float(x) for x in c)
    frac = w / tot
    centers = 2 * np.pi * (np.cumsum(frac) - frac / 2)   # 비중만큼 둘레를 차지하도록 중심 배치
    acc = np.zeros((3, angle.size), np.float32)
    norm = np.zeros(angle.size, np.float32)
    for k in use:
        m = frac[k] * np.exp(MIX_SHARPNESS * (np.cos(angle - centers[k]) - 1))
        norm += m
        acc += m * p[k, :3, None]
    return acc / np.maximum(norm, 1e-6)


# ---------------- 계산 결과 저장 (다음 실행 때 바로 불러옴) ----------------
# 빛 길 표·원반 무늬·블랙홀 그림 계산은 몇 초씩 걸려서, 한 번 계산한 것은 디스크에 저장해 두고 다시 씀.
# render.py 가 바뀌면(설정값 포함) 이름이 달라져서 저절로 새로 계산함. OneDrive 동기화를 피해 로컬 폴더에 둠
CACHE_DIR = os.path.join(os.environ.get("LOCALAPPDATA") or os.path.join(os.path.expanduser("~"), ".cache"),
                         "github_blackhole")
CACHE_KEEP = 8          # 블랙홀 그림 저장본을 최근 몇 개까지 남길지
with open(os.path.abspath(__file__), "rb") as _f:
    _SRC_HASH = hashlib.md5(_f.read()).hexdigest()


def _cache_path(name, *parts):
    key = hashlib.md5(repr((_SRC_HASH,) + parts).encode()).hexdigest()[:16]
    return os.path.join(CACHE_DIR, f"{name}_{key}.npz")


def _cache_load(path):
    if not os.path.exists(path):
        return None
    try:
        with np.load(path) as z:
            return {k: z[k] for k in z.files}
    except Exception:  # noqa: BLE001  깨진 파일이면 새로 계산
        return None


def _cache_save(path, prefix=None, **arrays):
    """저장 (실패해도 그냥 넘어감). prefix 를 주면 그 이름으로 시작하는 오래된 저장본은 CACHE_KEEP 개만 남김"""
    try:
        os.makedirs(CACHE_DIR, exist_ok=True)
        tmp = f"{path}.{os.getpid()}.tmp"
        with open(tmp, "wb") as f:
            np.savez(f, **arrays)
        os.replace(tmp, path)
        if prefix:
            olds = sorted((os.path.join(CACHE_DIR, n) for n in os.listdir(CACHE_DIR)
                           if n.startswith(prefix) and n.endswith(".npz")), key=os.path.getmtime)
            for old in olds[:-CACHE_KEEP]:
                os.remove(old)
    except OSError:
        pass


_TABLE = None


def _photon_table():
    """블랙홀 옆을 지나는 빛의 길 (한 번만 계산해 두고 같이 씀)
    충돌 변수 b(빛이 블랙홀 중심에서 얼마나 비켜 가는지)마다, 빛이 돈 각도 ψ 에 따른 u = Rs/r 표.
    슈바르츠실트 블랙홀의 빛 궤도 방정식 u'' = -u + 1.5 u² 를 RK4 로 풂.
    빨려 들어간 빛은 u=2, 빠져나간 빛은 u=0 으로 표시"""
    global _TABLE
    if _TABLE is None:
        path = _cache_path("photon")
        z = _cache_load(path)
        if z is not None:
            _TABLE = (z["bg"], float(z["dpsi"]), z["U"], z["defl"])
            return _TABLE
        bg = np.concatenate([np.linspace(0.01, 2.5, 250, endpoint=False),
                             np.linspace(2.5, 2.8, 900, endpoint=False),
                             np.linspace(2.8, 8.0, 700, endpoint=False),
                             np.geomspace(8.0, 300.0, 500)]).astype(np.float64)
        n_psi = 1700
        dpsi = 3 * np.pi / (n_psi - 1)
        u = np.zeros_like(bg)
        v = 1.0 / bg
        U = np.empty((n_psi, bg.size), np.float32)
        U[0] = 0
        dead = np.zeros(bg.size, bool)
        gone = np.zeros(bg.size, bool)
        psi_end = np.full(bg.size, np.nan)      # 빛이 다시 무한히 멀어진 각도 (꺾인 각 = psi_end − π)
        f = lambda q: -q + 1.5 * q * q
        for k in range(1, n_psi):
            k1u, k1v = v, f(u)
            k2u, k2v = v + 0.5 * dpsi * k1v, f(u + 0.5 * dpsi * k1u)
            k3u, k3v = v + 0.5 * dpsi * k2v, f(u + 0.5 * dpsi * k2u)
            k4u, k4v = v + dpsi * k3v, f(u + dpsi * k3u)
            u_prev = u
            u = u + dpsi / 6 * (k1u + 2 * k2u + 2 * k3u + k4u)
            v = v + dpsi / 6 * (k1v + 2 * k2v + 2 * k3v + k4v)
            dead |= u > 1.0
            new = (u < 0) & ~dead & ~gone
            psi_end[new] = (k - 1) * dpsi + dpsi * u_prev[new] / (u_prev[new] - u[new])
            gone |= new
            u = np.where(dead, 2.0, np.where(gone, 0.0, u))
            v = np.where(dead | gone, 0.0, v)
            U[k] = u
        _TABLE = (bg, dpsi, U, psi_end - np.pi)
        _cache_save(path, bg=bg, dpsi=np.float64(dpsi), U=U, defl=_TABLE[3])
    return _TABLE


_TEX = None
TEX_R, TEX_P, TEX_LEVELS = 256, 1024, 5


def _disk_textures():
    """원반 무늬 표 (log r × 각도). 반지름 방향으론 가늘고 원 둘레 방향으론 길게 늘어난 결 (NASA 영상의 가스 줄무늬)
    멀리서 납작하게 보이는 곳에서 계단이 생기지 않게 흐리게 한 단계들도 같이 만듦"""
    global _TEX
    if _TEX is None:
        path = _cache_path("texture")
        z = _cache_load(path)
        if z is not None:
            _TEX = [z["t0"], z["t1"]]
            return _TEX
        kr = np.fft.fftfreq(TEX_R)[:, None] * TEX_R      # 반지름 방향 줄 수
        kp = np.fft.fftfreq(TEX_P)[None, :] * TEX_P      # 둘레 방향 줄 수
        out = []
        for seed in (11, 23):
            rng = np.random.default_rng(seed)

            def field(sr, sp):
                n = np.fft.ifft2(np.fft.fft2(rng.standard_normal((TEX_R, TEX_P)))
                                 * np.exp(-(kr / sr) ** 2 - (kp / sp) ** 2)).real
                return n / n.std()
            streak = field(8.0, 4.0)         # 굵고 부드러운 빛의 길 (가는 결을 많이 넣으면 국수 가락처럼 보여서 뭉뚱그림)
            clump = field(4.0, 3.0)          # 큰 덩어리
            tex = (np.clip(1.0 + 0.22 * streak, 0.35, None)
                   * np.clip(1.0 + 0.28 * clump, 0.5, None))
            tex = tex / tex.mean()
            F = np.fft.fft2(tex - 1.0)
            levels = []
            for L in range(TEX_LEVELS):
                s = 0.0 if L == 0 else 0.7 * 2 ** (L - 1)
                g = np.exp(-0.5 * ((2 * np.pi * s) ** 2) * ((kr / TEX_R) ** 2 + (kp / TEX_P) ** 2))
                levels.append(np.fft.ifft2(F * g).real)
            out.append(np.stack(levels).astype(np.float32).reshape(-1))
        _TEX = out
        _cache_save(path, t0=out[0], t1=out[1])
    return _TEX


def _smooth01(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def kerr_isco(a):
    """자전 빠르기 a 인 블랙홀의 가장 안쪽 안정 궤도 (질량 M 단위, 원반과 같은 방향으로 돌 때)"""
    z1 = 1 + (1 - a * a) ** (1 / 3) * ((1 + a) ** (1 / 3) + (1 - a) ** (1 / 3))
    z2 = math.sqrt(3 * a * a + z1 * z1)
    return 3 + z2 - math.sqrt((3 - z1) * (3 + z1 + 2 * z2))


def _kerr_warp(X, Y, a, flatten=True):
    """자전하는 블랙홀(커 블랙홀)의 그림자 모양을 흉내 내는 좌표 비틀기 (슈바르츠실트 반지름 단위)
    원반이 다가오는 쪽(왼쪽)으로 도는 빛은 블랙홀에 더 가까이 붙을 수 있어서, 그림자가 그쪽이 납작해지고
    반대쪽으로 치우침. 왼쪽·오른쪽 끝은 실제 커 블랙홀의 빛 궤도 충돌 변수에 맞춤. 멀리 갈수록 비틀기가 사라짐"""
    b_pro = (6 * math.cos(math.acos(-a) / 3) - a) / 2      # 같은 방향 빛 (왼쪽 끝)
    b_ret = (6 * math.cos(math.acos(a) / 3) + a) / 2       # 반대 방향 빛 (오른쪽 끝)
    xc, hw = (b_ret - b_pro) / 2, (b_ret + b_pro) / 2
    Xs = (X - xc) * (B_CRIT / hw)
    rho = np.hypot(Xs, Y) + 1e-6
    c, s_ = np.abs(Xs) / rho, np.abs(Y) / rho
    if flatten:   # 그림자: 왼쪽일수록 네모에 가까운 모양 → 납작한 변
        p = 2.0 + 3.0 * a * np.clip(-Xs / rho, 0, 1) ** 2
        f = (c ** p + s_ ** p) ** (1 / p)
    else:         # 원반: 부드럽게 옮기기만 (납작하게 만들면 앞쪽 원반 띠가 구불구불해짐)
        f = 1.0
    k = np.exp(-(np.hypot(X, Y) / (4 * B_CRIT)) ** 2)        # 블랙홀 근처에서만 비틂
    return X + (Xs * f - X) * k, Y + (Y * f - Y) * k


class BlackHoleRenderer:
    # 계산 뒤 저장해 두는 것들 (매 프레임·배경 칠하기에 필요한 것만)
    _SAVED = ("act", "n_dyn", "d_amp", "d_phi", "d_pc", "d_om", "d_base", "shadow_act", "glow_act",
              "lens_x", "lens_y", "_act_th")

    def __init__(self, size, scale=1.0, spin=0.0):
        """size: 그림 크기(px), scale: 블랙홀 크기 비율, spin: 블랙홀 자전 빠르기 (0~1)
        같은 크기·비율·자전으로 계산해 둔 것이 있으면 불러오고 (빠름), 없으면 계산해서 저장함"""
        path = _cache_path("view", int(size), round(float(scale), 5), round(float(spin), 5))
        z = _cache_load(path)
        if z is not None and all(k in z for k in self._SAVED):
            for k in self._SAVED:
                setattr(self, k, z[k])
            self.n_dyn = int(self.n_dyn)
            self.size, self.scale, self.spin = size, scale, float(spin)
            self.npx = size * size
            self._static_key = None
            return
        self._build(size, scale, spin)
        self._act_th = self.th.reshape(-1)[self.act]
        _cache_save(path, prefix="view_", **{k: np.asarray(getattr(self, k)) for k in self._SAVED})

    def _build(self, size, scale, spin):
        """size: 그림 크기(px), scale: 블랙홀 크기 비율 (1.0 이면 그림을 꽉 채움)

        NASA 블랙홀 시각화처럼, 화면의 각 픽셀에서 빛을 거꾸로 쏘아 블랙홀 옆을 휘어 가는 길을 따라가고
        그 빛이 강착원반의 어디에 닿는지 계산함 (처음 한 번만). 그래서
        - 원반 뒤쪽이 중력렌즈로 휘어 검은 원 위로 솟은 둥근 지붕
        - 검은 원 앞을 가로지르는 앞쪽 원반
        - 원반 아랫면이 휘어 검은 원 아래에 생기는 고리
        가 저절로 생김"""
        self.size = size
        self.scale = scale
        c = (size - 1) / 2
        yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
        px = (xx - c) / c / scale
        py = (yy - c) / c / scale
        cr, sr = math.cos(math.radians(ROLL_DEG)), math.sin(math.radians(ROLL_DEG))
        x = px * cr - py * sr
        y_up = -(px * sr + py * cr)                 # 위쪽이 +
        rs = HORIZON / B_CRIT                       # 슈바르츠실트 반지름 (창 반지름 대비)
        self.spin = float(spin)
        X, Y = x / rs, y_up / rs
        b_sh = np.hypot(X, Y)                       # 그림자·별빛 휘기용
        if self.spin > 1e-3:                        # 자전하면 그림자가 한쪽으로 납작해지고 원반 안쪽 끝이 더 가까이 붙음
            b_sh = np.hypot(*_kerr_warp(X, Y, self.spin))
            X, Y = _kerr_warp(X, Y, self.spin, flatten=False)
        r_in = R_IN * (kerr_isco(self.spin) / 6.0) ** 0.6
        b = np.hypot(X, Y)
        alpha = np.arctan2(Y, X)
        self.th = np.arctan2(-y_up, x).astype(np.float32)    # 화면 기준 각도 (고정 빛 색에 씀)
        px_b = 1.0 / (c * scale * rs)               # 한 픽셀이 b 로 얼마인지
        r_out = 1.0 / rs

        bgrid, dpsi, U, defl = _photon_table()
        n_psi, n_b = U.shape
        fb = np.interp(b, bgrid, np.arange(n_b, dtype=np.float64)).astype(np.float32)
        j0 = np.clip(fb.astype(np.int32), 0, n_b - 2)
        cb = fb - j0
        inc = math.radians(DISK_INCL_DEG)
        si, ci = math.sin(inc), math.cos(inc)
        psi1 = np.arctan2(np.sin(alpha) * ci, si) + np.pi / 2     # 빛이 원반 면을 처음 지나는 각도 (0~π)

        u_in, u_out = 1.0 / r_in, 1.0 / r_out
        frame_edge = np.clip((1.0 - np.maximum(np.abs(px), np.abs(py)) * scale) / 0.08, 0, 1)
        orders = []
        for k in range(3):                         # 1번째: 바로 보이는 원반, 2·3번째: 블랙홀을 돌아온 빛
            psi = psi1 + k * np.pi
            fk = psi / dpsi
            k0 = np.clip(fk.astype(np.int32), 0, n_psi - 2)
            a = fk - k0
            u = (U[k0, j0] * (1 - a) * (1 - cb) + U[k0 + 1, j0] * a * (1 - cb)
                 + U[k0, j0 + 1] * (1 - a) * cb + U[k0 + 1, j0 + 1] * a * cb)
            gy, gx = np.gradient(u)
            g = np.hypot(gx, gy) + 1e-5
            cov = _smooth01((u_in - u) / g + 0.5) * _smooth01((u - u_out) / g + 0.5) * frame_edge
            r = 1.0 / np.maximum(u, 1e-4)
            dx = np.sin(psi) * np.cos(alpha)
            dv = np.sin(psi) * np.sin(alpha) * si - np.cos(psi) * ci
            phi = np.arctan2(dv, dx)                # 원반 위 각도 (−90°: 앞쪽, +90°: 뒤쪽)
            orders.append((cov, r, phi))
        # 원반은 불투명: 앞에서 먼저 닿은 빛이 뒤의 것을 가림
        vis = np.ones_like(b)
        weights = []
        for cov, _, _ in orders:
            weights.append(cov * vis)
            vis = vis * (1 - cov)
        wsum = sum(weights)
        dom = np.argmax(np.stack(weights), axis=0)
        pick = lambda i: np.choose(dom, [o[i] for o in orders])
        r_d, phi_d = pick(1), pick(2)

        def prof(r, phi):
            """원반 밝기: 안쪽 끝이 밝고 바깥으로 갈수록 어두워짐. 다가오는 왼쪽이 조금 밝음"""
            fade = np.clip((r_out - r) / (r_out * 0.3), 0, 1) ** 1.2
            return (r_in / np.maximum(r, r_in)) ** 0.4 * fade * (1.0 + DOPPLER * -np.cos(phi))
        disk_amp = sum(w * prof(o[1], o[2]) for w, o in zip(weights, orders))

        # 무늬 표에서 읽을 위치 (반지름 칸은 고정, 각도 칸은 매 프레임 회전)
        lr0, lr1 = math.log(r_in), math.log(r_out)
        rho = np.log(np.clip(r_d, r_in, r_out))
        ri = np.clip(((rho - lr0) / (lr1 - lr0) * (TEX_R - 1)).round(), 0, TEX_R - 1).astype(np.int32)
        gy, gx = np.gradient(rho)
        c_r = np.hypot(gx, gy) / ((lr1 - lr0) / TEX_R)
        ez = np.exp(1j * phi_d)
        gy, gx = np.gradient(ez)
        c_p = np.hypot(np.abs(gx), np.abs(gy)) / (2 * np.pi / TEX_P)
        lvl = np.clip(np.round(np.log2(np.maximum(np.maximum(c_r, c_p * 0.7), 1.0))), 0, TEX_LEVELS - 1)
        tex_base = (lvl.astype(np.int32) * (TEX_R * TEX_P) + ri * TEX_P)
        omega = (r_in / np.clip(r_d, r_in, None)) ** 1.5      # 안쪽일수록 빨리 돎 (케플러 회전)

        # 가는 빛 고리(photon ring): 그림자 가장자리를 감싼 아주 가는 선
        photon = 0.6 * np.exp(-((b_sh - B_CRIT * 1.004) / (px_b * 0.9)) ** 2) * (1 - wsum)
        # 그림자: 빛이 빨려 들어가는 곳. 그 바로 바깥도 살짝 어둡게
        core = _smooth01((B_CRIT - b_sh) / px_b + 0.5)
        halo = 0.6 * np.clip(1 - (b_sh - B_CRIT) / 1.2, 0, 1) ** 2 * (b_sh > B_CRIT)
        self.shadow = np.maximum(core, halo).astype(np.float32)

        # 원반 둘레의 은은한 번짐 (원반 밝기를 크게 흐린 것)
        sig = max(2.0, 0.05 * c * scale)
        kf = np.fft.fftfreq(size)
        blur = np.fft.ifft2(np.fft.fft2(disk_amp) * np.exp(-2 * (np.pi * sig) ** 2
                                                           * (kf[:, None] ** 2 + kf[None, :] ** 2))).real
        self.glow_base = ((GLOW * np.clip(blur, 0, None) + photon) * frame_edge).astype(np.float32)

        flat = lambda a_: a_.reshape(-1)
        eps = 0.002
        dyn = flat(disk_amp * DISK_GAIN > eps)
        stat = ~dyn & flat((self.shadow > eps) | (self.glow_base > eps))
        dyn_idx, stat_idx = np.flatnonzero(dyn), np.flatnonzero(stat)
        self.act = np.concatenate([dyn_idx, stat_idx]).astype(np.int32)
        self.n_dyn = len(dyn_idx)
        d = dyn_idx
        self.d_amp = (DISK_GAIN * flat(disk_amp)[d]).astype(np.float32)
        self.d_phi = flat(phi_d)[d].astype(np.float32)
        self.d_pc = (self.d_phi * (TEX_P / (2 * np.pi))).astype(np.float32)
        self.d_om = flat(omega)[d].astype(np.float32)
        self.d_base = flat(tex_base)[d].astype(np.int32)
        self.shadow_act = flat(self.shadow)[self.act]
        self.glow_act = flat(self.glow_base)[self.act]
        self.npx = size * size

        # 뒤쪽 별빛이 휘는 지도: 이 픽셀에 보이는 별은 원래 어디에 있던 별인지 (배경을 칠할 때 한 번만 씀)
        # 빛 길 표의 실제 꺾인 각을 써서, 그림자 바로 바깥에서는 별이 크게 늘어나 별빛 고리가 생김
        dfl = np.interp(b_sh, bgrid, np.nan_to_num(defl, nan=0.0))
        win = np.hypot(px, py) * scale                       # 그림 중심에서 거리 (가장자리 1)
        fade = _smooth01((1.0 - win) / 0.45)                 # 그림 가장자리로 갈수록 휘지 않게 (바깥 배경과 이어짐)
        ratio = np.where(b_sh > B_CRIT * 1.01, 1.0 - LENS_A * dfl * fade / np.maximum(b_sh, 1e-3), 1.0)
        self.lens_x = (c + (xx - c) * ratio).astype(np.float32)
        self.lens_y = (c + (yy - c) * ratio).astype(np.float32)
        self._static_key = None

    def lens(self, img):
        """블랙홀 영역 배경 (size, size, 3) 에 뒤쪽 별빛 휘기를 적용한 새 배열"""
        n = self.size
        x = np.clip(self.lens_x, 0, n - 1.001)
        y = np.clip(self.lens_y, 0, n - 1.001)
        x0, y0 = x.astype(np.int32), y.astype(np.int32)
        fx, fy = (x - x0)[..., None], (y - y0)[..., None]
        return (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x0 + 1] * fx * (1 - fy)
                + img[y0 + 1, x0] * (1 - fx) * fy + img[y0 + 1, x0 + 1] * fx * fy).astype(img.dtype)

    def _disk_tex(self, tw):
        """원반 무늬: 무늬 표를 원반 회전대로 돌려서 읽음. 안쪽이 빨리 돌아 결이 늘어나며 흐름.
        계속 돌리면 결이 동심원처럼 감겨 버리므로, 시간 차를 둔 두 장을 번갈아 섞어서 늘 자연스러운 결을 유지"""
        P = FLOW_PERIOD
        acc = 0.0
        w2 = 0.0
        tex = _disk_textures()
        for layer, off in ((0, 0.0), (1, 0.5)):
            tau = (tw / P + off) % 1.0
            wl = math.sin(math.pi * tau) ** 2
            if wl < 1e-4:
                continue
            f = self.d_pc - self.d_om * (tau * P * TEX_P / (2 * np.pi)) + layer * 377.0
            i0 = np.floor(f)
            a = f - i0
            i0 = i0.astype(np.int64) & (TEX_P - 1)
            i1 = (i0 + 1) & (TEX_P - 1)
            T = tex[layer]
            acc = acc + wl * (T[self.d_base + i0] * (1 - a) + T[self.d_base + i1] * a)
            w2 += wl * wl
        return 1.0 + acc / math.sqrt(w2)

    def frame(self, t, tint=DEFAULT_TINT):
        """창 전체 크기 BGRA (premultiplied) 이미지, (픽셀 수, 4) 모양"""
        B, G, R, a = self.compute(t, tint)
        out = np.zeros((self.npx, 4), np.uint8)
        out[self.act] = (np.stack([B, G, R, a], axis=1) * 255).astype(np.uint8)
        return out

    @staticmethod
    def _composite(disk, ring, shadow, tint):
        """원반과 번짐의 빛을 '더해서' 하나의 빛으로 합친 뒤 그림자 위에 얹음
        원반은 불투명한 가스라 조금만 밝아도 뒤를 다 가리고, 색은 언어 색을 진하게 유지 (가장 밝은 결만 살짝 하얗게)"""
        light = disk * 0.55 + ring * 0.72
        a_light = np.clip(light * 1.8, 0, 1)
        i = np.clip(light, 0, 1.5)
        hot = 0.2 * i ** 3
        tr, tg, tb = tint
        k = 1.25 * i / np.maximum(a_light, 1e-3)     # 불투명도로 나눠 두면 아래에서 곱할 때 원래 밝기가 됨
        R = np.clip(np.clip(tr * k + hot, 0, 1) * a_light, 0, 1)
        G = np.clip(np.clip(tg * k + hot, 0, 1) * a_light, 0, 1)
        B = np.clip(np.clip(tb * k + hot, 0, 1) * a_light, 0, 1)
        a = a_light + (1 - a_light) * shadow
        return B, G, R, np.clip(a, 0, 1)

    def compute_static(self, tint):
        """고정 픽셀(self.act[n_dyn:]) 값. 색이 바뀔 때만 다시 계산"""
        key = np.round(as_palette(tint), 3).tobytes()
        if key != self._static_key:
            n = self.n_dyn
            g = self.glow_act[n:]
            self._static = self._composite(np.zeros_like(g), g, self.shadow_act[n:],
                                           palette_colors(tint, self._glow_angle()[n:]))
            self._static_key = key
        return self._static

    def _glow_angle(self):
        """움직이지 않는 빛의 색을 정할 각도"""
        return self._act_th

    def compute(self, t, tint=DEFAULT_TINT, dyn_only=False):
        """빛이 있는 픽셀(self.act)의 B, G, R(premultiplied), alpha 값 (0~1)
        dyn_only=True 면 움직이는 픽셀(self.act[:n_dyn])만"""
        tw = t * SPIN_SPEED
        n = self.n_dyn
        disk = self.d_amp * self._disk_tex(tw)
        ring = self.glow_act[:n]
        p = as_palette(tint)
        if (p[:, 3] > p[:, 3].sum() * 1e-3).sum() <= 1:     # 한 가지 색: 빠른 길
            col = palette_colors(p, None)
        else:
            # 원반 색은 원반과 같이 돌고, 고정 빛 색은 화면 기준 각도로
            c_disk = palette_colors(p, self.d_phi - tw * 0.5)
            key = np.round(p, 3).tobytes()
            if getattr(self, "_glow_key", None) != key:          # 고정 빛 색은 팔레트가 바뀔 때만 다시 계산
                self._glow_col = palette_colors(p, self._glow_angle()[:n]) * (ring * 0.72)
                self._glow_key = key
            num = c_disk * (disk * 0.55) + self._glow_col
            col = num / np.maximum(disk * 0.55 + ring * 0.72, 1e-6)
        dyn = self._composite(disk, ring, self.shadow_act[:n], col)
        if dyn_only:
            return dyn
        st = self.compute_static(tint)
        return tuple(np.concatenate([p_, q_]) for p_, q_ in zip(dyn, st))


def make_space_background(w, h, cx, cy, hole_r, more_holes=()):
    """별이 박힌 우주 배경 (BGR, 0~1 float)
    more_holes: 다른 모니터의 블랙홀 (cx, cy, hole_r) 목록. 그 주변에도 은은한 빛을 깜"""
    rng = np.random.default_rng(42)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    d = np.hypot(xx - cx, yy - cy) / max(w, h)

    # 아주 어두운 남색 바탕 + 블랙홀 쪽으로 갈수록 살짝 따뜻한 빛
    bg = np.empty((h, w, 3), np.float32)
    bg[..., 0] = 0.045 - 0.02 * d   # B
    bg[..., 1] = 0.025 - 0.012 * d  # G
    bg[..., 2] = 0.022 - 0.01 * d   # R
    # 블랙홀 주변 은은한 빛: 모양만 여기서 만들고, 색은 언어 색을 곱해서 나중에 칠함
    glow = (np.exp(-(d * max(w, h) / (hole_r * 3.2)) ** 2) * 0.11).astype(np.float32)
    for mx, my, mr in more_holes:
        dm = np.hypot(xx - mx, yy - my)
        np.maximum(glow, (np.exp(-(dm / (mr * 3.2)) ** 2) * 0.11).astype(np.float32), out=glow)
    for mx, my, mr in more_holes:
        dm = np.hypot(xx - mx, yy - my)
        np.maximum(glow, (np.exp(-(dm / (mr * 3.2)) ** 2) * 0.11).astype(np.float32), out=glow)

    # 희미한 성운 얼룩 (저해상도 노이즈를 키워서 사용)
    s = 24
    lw, lh = w // s + 2, h // s + 2
    neb = rng.random((lh, lw)).astype(np.float32)
    for _ in range(3):
        neb = (neb + np.roll(neb, 1, 0) + np.roll(neb, -1, 0) + np.roll(neb, 1, 1) + np.roll(neb, -1, 1)) / 5
    neb = np.repeat(np.repeat(neb, s, 0), s, 1)[:h, :w]
    neb = np.clip((neb - 0.5) * 3, 0, 1) * 0.05
    bg[..., 0] += neb * 0.9
    bg[..., 2] += neb * 0.6

    # 별
    n = int(w * h * STAR_DENSITY)
    sx = rng.integers(0, w, n)
    sy = rng.integers(0, h, n)
    br = rng.random(n) ** 4 * 0.9 + 0.08
    tint = rng.choice(np.array([[1.0, 1.0, 1.0], [1.0, 0.85, 0.7], [0.75, 0.85, 1.0]], np.float32), n)
    for k, ch in enumerate((2, 1, 0)):   # tint 는 RGB 순서, bg 는 BGR
        np.add.at(bg[..., ch], (sy, sx), br * tint[:, k])
    big = br > 0.6   # 밝은 별은 살짝 번지게
    for dy, dx in ((0, 1), (1, 0), (0, -1), (-1, 0)):
        yy2, xx2 = np.clip(sy[big] + dy, 0, h - 1), np.clip(sx[big] + dx, 0, w - 1)
        for k, ch in enumerate((2, 1, 0)):
            np.add.at(bg[..., ch], (yy2, xx2), br[big] * tint[big][:, k] * 0.3)
    return np.clip(bg, 0, 1), glow


def render_still(w_out, h_out, size, scale, tint, t=1.3, renderer=None, background=None):
    """배경 + 블랙홀을 합친 RGB uint8 이미지 (h_out, w_out, 3)
    size: 블랙홀 그림 영역(px). 블랙홀 영역이 다 들어가게 크게 그린 뒤 가운데를 자름
    renderer/background: 여러 프레임을 그릴 때 미리 만든 것을 넘기면 다시 계산하지 않음"""
    w, h = max(w_out, size), max(h_out, size)
    cx, cy = w // 2, h // 2
    if background is None:
        background = make_space_background(w, h, cx, cy, size / 2 * HORIZON)
    bg, glow = background
    bg = np.clip(bg + glow[..., None] * np.array(palette_avg(tint)[::-1], np.float32), 0, 1)   # BGR
    r = renderer or BlackHoleRenderer(size, scale)
    B, G, R, a = r.compute(t, tint)
    x0, y0 = cx - size // 2, cy - size // 2
    region = r.lens(bg[y0:y0 + size, x0:x0 + size]).reshape(-1, 3)
    region[r.act] = np.stack([B, G, R], 1) + (1 - a)[:, None] * region[r.act]
    bg[y0:y0 + size, x0:x0 + size] = region.reshape(size, size, 3)
    ox, oy = (w - w_out) // 2, (h - h_out) // 2
    bg = bg[oy:oy + h_out, ox:ox + w_out]
    return np.ascontiguousarray((np.clip(bg[..., ::-1], 0, 1) * 255).astype(np.uint8))   # RGB


def render_at(w_out, h_out, size, scale, tint, center=(0.5, 0.5), t=1.3):
    """render_still 과 같지만 블랙홀 중심을 원하는 곳에 둠 (center: 화면 너비·높이 대비 비율)
    블랙홀 그림 영역이 화면 밖으로 나가는 부분은 잘라냄. 폰 배경화면처럼 세로로 긴 화면용"""
    cx, cy = int(w_out * center[0]), int(h_out * center[1])
    bg, glow = make_space_background(w_out, h_out, cx, cy, size / 2 * HORIZON * scale)
    bg = np.clip(bg + glow[..., None] * np.array(palette_avg(tint)[::-1], np.float32), 0, 1)   # BGR
    r = BlackHoleRenderer(size, scale)
    B, G, R, a = r.compute(t, tint)
    x0, y0 = cx - size // 2, cy - size // 2
    ys, xs = slice(max(y0, 0), min(y0 + size, h_out)), slice(max(x0, 0), min(x0 + size, w_out))
    pad = np.zeros((size, size, 3), np.float32)            # 블랙홀 영역 배경 (화면 밖은 0) → 별빛 휘기
    pad[ys.start - y0:ys.stop - y0, xs.start - x0:xs.stop - x0] = bg[ys, xs]
    bg[ys, xs] = r.lens(pad)[ys.start - y0:ys.stop - y0, xs.start - x0:xs.stop - x0]
    full = np.zeros((size * size, 4), np.float32)          # 블랙홀 영역: B, G, R(premultiplied), alpha
    full[r.act] = np.stack([B, G, R, a], 1)
    full = full.reshape(size, size, 4)
    ys, xs = slice(max(y0, 0), min(y0 + size, h_out)), slice(max(x0, 0), min(x0 + size, w_out))
    sub = full[ys.start - y0:ys.stop - y0, xs.start - x0:xs.stop - x0]
    bg[ys, xs] = sub[..., :3] + (1 - sub[..., 3:]) * bg[ys, xs]
    return np.ascontiguousarray((np.clip(bg[..., ::-1], 0, 1) * 255).astype(np.uint8))   # RGB
