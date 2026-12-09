"""깃허브 사건에 반응하는 일회성 효과 (배경화면 모드에서 씀)

- 빨려 드는 빛: 커밋을 푸시하면 커밋 수만큼 빛 덩어리가 원반을 따라 나선을 그리며 블랙홀로 떨어짐.
  블랙홀 뒤로 돌아가는 동안에는 중력렌즈로 휜 상이 위쪽 빛 고리를 따라 넘어가는 모습으로 보임
- 번쩍임: 빛 덩어리가 사건의 지평선에 닿으면 빛 고리와 원반 선이 잠깐 밝아짐
- 제트: PR 머지·릴리스면 원반에 수직인 방향(위아래)으로 빛 기둥이 뿜어져 나옴 (릴리스가 더 크고 김)

효과는 블랙홀 그림 위에 '더하는' 빛만 만듦. 반 해상도로 계산해서 2배로 키워 씀 (빛이라 흐려도 티가 안 남).
아무 효과도 없을 때는 계산하지 않고, 있을 때도 효과가 닿는 네모 칸 안에서만 계산함.
"""
import math

import numpy as np

from render import HORIZON, ROLL_DEG, TILT

JET_TINT = np.array([0.72, 0.86, 1.0], np.float32)   # 제트는 언어 색에 푸른 흰빛을 섞음
MAX_PARTICLES = 24
TRAIL = 28            # 꼬리 점 개수 (촘촘해야 구슬처럼 끊겨 보이지 않음)
TRAIL_STEP = 0.0035   # 꼬리 점 사이 간격 (경로 진행 비율)


def _smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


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
        self.particles, self.flashes, self.jets = [], [], []
        self._geo = {}                     # 크기(scale)마다 한 번만 계산하는 효과 모양

    # ---------------- 사건 → 효과 ----------------
    def trigger(self, kind, n, now):
        if kind == "commit":
            self._infall(min(int(n), 8), now)
        elif kind == "repo":
            self._infall(6, now)
            self.flashes.append([now, 0.6])
        elif kind == "merge":
            self._infall(2, now)
            self.jets.append([now + 0.4, 1.0, 4.5])
            self.flashes.append([now + 0.4, 0.9])
        elif kind == "release":
            self.jets.append([now, 1.6, 7.0])
            self.flashes.append([now, 1.5])

    def _infall(self, k, now):
        rng = self.rng
        for i in range(k):
            if len(self.particles) >= MAX_PARTICLES:
                break
            self.particles.append(dict(
                start=now + i * 0.5 + rng.uniform(0, 0.3),
                dur=rng.uniform(3.6, 4.8),
                r0=rng.uniform(0.8, 1.0),
                phi0=rng.uniform(0, 2 * np.pi),
                turns=rng.uniform(1.1, 1.5),
                bright=rng.uniform(0.85, 1.15),
            ))

    def active(self):
        return bool(self.particles or self.flashes or self.jets)

    # ---------------- 그리기 ----------------
    def render(self, now, scale, tint):
        """지금 더할 빛. 없으면 None, 있으면 (y0, x0, RGB float 배열) — 그림(size×size) 안 위치와 내용"""
        if not self.active():
            return None
        self.box = None
        tint = np.asarray(tint, np.float32)
        self._draw_particles(now, scale, tint)
        self._draw_flash(now, scale, tint)
        self._draw_jets(now, scale, tint)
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
        """빛 점 여러 개 (i, j, sig, amp 배열) 를 한 번에 더함"""
        keep = amp > 1e-3
        if not keep.any():
            return
        i, j, sig, amp = i[keep], j[keep], sig[keep], amp[keep]
        pad = 3 * sig.max()
        sl = self._region(j.min() - pad, j.max() + pad + 1, i.min() - pad, i.max() + pad + 1)
        if sl is None:
            return
        gy = np.arange(sl[0].start, sl[0].stop, dtype=np.float32)
        gx = np.arange(sl[1].start, sl[1].stop, dtype=np.float32)
        wy = np.exp(-0.5 * ((gy[None, :] - j[:, None]) / sig[:, None]) ** 2) * amp[:, None]
        wx = np.exp(-0.5 * ((gx[None, :] - i[:, None]) / sig[:, None]) ** 2)
        field = wy.T @ wx                                     # 점마다 가우스를 곱해서 더한 것
        self.buf[sl] += field[..., None] * color

    def _draw_particles(self, now, scale, tint):
        h = HORIZON
        unit = scale * self.c / 2          # 원반 좌표 1 → 반 해상도 픽셀
        keep = []
        ks = np.arange(TRAIL, dtype=np.float32)
        for p in self.particles:
            age = now - p["start"]
            if age < 0:
                keep.append(p)
                continue
            u = age / p["dur"]
            if u >= 1:   # 지평선에 닿음 → 번쩍 (가려져 있던 동안 끝난 것은 조용히 버림)
                if u < 1.1:
                    self.flashes.append([now, 0.5 * p["bright"]])
                continue
            keep.append(p)
            uk = u - ks * TRAIL_STEP                          # 머리부터 꼬리까지
            uk = uk[uk >= 0]
            n = len(uk)
            rad = h + (p["r0"] - h) * (1 - uk) ** 1.6       # 안쪽으로 떨어지며
            phi = p["phi0"] + 2 * np.pi * p["turns"] * uk ** 1.7   # 안쪽일수록 빨리 돎
            amp = p["bright"] * _smooth(u / 0.1) * (0.5 + 1.7 * uk ** 2) * 0.9 ** ks[:n]
            x, ys = rad * np.cos(phi), rad * np.sin(phi)
            y = ys * TILT
            hidden = (ys < 0) & (np.hypot(x, y) < h * 1.03)   # 블랙홀 뒤로 돌아가면 검은 원에 가려짐
            sig = (0.012 + 0.006 * (1 - uk)) * unit
            heat = u ** 2                                     # 떨어질수록 뜨거워져 하얘짐
            color = tint * (1 - heat * 0.7) + heat * 0.7
            i, j = self._to_pixel(x, y, scale)
            self._splat(i, j, sig, amp * ~hidden, color)
            if not hidden[0]:
                self._splat(i[:1], j[:1], sig[:1] * 3.5, amp[:1] * 0.2, color)   # 머리 주변으로 번지는 빛
            # 뒤쪽에 있는 동안 중력렌즈로 휜 상이 위쪽 빛 고리를 따라 넘어감
            back = np.clip(-ys / np.maximum(rad, 1e-3) * 1.6, 0, 1)
            if back.max() > 0:
                ri = h * 1.32 + (rad - h) * 0.3
                ang = np.arctan2(-np.abs(np.sin(phi)), np.cos(phi))
                li, lj = self._to_pixel(ri * np.cos(ang), ri * np.sin(ang), scale)
                self._splat(li, lj, sig * 0.85, amp * 0.55 * back, color)
        self.particles = keep

    def _draw_flash(self, now, scale, tint):
        total, keep = 0.0, []
        for f in self.flashes:
            age = now - f[0]
            if age < 0:
                keep.append(f)
                continue
            if age > 3.5:
                continue
            keep.append(f)
            total += f[1] * (1 - math.exp(-age / 0.06)) * math.exp(-age / 0.7)
        self.flashes = keep
        if total < 0.01:
            return
        key = ("flash", scale)
        if key not in self._geo:
            self._geo = {k: v for k, v in self._geo.items() if k[1] == scale}   # 크기가 바뀌면 예전 것은 버림
            self._geo[key] = self._flash_shape(scale)
        rect, shape = self._geo[key]
        sl = self._region(*rect)
        if sl is not None:
            self.buf[sl] += (min(total, 2.0) * 0.7) * shape[..., None] * (tint * 0.6 + 0.4)

    def _flash_shape(self, scale):
        """번쩍임 모양: 빛 고리 + 원반 선 (원반 선 방향으로 길쭉한 칸 안, 칸 가장자리로 갈수록 0)"""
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
        line = 0.8 * np.exp(-(y / 0.03) ** 2) * np.exp(-np.abs(x) / 0.55)
        mask = np.clip((r - h * 0.98) / (h * 0.04), 0, 1)
        win = (np.clip((half_w - np.abs(px)) / 0.15, 0, 1) * np.clip((half_h - np.abs(py)) / 0.12, 0, 1))
        return rect, ((ring + line) * mask * edge * win).astype(np.float32)

    def _draw_jets(self, now, scale, tint):
        keep = []
        h = HORIZON
        color = tint * 0.45 + JET_TINT * 0.55
        color = color / color.max()
        geo = None
        for jet in self.jets:
            start, s, dur = jet
            age = now - start
            if age < 0:
                keep.append(jet)
                continue
            if age > dur:
                continue
            keep.append(jet)
            if geo is None:
                key = ("jet", scale)
                if key not in self._geo:
                    self._geo = {k: v for k, v in self._geo.items() if k[1] == scale}
                    self._geo[key] = self._jet_shape(scale)
                geo = self._geo[key]
                if self._region(*geo[0]) is None:
                    break
            rect, sl, a, core, wide, env, side = geo
            length = 1.0 * s ** 0.3 * _smooth(age / 0.9)
            fade = min(1.0, (dur - age) / 1.8)
            tip = np.clip((length - a) / 0.2, 0, 1)
            knots = 0.82 + 0.18 * np.sin(a * 18 - age * 7 + side)   # 바깥으로 흘러가는 은은한 덩어리
            field = (s * fade * 1.1) * (core * knots + wide) * tip * env
            self.buf[sl] += field[..., None] * color + (field * core * 0.45)[..., None]   # 가운데는 하얗게
        self.jets = keep

    def _jet_shape(self, scale):
        """제트 모양: 원반 축(살짝 기울어진 세로 방향) 주변 칸 안에서만, 칸 좌우 끝으로 갈수록 0"""
        h = HORIZON
        half_w = 0.32
        ci, _ = self._to_pixel(0.0, 0.0, scale)
        k = self.c / 2
        rect = (0, self.G, ci - half_w * k * 2, ci + half_w * k * 2)
        sl = (slice(0, self.G), slice(max(int(rect[2]), 0), min(int(math.ceil(rect[3])), self.G)))
        x, y, r, edge, px, py = self._coords(sl, scale)
        a = np.abs(y)                      # 원반 축을 따라 블랙홀에서 멀어진 거리
        w = 0.012 + 0.05 * a               # 바깥으로 갈수록 넓어지는 원뿔
        core = np.exp(-(x / w) ** 2)
        win = np.clip((half_w - np.abs(px)) / 0.08, 0, 1)
        wide = 0.25 * np.exp(-(x / (w * 3.2)) ** 2) * win
        base = np.clip((a - h * 0.85) / 0.08, 0, 1) * np.clip((r - h * 0.98) / (h * 0.04), 0, 1)
        side = np.where(y < 0, 0.0, 1.9).astype(np.float32)
        f32 = lambda v: v.astype(np.float32)
        return rect, sl, f32(a), f32(core), f32(wide), f32(base * np.exp(-a / 0.7) * edge), side
