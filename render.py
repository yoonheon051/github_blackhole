"""블랙홀 그림 (numpy 만 씀. Windows 배경화면과 깃허브 프로필 GIF 가 같이 씀)

- BlackHoleRenderer: 블랙홀(강착원반·빛 고리·그림자) 계산
- make_space_background: 별이 박힌 우주 배경
- render_still: 배경 + 블랙홀을 합친 한 장 (RGB uint8)

빛 색(tint)은 (R, G, B) 한 가지 색이거나, 여러 색을 섞는 팔레트 (K, 4) 배열 [R, G, B, 비중] 이다.
팔레트면 색마다 비중만큼 원반 둘레를 나눠 맡고, 원반과 함께 돌며 경계에서 부드럽게 섞인다.
"""
import math

import numpy as np

DEFAULT_TINT = (1.0, 0.55, 0.2)   # 언어를 모를 때: 주황

# ---------------- 설정 ----------------
SPIN_SPEED = 0.9       # 회전 속도 (라디안/초, 클수록 빠름)
PITCH_DEG = 4.5        # 앞으로 숙인 각도 (0 이면 정확히 옆모습. 클수록 원반 윗면이 보임)
TILT = math.sin(math.radians(PITCH_DEG))   # 원반이 화면에서 납작해지는 비율
DISK_PITCH_DEG = 10    # 강착원반을 내려다보는 각도. 앞쪽 원반이 검은 원 아래를 가리는 띠의 두께를 정함
DISK_TILT = math.sin(math.radians(DISK_PITCH_DEG))
ROLL_DEG = 12           # 블랙홀 전체 기울기 (양수: 원반 선이 오른쪽 위로 올라감)
HORIZON = 0.24         # 사건의 지평선(검은 원) 반지름, 창 반지름 대비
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

        # 기울어진 원반 좌표 (빛 고리보다 조금 더 내려다본 각도라, 앞쪽 원반이 띠처럼 검은 원 아래를 가림)
        yd = y / DISK_TILT
        self.rd = np.hypot(x, yd)
        self.thd = np.arctan2(yd, x)

        h = HORIZON
        r_in, r_out = h * 1.02, 1.0
        rd = self.rd
        # 강착원반: 비스듬히 내려다본 납작한 원반. 앞쪽 절반은 블랙홀 앞을 가로지르는 띠가 됨
        # (NASA 블랙홀 시각화처럼 안쪽 끝이 가장 밝고 바깥으로 갈수록 어두워짐)
        ramp_in = np.clip((rd - r_in) / 0.06, 0, 1) ** 0.7   # 안쪽 끝은 또렷하게
        fall = np.clip((r_in / np.maximum(rd, 1e-3)) ** 0.45, 0, 1)
        edge_out = np.clip((r_out - rd) / 0.22, 0, 1) ** 0.8     # 바깥 끝이 타원 모양으로 드러나게
        # 원반의 가는 결: 동심원을 따라가되 각도에 따라 휘고 세기가 들쭉날쭉해서 끊긴 고리처럼 보이지 않음
        # 원반의 가는 결은 원반과 함께 돌아야 해서 매 프레임 계산함 (_disk_flow). 여기서는 재료만 준비
        qd = rd / h
        self.qd = qd
        # 납작하게 눌린 원반이라 세로로 결이 아주 촘촘해짐 → 한 픽셀보다 가는 결은 흐리게 지워서 계단 무늬를 막음
        gy, gx = np.gradient(qd)
        dq = np.hypot(gx, gy)                       # 한 픽셀 갈 때 qd 변화량
        self.fil_w = [a * np.clip(1.0 - k * dq / 1.2, 0, 1) for k, a in ((23, 0.5), (53, 0.3), (109, 0.2))]
        frame_edge = np.clip((1.0 - np.maximum(np.abs(px), np.abs(py)) * scale) / 0.08, 0, 1)  # 그림 가장자리에서 0
        self.disk_base = (ramp_in * fall * edge_out * frame_edge).astype(np.float32)
        self.doppler = (1.0 + 0.22 * -np.cos(self.thd)).astype(np.float32)   # 다가오는 왼쪽이 더 밝음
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
        # 앞쪽 원반 띠가 덮는 정도. 띠 뒤로 지나가는 빛 고리 아랫부분·검은 원은 가려짐
        front = np.clip(y / 0.006 + 0.5, 0, 1)
        self.band = np.clip(self.disk_base * front * 3.0, 0, 1).astype(np.float32)
        behind = 1 - 0.95 * self.band
        self.ring_base = ((1.0 * arc * filaments + photon) * outside * frame_edge * behind).astype(np.float32)
        self.ring_doppler = (1.0 + 0.12 * -np.cos(self.th)).astype(np.float32)

        # ---- 움직이지 않는 빛 (미리 계산해 두고 매 프레임 더하기만 함) ----
        # 고리 주변 블룸
        bloom = 0.20 * np.exp(-np.clip(rr - h * 1.5, 0, None) / (h * 0.8)) * behind
        # 원반 선을 따라 길게 번지는 빛 (화면 끝까지)
        line_bloom = (0.28 * np.exp(-(np.abs(y) / 0.055) ** 1.3) + 0.10 * np.exp(-np.abs(y) / 0.18)) \
            * np.clip(1 - np.abs(x) / 1.4, 0, 1) ** 1.2
        # 원반 선이 고리와 만나는 좌우 두 지점의 강한 빛
        flare = 0.0
        for sx in (-1, 1):
            dx = x - sx * h * 1.45
            flare = flare + (0.45 * np.exp(-(dx / (h * 0.40)) ** 2 - (y / (h * 0.13)) ** 2)
                             + 0.2 * np.exp(-(dx ** 2 + (y * 1.4) ** 2) / (h * 0.75) ** 2))
        # 검은 원 안쪽: 앞쪽 원반 띠가 있는 곳만 빛나고, 띠 위쪽은 완전히 검게
        # (넓게 번지면 블랙홀 뒤쪽 원반이 비쳐 보이는 것처럼 보여서 막음)
        inside = np.clip((h - rr) / (h * 0.05), 0, 1)
        keep = 1 - inside * (1 - np.clip(self.band * 1.5, 0, 1))
        haze = 0.0
        line_bloom = line_bloom * keep
        flare = flare * keep
        # 바깥쪽 희미한 소용돌이 가스
        lr = np.log(np.maximum(rr, 1e-3) / h)
        sw = (np.sin(th_ * 3 - lr * 7 + 1.3) * 0.6 + np.sin(th_ * 5 - lr * 11 + 0.4) * 0.4)
        swirl = (0.17 * np.clip(sw, 0, 1) ** 1.5 * np.exp(-((q - 2.5) / 1.2) ** 2)
                 * (0.6 + 0.4 * np.sin(q * 9 + th_ * 2)))
        # 원반 선 근처에서는 고리 사이의 어두운 틈·그림자 주변 어둠을 빛으로 채워 선과 고리를 하나로 이음
        near_line = np.exp(-(y / (h * 0.30)) ** 2)
        gap_fill = 0.4 * near_line * np.exp(-np.clip(rr - h * 1.25, 0, None) / (h * 0.25)) * outside
        # 원반이 있는 곳은 움직이는 원반이 빛을 내므로 고정된 번짐을 줄임 (안 그러면 하얗게 포화돼서 멈춰 보임)
        on_disk = 1 - 0.65 * np.clip(self.disk_base * 1.5, 0, 1)
        self.glow_base = ((bloom * outside + line_bloom + flare + haze + swirl * outside + gap_fill) * frame_edge
                          * on_disk).astype(np.float32)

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
    def _disk_flow(self, tw):
        """원반 밝기 무늬: 가는 결과 덩어리가 원반과 함께 돎. 안쪽일수록 빨리 돌아서(차등 회전) 결이 늘어나며 흐름
        (NASA 블랙홀 시각화처럼 원반 전체가 흘러가 보이게)"""
        phi = self.d_th - tw * self.d_speed                    # 원반과 같이 도는 각도
        warp = 1.3 * np.sin(phi * 2 + 0.4) + 0.7 * np.sin(phi * 5 + 1.9) + self.d_wq
        q1, q2, q3 = self.d_q
        w1, w2, w3 = self.d_fw
        fil = w1 * np.sin(q1 + warp) + w2 * np.sin(q2 + 1.5 * warp) + w3 * np.sin(q3 - warp)
        clump = 0.5 + 0.5 * np.sin(phi * 3 + self.d_cq) * np.sin(phi * 2 - 0.7 + 0.5 * self.d_cq)
        tex = 1.0 + 0.3 * fil * (0.5 + 0.5 * clump)
        return self._streaks(self.d_th, self.d_sp, tw, self.d_speed) * tex * (0.7 + 0.3 * clump)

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
        self.d_amp = (2.2 * flat(disk_static) * flat(self.doppler))[d]
        self.d_th, self.d_sp, self.d_speed = flat(self.thd)[d], flat(self.spiral)[d], flat(self.disk_speed)[d]
        q = flat(self.qd)[d]
        self.d_q = [(q * k).astype(np.float32) for k in (23, 53, 109)]          # 결 위상 (반지름 방향)
        self.d_fw = [flat(w)[d].astype(np.float32) for w in self.fil_w]          # 결 세기 (계단 방지 반영)
        self.d_wq = (0.8 * np.sin(q * 2.1)).astype(np.float32)                  # 결이 반지름 따라 휘는 정도
        self.d_cq = (0.6 + 0.9 * np.sin(q * 1.7)).astype(np.float32)            # 덩어리 무늬 위상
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
        key = np.round(as_palette(tint), 3).tobytes()
        if key != self._static_key:
            n = self.n_dyn
            g = self.glow_act[n:]
            self._static = self._composite(np.zeros_like(g), g, self.shadow_act[n:],
                                           palette_colors(tint, self._glow_angle()[n:]))
            self._static_key = key
        return self._static

    def _glow_angle(self):
        """움직이지 않는 빛의 색을 정할 각도 (빛 고리 기준 각도)"""
        if not hasattr(self, "_act_th"):
            self._act_th = self.th.reshape(-1)[self.act]
        return self._act_th

    def compute(self, t, tint=DEFAULT_TINT, dyn_only=False):
        """빛이 있는 픽셀(self.act)의 B, G, R(premultiplied), alpha 값 (0~1)
        tint: 빛 색 (R, G, B 0~1). dyn_only=True 면 움직이는 픽셀(self.act[:n_dyn])만"""
        w = SPIN_SPEED
        n = self.n_dyn
        disk = np.zeros(n, np.float32)
        ring = self.glow_act[:n].copy()
        disk[self.d_pos] = self.d_amp * self._disk_flow(t * w)
        ring_mov = self.r_amp * (0.75 + 0.25 * self._streaks(self.r_th, 0.0, t * w * 1.6, 1.0))
        ring[self.r_pos] += ring_mov
        p = as_palette(tint)
        if (p[:, 3] > p[:, 3].sum() * 1e-3).sum() <= 1:     # 한 가지 색: 빠른 길
            col = palette_colors(p, None)
        else:
            # 원반·고리·고정 빛이 각자 자기 각도의 색을 갖고, 밝기 비율대로 섞음
            # 원반 색은 흐름 무늬와 같이 돌고(나선 포함), 고리 색은 고리 회전 속도로 돎
            c_disk = palette_colors(p, self.d_th - t * w * self.d_speed + self.d_sp)
            c_ring = palette_colors(p, self.r_th - t * w * 1.6)
            c_glow = palette_colors(p, self._glow_angle()[:n])
            g = self.glow_act[:n]
            num = c_glow * g
            num[:, self.r_pos] += c_ring * ring_mov
            lum = ring * 0.72
            num *= 0.72
            num[:, self.d_pos] += c_disk * (disk[self.d_pos] * 0.55)
            lum = lum + disk * 0.55
            col = num / np.maximum(lum, 1e-6)
        dyn = self._composite(disk, ring, self.shadow_act[:n], col)
        if dyn_only:
            return dyn
        st = self.compute_static(tint)
        return tuple(np.concatenate([p, q]) for p, q in zip(dyn, st))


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
    region = bg[y0:y0 + size, x0:x0 + size].reshape(-1, 3).copy()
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
    full = np.zeros((size * size, 4), np.float32)          # 블랙홀 영역: B, G, R(premultiplied), alpha
    full[r.act] = np.stack([B, G, R, a], 1)
    full = full.reshape(size, size, 4)
    ys, xs = slice(max(y0, 0), min(y0 + size, h_out)), slice(max(x0, 0), min(x0 + size, w_out))
    sub = full[ys.start - y0:ys.stop - y0, xs.start - x0:xs.stop - x0]
    bg[ys, xs] = sub[..., :3] + (1 - sub[..., 3:]) * bg[ys, xs]
    return np.ascontiguousarray((np.clip(bg[..., ::-1], 0, 1) * 255).astype(np.uint8))   # RGB
