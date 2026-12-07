"""블랙홀 그림 (numpy 만 씀. Windows 배경화면과 깃허브 프로필 GIF 가 같이 씀)

- BlackHoleRenderer: 블랙홀(강착원반·빛 고리·그림자) 계산
- make_space_background: 별이 박힌 우주 배경
- render_still: 배경 + 블랙홀을 합친 한 장 (RGB uint8)
"""
import math

import numpy as np

DEFAULT_TINT = (1.0, 0.55, 0.2)   # 언어를 모를 때: 주황

# ---------------- 설정 ----------------
SPIN_SPEED = 0.9       # 회전 속도 (라디안/초, 클수록 빠름)
PITCH_DEG = 4.5        # 앞으로 숙인 각도 (0 이면 정확히 옆모습. 클수록 원반 윗면이 보임)
TILT = math.sin(math.radians(PITCH_DEG))   # 원반이 화면에서 납작해지는 비율
ROLL_DEG = 12           # 블랙홀 전체 기울기 (양수: 원반 선이 오른쪽 위로 올라감)
HORIZON = 0.24         # 사건의 지평선(검은 원) 반지름, 창 반지름 대비
STAR_DENSITY = 1 / 700  # 픽셀당 별 개수


class BlackHoleRenderer:
    def __init__(self, size, scale=1.0):
        """size: 그림 크기(px), scale: 블랙홀 크기 비율 (1.0 이면 그림을 꽉 채움)"""
        self.size = size
        self.scale = scale
        c = (size - 1) / 2
        yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
        px = (xx - c) / c / scale  # 화면 기준 좌표 (scale 이 작을수록 블랙홀이 작게 그려짐)
        py = (yy - c) / c / scale
        # 블랙홀 전체를 ROLL_DEG 만큼 기울임 (원반 선이 왼쪽 아래 → 오른쪽 위로 비스듬히)
        cr, sr = math.cos(math.radians(ROLL_DEG)), math.sin(math.radians(ROLL_DEG))
        x = px * cr - py * sr
        y = px * sr + py * cr
        self.r = np.hypot(x, y)
        self.th = np.arctan2(y, x)
        self.front_y = y          # 0 보다 크면 원반 중 블랙홀 앞쪽 절반

        # 기울어진 원반 좌표
        yd = y / TILT
        self.rd = np.hypot(x, yd)
        self.thd = np.arctan2(yd, x)

        h = HORIZON
        r_in, r_out = h * 1.02, 1.0
        rd = self.rd
        # 강착원반: 거의 옆에서 본 모습이라 블랙홀을 가로지르는 얇고 긴 빛줄기로 보임
        ramp_in = np.clip((rd - r_in) / 0.18, 0, 1)   # 안쪽 끝을 넓게 흐려서 계단 무늬 방지
        fall = np.clip((r_in / np.maximum(rd, 1e-3)) ** 1.0, 0, 1)
        edge_out = np.clip((r_out * 1.15 - rd) / 0.7, 0, 1) ** 1.1
        self.disk_base = (ramp_in * fall * edge_out).astype(np.float32)
        self.doppler = (1.0 + 0.15 * -np.cos(self.thd)).astype(np.float32)   # 좌우 차이는 약하게
        self.spiral = (0.6 * np.log(np.maximum(rd, 1e-3))).astype(np.float32)
        self.disk_speed = (np.clip(r_in / np.maximum(rd, 1e-3), 0.25, 1.0) ** 1.5).astype(np.float32)

        # 빛 고리: 뒤쪽 원반이 중력렌즈로 휘어 검은 원을 한 바퀴 감쌈 (거의 같은 두께의 둥근 고리)
        # 검은 원 바로 바깥에 가는 안쪽 고리 → 어두운 틈 → 굵은 바깥 고리
        rr = self.r
        up = -np.sin(self.th)                      # 위쪽 1, 아래쪽 -1
        ring_start = h * 1.13
        width = h * (0.40 + (0.10 + 1.2 * (TILT - 0.05)) * up)   # 앞으로 숙일수록 위가 조금 더 두꺼움
        u = (rr - ring_start) / width              # 고리 안쪽 0 → 바깥 1
        arc = (np.clip(u * 12 + 1, 0, 1) * np.exp(-0.9 * np.clip(u, 0, None))
               * np.clip((1.2 - u) / 0.5, 0, 1))
        # 고리 안의 가는 결: 각도에 따라 휘고, 굵기·세기가 섞인 불규칙한 결
        q = rr / h
        th_ = self.th
        warp = 1.6 * np.sin(th_ * 3 + 0.7) + 0.9 * np.sin(th_ * 7 + 2.3) + 1.1 * np.sin(q * 4.3)
        fil = (0.55 * np.sin(q * 29 + warp)
               + 0.30 * np.sin(q * 61 + 1.7 * warp + np.sin(th_ * 11))
               + 0.15 * np.sin(q * 127 - 0.8 * warp))
        patch = 0.5 + 0.5 * np.sin(th_ * 2 + 1.1 + 0.8 * np.sin(q * 3))
        filaments = 1.0 + 0.08 * fil * (0.4 + 0.6 * patch) * np.clip(u * 3, 0, 1)
        photon = np.exp(-((rr - h * 1.03) / (h * 0.022)) ** 2) * 0.85   # 가는 안쪽 고리
        outside = np.clip((rr - h * 0.99) / 0.004, 0, 1)
        frame_edge = np.clip((1.0 - np.maximum(np.abs(px), np.abs(py)) * scale) / 0.08, 0, 1)  # 그림 가장자리에서 0
        self.ring_base = ((1.0 * arc * filaments + photon) * outside * frame_edge).astype(np.float32)
        self.ring_doppler = (1.0 + 0.12 * -np.cos(self.th)).astype(np.float32)

        # ---- 움직이지 않는 빛 (미리 계산해 두고 매 프레임 더하기만 함) ----
        # 고리 주변 블룸
        bloom = 0.20 * np.exp(-np.clip(rr - h * 1.5, 0, None) / (h * 0.8))
        # 원반 선을 따라 길게 번지는 빛 (화면 끝까지)
        line_bloom = (0.45 * np.exp(-(np.abs(y) / 0.055) ** 1.3) + 0.14 * np.exp(-np.abs(y) / 0.18)) \
            * np.clip(1 - np.abs(x) / 1.4, 0, 1) ** 1.2
        # 원반 선이 고리와 만나는 좌우 두 지점의 강한 빛
        flare = 0.0
        for sx in (-1, 1):
            dx = x - sx * h * 1.45
            flare = flare + (1.5 * np.exp(-(dx / (h * 0.40)) ** 2 - (y / (h * 0.13)) ** 2)
                             + 0.45 * np.exp(-(dx ** 2 + (y * 1.4) ** 2) / (h * 0.75) ** 2))
        # 검은 원 안쪽, 원반 선 아래로 뿌옇게 번진 빛
        inside = np.clip((h - rr) / (h * 0.05), 0, 1)
        haze = inside * (0.55 * np.exp(-np.clip(y, 0, None) / (h * 0.45)) * np.clip((y + 0.012) / 0.01, 0, 1)
                         + 0.12 * np.exp(-np.clip(-y, 0, None) / (h * 0.12)))
        # 바깥쪽 희미한 소용돌이 가스
        lr = np.log(np.maximum(rr, 1e-3) / h)
        sw = (np.sin(th_ * 3 - lr * 7 + 1.3) * 0.6 + np.sin(th_ * 5 - lr * 11 + 0.4) * 0.4)
        swirl = (0.17 * np.clip(sw, 0, 1) ** 1.5 * np.exp(-((q - 2.5) / 1.2) ** 2)
                 * (0.6 + 0.4 * np.sin(q * 9 + th_ * 2)))
        # 원반 선 근처에서는 고리 사이의 어두운 틈·그림자 주변 어둠을 빛으로 채워 선과 고리를 하나로 이음
        near_line = np.exp(-(y / (h * 0.30)) ** 2)
        gap_fill = 0.75 * near_line * np.exp(-np.clip(rr - h * 1.25, 0, None) / (h * 0.25)) * outside
        self.glow_base = ((bloom * outside + line_bloom + flare + haze + swirl * outside + gap_fill) * frame_edge
                          ).astype(np.float32)

        # 사건의 지평선(검은 그림자) + 주변 은은한 어둠
        core = np.clip((h * 1.0 - rr) / (h * 0.03) + 0.5, 0, 1)
        halo = np.clip(1 - (rr - h) / (h * 0.6), 0, 1) ** 2 * 0.2 * (1 - np.exp(-(y / (h * 0.3)) ** 2))
        self.shadow = np.maximum(core, halo).astype(np.float32)
        self.core = core.astype(np.float32)
        rng = np.random.default_rng(7)
        self.phases = rng.uniform(0, 2 * np.pi, 8).astype(np.float32)
        self._prepare_sparse()

    def _streaks(self, theta, spiral, t, speed):
        """회전하는 흐름 무늬. 대비를 낮게(0.8~1.0) 해서 원반이 끊기지 않고 밝기만 은은하게 흐름"""
        p = self.phases
        phi = theta - t * speed + spiral
        s = (0.45 * np.sin(2 * phi + p[0])
             + 0.30 * np.sin(5 * phi + p[1] + spiral)
             + 0.25 * np.sin(9 * phi + p[2] - spiral))
        return 0.88 + 0.12 * s
    def _prepare_sparse(self):
        """빛이 있는 픽셀만 골라 두기 (빈 곳은 계산하지 않아 CPU 절약)"""
        eps = 0.002
        # 뒤쪽 원반은 블랙홀이 가림 (앞/뒤 경계는 계단이 생기지 않게 부드럽게)
        fw = np.clip(self.front_y / 0.006 + 0.5, 0, 1)
        disk_static = self.disk_base * (fw + (1 - fw) * (1 - self.core))
        flat = lambda a: a.reshape(-1)
        # 움직이는 픽셀(원반·고리)을 앞에, 번지는 빛·그림자만 있는 고정 픽셀을 뒤에 둠
        dyn = flat((disk_static > eps) | (self.ring_base > eps))
        stat = ~dyn & flat((self.shadow > eps) | (self.glow_base > eps))
        dyn_idx, stat_idx = np.flatnonzero(dyn), np.flatnonzero(stat)
        self.act = np.concatenate([dyn_idx, stat_idx])
        self.n_dyn = len(dyn_idx)
        self.d_idx = np.flatnonzero(flat(disk_static) > eps)
        self.r_idx = np.flatnonzero(flat(self.ring_base) > eps)
        d, r = self.d_idx, self.r_idx
        self.d_pos = np.searchsorted(dyn_idx, d)     # 움직이는 픽셀 목록 안에서의 위치
        self.r_pos = np.searchsorted(dyn_idx, r)
        self.d_amp = (1.8 * flat(disk_static) * flat(self.doppler))[d]
        self.d_th, self.d_sp, self.d_speed = flat(self.thd)[d], flat(self.spiral)[d], flat(self.disk_speed)[d]
        self.r_amp = (flat(self.ring_base) * flat(self.ring_doppler))[r]
        self.r_th = flat(self.th)[r]
        self.shadow_act = flat(self.shadow)[self.act]
        self.glow_act = flat(self.glow_base)[self.act]
        self.npx = self.size * self.size
        self._static_key = None

    def frame(self, t, tint=DEFAULT_TINT):
        """창 전체 크기 BGRA (premultiplied) 이미지, (픽셀 수, 4) 모양"""
        B, G, R, a = self.compute(t, tint)
        out = np.zeros((self.npx, 4), np.uint8)
        out[self.act] = (np.stack([B, G, R, a], axis=1) * 255).astype(np.uint8)
        return out

    @staticmethod
    def _composite(disk, ring, shadow, tint):
        """원반과 고리의 빛을 '더해서' 하나의 빛으로 합친 뒤 그림자 위에 얹음
        (한쪽이 다른 쪽을 덮으면 경계에 어두운 선이 생겨서, 실제 빛처럼 더함)"""
        light = disk * 0.55 + ring * 0.72
        a_light = np.clip(light, 0, 1)
        i = np.clip(light, 0, 1.5)
        hot = 0.45 * i ** 3   # 아주 뜨거운 곳은 하얗게
        tr, tg, tb = tint
        R = np.clip(1.5 * tr * i + hot, 0, 1) * a_light
        G = np.clip(1.5 * tg * i + hot, 0, 1) * a_light
        B = np.clip(1.5 * tb * i + hot, 0, 1) * a_light
        a = a_light + (1 - a_light) * shadow
        return B, G, R, np.clip(a, 0, 1)
    def compute_static(self, tint):
        """고정 픽셀(self.act[n_dyn:]) 값. 색이 바뀔 때만 다시 계산"""
        key = tuple(round(float(c), 3) for c in tint)
        if key != self._static_key:
            n = self.n_dyn
            g = self.glow_act[n:]
            self._static = self._composite(np.zeros_like(g), g, self.shadow_act[n:], tint)
            self._static_key = key
        return self._static

    def compute(self, t, tint=DEFAULT_TINT, dyn_only=False):
        """빛이 있는 픽셀(self.act)의 B, G, R(premultiplied), alpha 값 (0~1)
        tint: 빛 색 (R, G, B 0~1). dyn_only=True 면 움직이는 픽셀(self.act[:n_dyn])만"""
        w = SPIN_SPEED
        n = self.n_dyn
        disk = np.zeros(n, np.float32)
        ring = self.glow_act[:n].copy()
        disk[self.d_pos] = self.d_amp * self._streaks(self.d_th, self.d_sp, t * w, self.d_speed)
        ring[self.r_pos] += self.r_amp * (0.75 + 0.25 * self._streaks(self.r_th, 0.0, t * w * 1.6, 1.0))
        dyn = self._composite(disk, ring, self.shadow_act[:n], tint)
        if dyn_only:
            return dyn
        st = self.compute_static(tint)
        return tuple(np.concatenate([p, q]) for p, q in zip(dyn, st))


def make_space_background(w, h, cx, cy, hole_r):
    """별이 박힌 우주 배경 (BGR, 0~1 float)"""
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
    bg = np.clip(bg + glow[..., None] * np.array(tint[::-1], np.float32), 0, 1)   # BGR
    r = renderer or BlackHoleRenderer(size, scale)
    B, G, R, a = r.compute(t, tint)
    x0, y0 = cx - size // 2, cy - size // 2
    region = bg[y0:y0 + size, x0:x0 + size].reshape(-1, 3).copy()
    region[r.act] = np.stack([B, G, R], 1) + (1 - a)[:, None] * region[r.act]
    bg[y0:y0 + size, x0:x0 + size] = region.reshape(size, size, 3)
    ox, oy = (w - w_out) // 2, (h - h_out) // 2
    bg = bg[oy:oy + h_out, ox:ox + w_out]
    return np.ascontiguousarray((np.clip(bg[..., ::-1], 0, 1) * 255).astype(np.uint8))   # RGB
