"""깃허브 사건에 반응하는 일회성 효과 (배경화면 모드에서 씀)

실제 블랙홀 물리를 흉내 냄 (가르강튀아처럼 물질이 조금씩만 떨어지는 조용한 블랙홀이라 제트는 없음)

- 빨려 드는 빛 (커밋): 커밋 수만큼 가스 덩어리가 원반을 따라 천천히 감겨 들어가며 점점 뜨거워짐.
  가장 안쪽 안정 궤도(ISCO)를 넘으면 그때부터 빠르게 곤두박질치고, 중력 적색편이로 붉어지고 어두워지며
  지평선 앞에서 희미하게 사라짐 (바깥에서 보면 번쩍이지 않음)
- 핫스팟 플레어 (PR 머지·릴리스): 원반 안쪽 가장자리에 밝은 점이 생겨 몇 바퀴 빠르게 돎.
  다가오는 쪽에서는 도플러 효과로 훨씬 밝고 푸르게, 멀어지는 쪽에서는 어둡고 붉게 보여서 한 바퀴마다 깜빡임.
  블랙홀 뒤로 가면 중력렌즈로 휜 상이 위쪽 빛 고리를 따라 넘어감. 플레어가 밝을 때 주변 고리도 은은하게 밝아짐.
  우리 은하 중심 블랙홀(Sgr A*)에서 관측되는 플레어와 같은 현상. 릴리스가 더 밝고, 오래 가고, 점이 둘
- 오늘의 빛 (오늘 contribution): 오늘 contribution 수만큼 작은 빛 조각이 원반 바깥에서 1분 남짓 걸려
  천천히 감겨 들어오고, 안쪽 끝에 닿으면 사라졌다가 다시 바깥에서 나타남. 하루 활동량이 원반 위에 쌓여 보임
- 모든 효과는 원반과 같은 방향(각도가 커지는 쪽, 앞쪽에서는 왼쪽 → 오른쪽)으로 돎

효과는 블랙홀 그림 위에 '더하는' 빛만 만듦. 반 해상도로 계산해서 2배로 키워 씀 (빛이라 흐려도 티가 안 남).
아무 효과도 없을 때는 계산하지 않고, 있을 때도 효과가 닿는 네모 칸 안에서만 계산함.
"""
import math

import numpy as np

from render import B_CRIT, R_IN, SPIN_SPEED, DISK_TILT as TILT, HORIZON, ROLL_DEG  # 효과는 원반 면 위를 움직임

ISCO = HORIZON * 1.3          # 가장 안쪽 안정 궤도 반지름. 여기서부터 곤두박질침
REDSHIFT_TINT = np.array([1.0, 0.25, 0.08], np.float32)   # 지평선 근처에서 붉어지는 색
MAX_PARTICLES = 24
TRAIL = 28            # 꼬리 점 개수 (촘촘해야 구슬처럼 끊겨 보이지 않음)
TRAIL_STEP = 0.0035   # 꼬리 점 사이 간격 (경로 진행 비율)
SPOT_TRAIL = 24       # 핫스팟 꼬리 점 개수
SPOT_ARC = 0.05       # 핫스팟 꼬리 점 사이 각도 (라디안). 빨리 돌아서 짧은 호처럼 번져 보임
AMBIENT_MAX = 24      # 오늘의 빛 최대 개수
AMBIENT_DUR = (55.0, 85.0)   # 바깥에서 안쪽 끝까지 감겨 드는 데 걸리는 시간 (초)
AMBIENT_TRAIL = 8
DISK_IN = R_IN * HORIZON / B_CRIT   # 원반 안쪽 끝 (그림 좌표). 원반 무늬와 같은 빠르기로 돌게 기준으로 씀


def _smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def _doppler(phi, strength):
    """원반 위 각도에서의 도플러 밝기 배율. 다가오는 쪽(cos φ < 0, 화면 왼쪽)이 밝음
    render.py 원반의 밝은 쪽과 같은 방향"""
    return (1.0 + strength * -np.cos(phi)) ** 3 / (1.0 + strength ** 2 * 3)


class HoleEffects:
    def __init__(self, size, seed=None):
        self.size = size
        self.G = size // 2                 # 반 해상도 격자 크기
        self.c = (size - 1) / 2
        self.g = ((np.arange(self.G, dtype=np.float32) * 2 + 0.5 - self.c) / self.c)   # 격자 → 그림 좌표 (-1 ~ 1)
        cr, sr = math.cos(math.radians(ROLL_DEG)), math.sin(math.radians(ROLL_DEG))
        self.cr, self.sr = cr, sr
        self.buf = np.zeros((self.G, self.G, 3), np.float32)
        self.box = None                    # 이번 프레임에 빛을 더한 칸 [y0, y1, x0, x1] (반 해상도)
        self.rng = np.random.default_rng(seed)
        self.particles, self.spots, self.ambient = [], [], []
        self._amb_last = None
        self._geo = {}                     # 크기(scale)마다 한 번만 계산하는 효과 모양

    # ---------------- 사건 → 효과 ----------------
    def trigger(self, kind, n, now):
        if kind == "commit":
            self._infall(min(int(n), 8), now)
        elif kind == "repo":
            self._infall(6, now)
        elif kind == "merge":
            self._flare(now, bright=1.0, dur=7.0, count=1)
        elif kind == "release":
            self._flare(now, bright=1.5, dur=10.0, count=2)

    def _infall(self, k, now):
        rng = self.rng
        h = HORIZON
        for i in range(k):
            if len(self.particles) >= MAX_PARTICLES:
                break
            r0 = rng.uniform(0.8, 1.0)
            # 경로: 천천히 감겨 들어오다(u < knee) ISCO 를 넘으면 빠르게 떨어짐
            knee = 0.8
            u = np.linspace(0, 1, 400)
            s1 = np.clip(u / knee, 0, 1)
            s2 = np.clip((u - knee) / (1 - knee), 0, 1)
            rad = np.where(u < knee, ISCO + (r0 - ISCO) * (1 - s1) ** 1.3,
                           ISCO - (ISCO - h * 0.97) * s2 ** 1.4)
            # 각속도는 케플러 회전처럼 안쪽일수록 빠름 (반지름^-1.5). 전체 바퀴 수를 맞춰 적분
            w = np.maximum(rad, h) ** -1.5
            phi = np.concatenate([[0], np.cumsum((w[1:] + w[:-1]) / 2 * np.diff(u))])
            turns = rng.uniform(1.4, 1.9)
            phi = phi / phi[-1] * 2 * np.pi * turns + rng.uniform(0, 2 * np.pi)
            self.particles.append(dict(
                start=now + i * 0.55 + rng.uniform(0, 0.3),
                dur=rng.uniform(4.6, 5.8),
                r0=r0, u=u, rad=rad.astype(np.float32), phi=phi.astype(np.float32),
                bright=rng.uniform(0.85, 1.15),
            ))

    def _flare(self, now, bright, dur, count):
        rng = self.rng
        base = rng.uniform(0, 2 * np.pi)
        for k in range(count):
            self.spots.append(dict(
                start=now + k * 0.8,
                dur=dur - k * 0.8,
                r=ISCO * rng.uniform(1.02, 1.12),
                phi0=base + k * np.pi,          # 점이 둘이면 반대편에서 시작
                period=rng.uniform(2.6, 3.0),   # 한 바퀴 시간 (초)
                bright=bright,
            ))

    def set_ambient(self, n, now):
        """오늘의 빛 개수를 n 개로 맞춤 (새로 생기는 것은 경로 아무 데서나 시작해서 한꺼번에 몰리지 않음)"""
        n = max(0, min(int(n), AMBIENT_MAX))
        while len(self.ambient) > n:
            self.ambient.pop()
        while len(self.ambient) < n:
            self.ambient.append(self._new_ambient(now, fresh=False))

    def _new_ambient(self, now, fresh=True):
        rng = self.rng
        dur = rng.uniform(*AMBIENT_DUR)
        return dict(start=now - (0.0 if fresh else rng.uniform(0, dur)), dur=dur,
                    r0=rng.uniform(0.75, 0.98), phi=rng.uniform(0, 2 * np.pi), bright=rng.uniform(0.7, 1.2))

    def active(self):
        return bool(self.particles or self.spots or self.ambient)

    # ---------------- 그리기 ----------------
    def render(self, now, scale, tint):
        """지금 더할 빛. 없으면 None, 있으면 (y0, x0, RGB float 배열) — 그림(size×size) 안 위치와 내용"""
        if not self.active():
            return None
        self.box = None
        tint = np.asarray(tint, np.float32)
        self._draw_ambient(now, scale, tint)
        self._draw_particles(now, scale, tint)
        self._draw_spots(now, scale, tint)
        if self.box is None:
            return None
        y0, y1, x0, x1 = self.box
        sub = self.buf[y0:y1, x0:x1]
        out = np.repeat(np.repeat(sub, 2, axis=0), 2, axis=1)
        return y0 * 2, x0 * 2, out

    def _region(self, y0, y1, x0, x1):
        """빛을 더할 칸을 정하고 (처음 쓰는 칸이면 0으로 비움) 그 칸의 buf 를 돌려줌"""
        G = self.G
        y0, y1, x0, x1 = max(int(y0), 0), min(int(math.ceil(y1)), G), max(int(x0), 0), min(int(math.ceil(x1)), G)
        if y0 >= y1 or x0 >= x1:
            return None
        if self.box is None:
            self.buf[y0:y1, x0:x1] = 0
            self.box = [y0, y1, x0, x1]
        else:
            b = self.box
            nb = [min(b[0], y0), max(b[1], y1), min(b[2], x0), max(b[3], x1)]
            if nb != b:   # 칸이 넓어지면 새로 들어온 부분만 비움
                old = self.buf[b[0]:b[1], b[2]:b[3]].copy()
                self.buf[nb[0]:nb[1], nb[2]:nb[3]] = 0
                self.buf[b[0]:b[1], b[2]:b[3]] = old
                self.box = nb
        return (slice(y0, y1), slice(x0, x1))

    def _coords(self, sl, scale):
        """칸 안 격자의 원반 좌표 (x: 원반 방향, y: 원반에 수직, r: 중심 거리). scale 반영"""
        py = self.g[sl[0]][:, None]
        px = self.g[sl[1]][None, :]
        x = (px * self.cr - py * self.sr) / scale
        y = (px * self.sr + py * self.cr) / scale
        edge = np.clip((1 - np.maximum(np.abs(px), np.abs(py))) / 0.1, 0, 1)   # 그림 가장자리에서 0
        return x, y, np.hypot(x, y), edge, px, py

    def _to_pixel(self, x, y, scale):
        """원반 좌표 → 반 해상도 격자 위치 (i: 가로, j: 세로). 배열도 됨"""
        px = (x * self.cr + y * self.sr) * scale
        py = (-x * self.sr + y * self.cr) * scale
        return (self.c + px * self.c - 0.5) / 2, (self.c + py * self.c - 0.5) / 2

    def _splat(self, i, j, sig, amp, color):
        """빛 점 여러 개 (i, j, sig, amp 배열) 를 한 번에 더함. color: (3,) 또는 점마다 (n, 3)"""
        keep = amp > 1e-3
        if not keep.any():
            return
        i, j, sig, amp = i[keep], j[keep], sig[keep], amp[keep]
        color = np.asarray(color, np.float32)
        pad = 3 * sig.max()
        sl = self._region(j.min() - pad, j.max() + pad + 1, i.min() - pad, i.max() + pad + 1)
        if sl is None:
            return
        gy = np.arange(sl[0].start, sl[0].stop, dtype=np.float32)
        gx = np.arange(sl[1].start, sl[1].stop, dtype=np.float32)
        wy = np.exp(-0.5 * ((gy[None, :] - j[:, None]) / sig[:, None]) ** 2) * amp[:, None]
        wx = np.exp(-0.5 * ((gx[None, :] - i[:, None]) / sig[:, None]) ** 2)
        if color.ndim == 1:
            self.buf[sl] += (wy.T @ wx)[..., None] * color   # 점마다 가우스를 곱해서 더한 것
        else:
            color = color[keep]
            for ch in range(3):
                self.buf[sl][..., ch] += (wy * color[:, ch:ch + 1]).T @ wx

    def _points(self, rad, phi, amp, sig, color, scale, lens=0.55, lens2=0.0):
        """원반 위 점들(반지름, 각도)을 그림. 블랙홀 뒤로 간 점은 검은 원에 가려지고,
        대신 중력렌즈로 휜 상이 위쪽 빛 고리를 따라 넘어감.
        lens2 > 0 이면 앞쪽에 있는 동안 검은 원 바로 아래에 생기는 가는 두 번째 상도 그림"""
        h = HORIZON
        x, ys = rad * np.cos(phi), -rad * np.sin(phi)      # 원반 앞쪽은 φ = −90° (render.py 와 같음)
        y = ys * TILT
        hidden = (ys < 0) & (np.hypot(x, y) < h * 1.03)
        i, j = self._to_pixel(x, y, scale)
        self._splat(i, j, sig, amp * ~hidden, color)
        back = np.clip(-ys / np.maximum(rad, 1e-3) * 1.6, 0, 1)
        if lens > 0 and back.max() > 0:
            ri = h * 1.32 + (rad - h) * 0.3
            ang = np.arctan2(-np.abs(np.sin(phi)), np.cos(phi))
            li, lj = self._to_pixel(ri * np.cos(ang), ri * np.sin(ang), scale)
            self._splat(li, lj, sig * 0.85, amp * lens * back, color)
        front = np.clip(ys / np.maximum(rad, 1e-3) * 1.6, 0, 1)
        if lens2 > 0 and front.max() > 0:
            ri = h * 1.07
            ang = np.arctan2(np.abs(np.sin(phi)), np.cos(phi))
            li, lj = self._to_pixel(ri * np.cos(ang), ri * np.sin(ang), scale)
            self._splat(li, lj, sig * 0.6, amp * lens2 * front, color)
        return i, j, hidden

    def _draw_ambient(self, now, scale, tint):
        """오늘의 빛: 원반 무늬처럼 케플러 회전(안쪽이 빠름)하며 천천히 안쪽으로 감겨 듦"""
        dt = 0.0 if self._amb_last is None else min(now - self._amb_last, 0.5)
        self._amb_last = now
        if not self.ambient:
            return
        unit = scale * self.c / 2
        ks = np.arange(AMBIENT_TRAIL, dtype=np.float32)
        rads, phis, amps, cols = [], [], [], []
        for k, p in enumerate(self.ambient):
            u = (now - p["start"]) / p["dur"]
            if u >= 1:                                    # 안쪽 끝에 닿음 → 바깥에서 새로
                p = self.ambient[k] = self._new_ambient(now)
                u = 0.0
            rad = ISCO + (p["r0"] - ISCO) * (1 - u) ** 1.2
            w = SPIN_SPEED * (DISK_IN / rad) ** 1.5       # 각속도 (라디안/초)
            p["phi"] += w * dt
            env = _smooth(u / 0.06) * _smooth((1 - u) / 0.08)
            heat = 1 - (rad - ISCO) / max(p["r0"] - ISCO, 1e-3)
            phi = p["phi"] - ks * w * 0.12                 # 꼬리: 조금 전 위치들
            rads.append(np.full(AMBIENT_TRAIL, rad, np.float32))
            phis.append(phi.astype(np.float32))
            amps.append((0.45 * p["bright"] * env * (0.6 + 0.8 * heat) * _doppler(phi, 0.3) * 0.8 ** ks).astype(np.float32))
            cols.append(np.tile(tint * (0.75 - 0.25 * heat) + (0.25 + 0.25 * heat), (AMBIENT_TRAIL, 1)))
        rad, phi, amp = np.concatenate(rads), np.concatenate(phis), np.concatenate(amps)
        sig = np.full(rad.size, 0.009 * unit, np.float32)
        self._points(rad, phi, amp, sig, np.concatenate(cols).astype(np.float32), scale, lens=0.6)

    def _draw_particles(self, now, scale, tint):
        h = HORIZON
        unit = scale * self.c / 2          # 원반 좌표 1 → 반 해상도 픽셀
        keep = []
        ks = np.arange(TRAIL, dtype=np.float32)
        white = np.ones(3, np.float32)
        for p in self.particles:
            age = now - p["start"]
            if age < 0:
                keep.append(p)
                continue
            u = age / p["dur"]
            if u >= 1:   # 지평선 앞에서 이미 다 사라짐
                continue
            keep.append(p)
            uk = u - ks * TRAIL_STEP                          # 머리부터 꼬리까지
            uk = uk[uk >= 0]
            n = len(uk)
            rad = np.interp(uk, p["u"], p["rad"])
            phi = np.interp(uk, p["u"], p["phi"])
            # 안쪽으로 올수록 뜨거워짐 (ISCO 에서 가장 밝음)
            heat = np.clip((p["r0"] - rad) / (p["r0"] - ISCO), 0, 1)
            # ISCO 안쪽: 중력 적색편이로 붉어지고 어두워짐 (지평선에서 0)
            g = np.clip((rad - h * 0.97) / (ISCO - h * 0.97), 0, 1) ** 0.5
            amp = (p["bright"] * _smooth(u / 0.08) * (0.6 + 1.1 * heat) * g ** 2
                   * _doppler(phi, 0.3) * 0.9 ** ks[:n])
            hot = tint[None, :] * (1 - 0.45 * heat[:, None]) + white * (0.45 * heat[:, None])
            red = g[:, None] ** 2.5                           # 밝기보다 먼저 붉어지게
            color = hot * red + REDSHIFT_TINT * (1 - red)
            sig = (0.012 + 0.006 * np.clip((rad - h) / (p["r0"] - h), 0, 1)) * unit
            i, j, hidden = self._points(rad, phi, amp, sig, color, scale, lens=0.75)
            if not hidden[0]:
                self._splat(i[:1], j[:1], sig[:1] * 3.5, amp[:1] * 0.2, color[0])   # 머리 주변으로 번지는 빛
        self.particles = keep

    def _draw_spots(self, now, scale, tint):
        h = HORIZON
        unit = scale * self.c / 2
        keep = []
        glow = 0.0
        ks = np.arange(SPOT_TRAIL, dtype=np.float32)
        for s in self.spots:
            age = now - s["start"]
            if age < 0:
                keep.append(s)
                continue
            if age > s["dur"]:
                continue
            keep.append(s)
            env = _smooth(age / 0.8) * min(1.0, (s["dur"] - age) / 2.0) * s["bright"]
            phi = s["phi0"] + 2 * np.pi * age / s["period"] - ks * SPOT_ARC
            rad = np.full(SPOT_TRAIL, s["r"], np.float32)
            dop = _doppler(phi, 0.55)                      # 다가올 때 밝고, 멀어질 때 어두움
            amp = env * 2.0 * dop * 0.9 ** ks
            # 다가오는 쪽은 푸르게(청색편이), 멀어지는 쪽은 붉게(적색편이)
            shift = np.clip(-np.cos(phi), -1, 1)[:, None]
            base = tint * 0.45 + 0.55
            color = np.clip(base + shift * np.array([-0.25, 0.0, 0.3], np.float32), 0.05, 1.2)
            sig = np.full(SPOT_TRAIL, 0.018 * unit, np.float32)
            i, j, hidden = self._points(rad, phi, amp, sig, color, scale, lens=1.3, lens2=0.9)
            if not hidden[0]:
                self._splat(i[:1], j[:1], sig[:1] * 4.0, amp[:1] * 0.3, color[0])
            glow += env * float(dop[0])
        self.spots = keep
        if glow < 0.01:
            return
        # 플레어가 밝을 때 주변 빛 고리와 원반 안쪽도 은은하게 밝아짐 (도플러 깜빡임을 따라감)
        key = ("glow", scale)
        if key not in self._geo:
            self._geo = {k: v for k, v in self._geo.items() if k[1] == scale}   # 크기가 바뀌면 예전 것은 버림
            self._geo[key] = self._glow_shape(scale)
        rect, shape = self._geo[key]
        sl = self._region(*rect)
        if sl is not None:
            self.buf[sl] += (min(glow, 2.5) * 0.35) * shape[..., None] * (tint * 0.5 + 0.5)

    def _glow_shape(self, scale):
        """플레어 주변 빛: 빛 고리 + 원반 안쪽 선 (원반 선 방향으로 길쭉한 칸 안, 칸 가장자리로 갈수록 0)"""
        h = HORIZON
        half_w, half_h = min(1.0, 1.4 * scale), min(1.0, h * 2.6 * scale)
        ci, cj = self._to_pixel(0.0, 0.0, scale)
        k = self.c / 2
        rect = (cj - half_h * k, cj + half_h * k, ci - half_w * k, ci + half_w * k)
        G = self.G
        sl = (slice(max(int(rect[0]), 0), min(int(math.ceil(rect[1])), G)),
              slice(max(int(rect[2]), 0), min(int(math.ceil(rect[3])), G)))
        x, y, r, edge, px, py = self._coords(sl, scale)
        ring = (np.exp(-((r - h * 1.12) / (h * 0.14)) ** 2)
                + 0.3 * np.exp(-np.clip(r - h, 0, None) / (h * 0.9)) * np.clip((h * 2.3 - r) / (h * 0.9), 0, 1))
        line = 0.6 * np.exp(-(y / 0.03) ** 2) * np.exp(-np.abs(x) / 0.4)
        mask = np.clip((r - h * 0.98) / (h * 0.04), 0, 1)
        win = (np.clip((half_w - np.abs(px)) / 0.15, 0, 1) * np.clip((half_h - np.abs(py)) / 0.12, 0, 1))
        return rect, ((ring + line) * mask * edge * win).astype(np.float32)
