"""블랙홀 움직이는 배경화면 (초안)

- 화면 정중앙에 블랙홀이 있고, 강착원반(사건의 지평선 주변 빛 고리)이 계속 돌아갑니다.
- 기본: 배경화면 모드. 바탕화면 아이콘 뒤, 별이 박힌 우주 배경 위에 그려집니다.
  창이 화면을 덮고 있으면(최대화·전체화면) 멈춰서 CPU를 아낍니다.
- --overlay 로 실행하면 예전처럼 모든 창 위에 떠 있는 시메지 모드 (클릭은 통과).
- 끄기: Ctrl + Alt + Q  (끄면 원래 배경화면으로 돌아감)

실행: run_blackhole.bat  (또는  pythonw blackhole.py [--overlay])
필요: Windows, Python 3.13, numpy (_lib 폴더에 들어 있음)
"""
import ctypes
import math
import os
import sys
import time
from ctypes import wintypes

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "_lib"))
import numpy as np  # noqa: E402
import threading  # noqa: E402

from triggers import DEFAULT_TINT, Triggers  # noqa: E402

# ---------------- 설정 ----------------
SIZE_RATIO = 0.8       # 화면 높이 대비 블랙홀 최대 크기 (실제 크기는 Claude 사용량으로 정해짐, triggers.py)
FPS = 30
SPIN_SPEED = 0.9       # 회전 속도 (라디안/초, 클수록 빠름)
PITCH_DEG = 4.5        # 앞으로 숙인 각도 (0 이면 정확히 옆모습. 클수록 원반 윗면이 보임)
TILT = math.sin(math.radians(PITCH_DEG))   # 원반이 화면에서 납작해지는 비율
ROLL_DEG = 12           # 블랙홀 전체 기울기 (양수: 원반 선이 오른쪽 위로 올라감)
HORIZON = 0.24         # 사건의 지평선(검은 원) 반지름, 창 반지름 대비
TOPMOST = True         # (오버레이 모드) True: 항상 위, False: 일반 창처럼 다른 창 뒤로 감
STAR_DENSITY = 1 / 700  # (배경화면 모드) 픽셀당 별 개수

# ---------------- Win32 ----------------
user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)

try:
    ctypes.WinDLL("shcore").SetProcessDpiAwareness(2)
except Exception:
    user32.SetProcessDPIAware()

WS_POPUP = 0x80000000
WS_EX_LAYERED = 0x00080000
WS_EX_TRANSPARENT = 0x00000020
WS_EX_TOOLWINDOW = 0x00000080
WS_EX_TOPMOST = 0x00000008
WS_EX_NOACTIVATE = 0x08000000
ULW_ALPHA = 2
SW_SHOWNOACTIVATE = 4
PM_REMOVE = 1
WM_QUIT = 0x0012
WM_HOTKEY = 0x0312
MOD_ALT, MOD_CONTROL, MOD_NOREPEAT = 0x1, 0x2, 0x4000
HWND_TOPMOST = wintypes.HWND(-1)
SWP_NOMOVE, SWP_NOSIZE, SWP_NOACTIVATE = 0x2, 0x1, 0x10


class BLENDFUNCTION(ctypes.Structure):
    _fields_ = [("BlendOp", ctypes.c_ubyte), ("BlendFlags", ctypes.c_ubyte),
                ("SourceConstantAlpha", ctypes.c_ubyte), ("AlphaFormat", ctypes.c_ubyte)]


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [("biSize", wintypes.DWORD), ("biWidth", wintypes.LONG), ("biHeight", wintypes.LONG),
                ("biPlanes", wintypes.WORD), ("biBitCount", wintypes.WORD),
                ("biCompression", wintypes.DWORD), ("biSizeImage", wintypes.DWORD),
                ("biXPelsPerMeter", wintypes.LONG), ("biYPelsPerMeter", wintypes.LONG),
                ("biClrUsed", wintypes.DWORD), ("biClrImportant", wintypes.DWORD)]


user32.CreateWindowExW.restype = wintypes.HWND
user32.CreateWindowExW.argtypes = [wintypes.DWORD, wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD,
                                   ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                                   wintypes.HWND, wintypes.HMENU, wintypes.HINSTANCE, wintypes.LPVOID]
user32.UpdateLayeredWindow.argtypes = [wintypes.HWND, wintypes.HDC, ctypes.POINTER(wintypes.POINT),
                                       ctypes.POINTER(wintypes.SIZE), wintypes.HDC,
                                       ctypes.POINTER(wintypes.POINT), wintypes.DWORD,
                                       ctypes.POINTER(BLENDFUNCTION), wintypes.DWORD]
user32.GetDC.restype = wintypes.HDC
user32.GetDC.argtypes = [wintypes.HWND]
user32.ReleaseDC.argtypes = [wintypes.HWND, wintypes.HDC]
user32.PeekMessageW.argtypes = [ctypes.POINTER(wintypes.MSG), wintypes.HWND, wintypes.UINT,
                                wintypes.UINT, wintypes.UINT]
user32.DispatchMessageW.argtypes = [ctypes.POINTER(wintypes.MSG)]
user32.TranslateMessage.argtypes = [ctypes.POINTER(wintypes.MSG)]
user32.RegisterHotKey.argtypes = [wintypes.HWND, ctypes.c_int, wintypes.UINT, wintypes.UINT]
user32.SetWindowPos.argtypes = [wintypes.HWND, wintypes.HWND, ctypes.c_int, ctypes.c_int,
                                ctypes.c_int, ctypes.c_int, wintypes.UINT]
user32.ShowWindow.argtypes = [wintypes.HWND, ctypes.c_int]
user32.DestroyWindow.argtypes = [wintypes.HWND]
gdi32.CreateCompatibleDC.restype = wintypes.HDC
gdi32.CreateCompatibleDC.argtypes = [wintypes.HDC]
gdi32.CreateDIBSection.restype = wintypes.HBITMAP
gdi32.CreateDIBSection.argtypes = [wintypes.HDC, ctypes.POINTER(BITMAPINFOHEADER), wintypes.UINT,
                                   ctypes.POINTER(ctypes.c_void_p), wintypes.HANDLE, wintypes.DWORD]
gdi32.SelectObject.restype = wintypes.HGDIOBJ
gdi32.SelectObject.argtypes = [wintypes.HDC, wintypes.HGDIOBJ]


# ---------------- 그림 ----------------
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

# ---------------- 색·크기 변화 ----------------
class HoleController:
    """트리거가 정한 목표 색·크기로 블랙홀을 부드럽게 바꿔 줌
    - 색: 매 프레임 조금씩 목표 색으로 섞음
    - 크기: 새 크기의 그림 준비(무거움)를 백그라운드에서 하고, 다 되면 바꿔 끼움 (조금씩 여러 번)"""

    STEP = 0.03   # 한 번에 바꾸는 크기

    def __init__(self, size, triggers):
        self.size = size
        self.triggers = triggers
        self.tint = np.array(triggers.target_tint, np.float32)
        self.renderer = BlackHoleRenderer(size, triggers.target_scale)
        self.version = 0          # 그림이 바뀔 때마다 1씩 (배경화면 모드에서 영역 다시 칠할 때 씀)
        self._next = None
        self._building = False

    def update(self, dt):
        target = np.array(self.triggers.target_tint, np.float32)
        self.tint += (target - self.tint) * (1 - math.exp(-dt / 1.5))

        if self._next is not None:
            self.renderer, self._next = self._next, None
            self.version += 1
        elif not self._building:
            diff = self.triggers.target_scale - self.renderer.scale
            if abs(diff) > 0.005:
                scale = self.renderer.scale + max(-self.STEP, min(self.STEP, diff))
                self._building = True
                threading.Thread(target=self._build, args=(scale,), daemon=True).start()

    def _build(self, scale):
        try:
            self._next = BlackHoleRenderer(self.size, scale)
        finally:
            self._building = False

    def compute(self, t, dyn_only=False):
        return self.renderer.compute(t, tuple(self.tint), dyn_only)

    def compute_static(self):
        return self.renderer.compute_static(tuple(self.tint))

    def frame(self, t):
        return self.renderer.frame(t, tuple(self.tint))


def parse_overrides():
    """테스트용: --lang Kotlin  /  --tokens 1500000  로 트리거 값을 직접 지정"""
    lang = tokens = None
    a = sys.argv
    if "--lang" in a:
        lang = a[a.index("--lang") + 1]
    if "--tokens" in a:
        tokens = int(a[a.index("--tokens") + 1])
    return Triggers(lang, tokens).start()


# ---------------- 오버레이(시메지) 모드 ----------------
def main_overlay():
    sw, sh = user32.GetSystemMetrics(0), user32.GetSystemMetrics(1)
    size = int(sh * SIZE_RATIO) // 2 * 2
    x, y = (sw - size) // 2, (sh - size) // 2

    ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE
    if TOPMOST:
        ex |= WS_EX_TOPMOST
    hwnd = user32.CreateWindowExW(ex, "STATIC", "BlackHole", WS_POPUP, x, y, size, size,
                                  None, None, None, None)
    if not hwnd:
        raise ctypes.WinError(ctypes.get_last_error())

    screen_dc = user32.GetDC(None)
    mem_dc = gdi32.CreateCompatibleDC(screen_dc)
    bmi = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), size, -size, 1, 32, 0, 0, 0, 0, 0, 0)
    bits = ctypes.c_void_p()
    hbmp = gdi32.CreateDIBSection(mem_dc, ctypes.byref(bmi), 0, ctypes.byref(bits), None, 0)
    gdi32.SelectObject(mem_dc, hbmp)

    blend = BLENDFUNCTION(0, 0, 255, 1)
    pt_dst, pt_src = wintypes.POINT(x, y), wintypes.POINT(0, 0)
    sz = wintypes.SIZE(size, size)
    nbytes = size * size * 4

    hole = HoleController(size, parse_overrides())
    user32.RegisterHotKey(None, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, ord("Q"))
    user32.ShowWindow(hwnd, SW_SHOWNOACTIVATE)

    msg = wintypes.MSG()
    t0 = time.perf_counter()
    frame_dt = 1.0 / FPS
    n = 0
    running = True
    while running:
        start = time.perf_counter()
        while user32.PeekMessageW(ctypes.byref(msg), None, 0, 0, PM_REMOVE):
            if msg.message in (WM_HOTKEY, WM_QUIT):
                running = False
            user32.TranslateMessage(ctypes.byref(msg))
            user32.DispatchMessageW(ctypes.byref(msg))
        if not running:
            break

        hole.update(frame_dt)
        img = hole.frame(start - t0)
        ctypes.memmove(bits, img.ctypes.data, nbytes)
        user32.UpdateLayeredWindow(hwnd, screen_dc, ctypes.byref(pt_dst), ctypes.byref(sz), mem_dc,
                                   ctypes.byref(pt_src), 0, ctypes.byref(blend), ULW_ALPHA)
        n += 1
        if TOPMOST and n % (FPS * 2) == 0:   # 다른 '항상 위' 창에 묻히지 않게 가끔 다시 올림
            user32.SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)

        left = frame_dt - (time.perf_counter() - start)
        if left > 0:
            time.sleep(left)

    user32.UnregisterHotKey(None, 1)
    user32.DestroyWindow(hwnd)
    user32.ReleaseDC(None, screen_dc)


# ---------------- 배경화면 모드 ----------------
LRESULT = ctypes.c_ssize_t
WNDPROC = ctypes.WINFUNCTYPE(LRESULT, wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM)
WNDENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)


class WNDCLASSW(ctypes.Structure):
    _fields_ = [("style", wintypes.UINT), ("lpfnWndProc", WNDPROC), ("cbClsExtra", ctypes.c_int),
                ("cbWndExtra", ctypes.c_int), ("hInstance", wintypes.HINSTANCE), ("hIcon", wintypes.HICON),
                ("hCursor", wintypes.HANDLE), ("hbrBackground", wintypes.HBRUSH),
                ("lpszMenuName", wintypes.LPCWSTR), ("lpszClassName", wintypes.LPCWSTR)]


class PAINTSTRUCT(ctypes.Structure):
    _fields_ = [("hdc", wintypes.HDC), ("fErase", wintypes.BOOL), ("rcPaint", wintypes.RECT),
                ("fRestore", wintypes.BOOL), ("fIncUpdate", wintypes.BOOL), ("rgbReserved", ctypes.c_byte * 32)]


WS_CHILD, WS_VISIBLE = 0x40000000, 0x10000000
WM_PAINT, WM_ERASEBKGND = 0x000F, 0x0014
SRCCOPY = 0x00CC0020
SMTO_NORMAL = 0
SPI_GETDESKWALLPAPER, SPI_SETDESKWALLPAPER = 0x0073, 0x0014

user32.DefWindowProcW.restype = LRESULT
user32.DefWindowProcW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
user32.RegisterClassW.argtypes = [ctypes.POINTER(WNDCLASSW)]
user32.FindWindowW.restype = wintypes.HWND
user32.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
user32.FindWindowExW.restype = wintypes.HWND
user32.FindWindowExW.argtypes = [wintypes.HWND, wintypes.HWND, wintypes.LPCWSTR, wintypes.LPCWSTR]
user32.SendMessageTimeoutW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM,
                                       wintypes.UINT, wintypes.UINT, ctypes.POINTER(ctypes.c_size_t)]
user32.EnumWindows.argtypes = [WNDENUMPROC, wintypes.LPARAM]
user32.GetClientRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
user32.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
user32.BeginPaint.restype = wintypes.HDC
user32.BeginPaint.argtypes = [wintypes.HWND, ctypes.POINTER(PAINTSTRUCT)]
user32.EndPaint.argtypes = [wintypes.HWND, ctypes.POINTER(PAINTSTRUCT)]
user32.IsWindow.argtypes = [wintypes.HWND]
user32.IsZoomed.argtypes = [wintypes.HWND]
user32.GetForegroundWindow.restype = wintypes.HWND
user32.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user32.InvalidateRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT), wintypes.BOOL]
user32.SystemParametersInfoW.argtypes = [wintypes.UINT, wintypes.UINT, wintypes.LPVOID, wintypes.UINT]
gdi32.BitBlt.argtypes = [wintypes.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                         wintypes.HDC, ctypes.c_int, ctypes.c_int, wintypes.DWORD]


def find_wallpaper_host():
    """바탕화면 아이콘 '뒤'에 있는 WorkerW 창 찾기 (Wallpaper Engine 등이 쓰는 방법)"""
    progman = user32.FindWindowW("Progman", None)
    res = ctypes.c_size_t()
    # Progman 에게 아이콘 뒤 WorkerW 를 만들어 달라고 요청
    user32.SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, ctypes.byref(res))
    user32.SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, ctypes.byref(res))

    # Windows 11 24H2 이후: WorkerW 가 Progman 의 자식으로 생김
    worker = user32.FindWindowExW(progman, None, "WorkerW", None)
    if worker:
        return worker

    # 예전 Windows: 아이콘(SHELLDLL_DefView)을 가진 창 바로 다음의 WorkerW
    found = []

    def cb(hwnd, _):
        if user32.FindWindowExW(hwnd, None, "SHELLDLL_DefView", None):
            w = user32.FindWindowExW(None, hwnd, "WorkerW", None)
            if w:
                found.append(w)
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return found[0] if found else None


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


def foreground_covers_screen(sw, sh):
    """지금 앞에 있는 창이 화면을 가리고 있는지 (최대화/전체화면)"""
    fg = user32.GetForegroundWindow()
    if not fg:
        return False
    buf = ctypes.create_unicode_buffer(64)
    user32.GetClassNameW(fg, buf, 64)
    if buf.value in ("Progman", "WorkerW", "Shell_TrayWnd", "Shell_SecondaryTrayWnd"):
        return False
    if user32.IsZoomed(fg):
        return True
    rc = wintypes.RECT()
    user32.GetWindowRect(fg, ctypes.byref(rc))
    return rc.left <= 0 and rc.top <= 0 and rc.right >= sw and rc.bottom >= sh


def refresh_wallpaper():
    """원래 배경화면 다시 그리기"""
    buf = ctypes.create_unicode_buffer(520)
    user32.SystemParametersInfoW(SPI_GETDESKWALLPAPER, 520, buf, 0)
    user32.SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, buf, 0)


def main_wallpaper():
    # 부팅 직후엔 바탕화면이 아직 준비 안 됐을 수 있어 최대 60초 기다림
    host = None
    for _ in range(30):
        host = find_wallpaper_host()
        if host:
            break
        time.sleep(2)
    if not host:
        user32.MessageBoxW(None, "바탕화면 뒤 창(WorkerW)을 찾지 못했어요.\n--overlay 모드로 실행해 보세요.",
                           "블랙홀", 0x10)
        return

    rc = wintypes.RECT()
    user32.GetClientRect(host, ctypes.byref(rc))
    W, H = rc.right - rc.left, rc.bottom - rc.top
    # 주 모니터 중앙 (WorkerW 는 모든 모니터를 덮으므로 가상 화면 원점 기준으로 변환)
    vx, vy = user32.GetSystemMetrics(76), user32.GetSystemMetrics(77)
    sw, sh = user32.GetSystemMetrics(0), user32.GetSystemMetrics(1)
    cx, cy = -vx + sw // 2, -vy + sh // 2

    size = int(sh * SIZE_RATIO) // 2 * 2
    x0, y0 = cx - size // 2, cy - size // 2

    # 화면 전체 크기 그림판 (DIB) 하나에 배경 + 블랙홀을 그려 두고, 창에 복사
    screen_dc = user32.GetDC(None)
    mem_dc = gdi32.CreateCompatibleDC(screen_dc)
    user32.ReleaseDC(None, screen_dc)
    bmi = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), W, -H, 1, 32, 0, 0, 0, 0, 0, 0)
    bits = ctypes.c_void_p()
    hbmp = gdi32.CreateDIBSection(mem_dc, ctypes.byref(bmi), 0, ctypes.byref(bits), None, 0)
    gdi32.SelectObject(mem_dc, hbmp)
    canvas = np.ctypeslib.as_array((ctypes.c_ubyte * (W * H * 4)).from_address(bits.value)).reshape(H, W, 4)

    bg_static, glow = make_space_background(W, H, cx, cy, size / 2 * HORIZON)
    canvas[..., 3] = 255

    hole = HoleController(size, parse_overrides())
    ys, xs = slice(max(y0, 0), min(y0 + size, H)), slice(max(x0, 0), min(x0 + size, W))
    ry, rx = slice(ys.start - y0, ys.stop - y0), slice(xs.start - x0, xs.stop - x0)
    region = np.zeros((size * size, 3), np.uint8)      # 블랙홀 영역 (배경 + 블랙홀)
    region_view = region.reshape(size, size, 3)[ry, rx]
    region_bg = np.zeros((size, size, 3), np.float32)
    region_bg_u8 = act_bg = bg_tint = None
    act = hole.renderer.act

    def paint_background(tint):
        """우주 배경 + 언어 색 빛을 화면 전체에 다시 칠함 (색이 바뀔 때만, 무거움)"""
        nonlocal region_bg_u8, act_bg, bg_tint
        bg_tint = np.array(tint, np.float32)
        bgr = bg_tint[::-1]
        bg = bg_static + glow[..., None] * bgr
        np.clip(bg, 0, 1, out=bg)
        canvas[..., :3] = (bg * 255).astype(np.uint8)
        region_bg[ry, rx] = bg[ys, xs]
        region_bg_u8 = (region_bg.reshape(-1, 3) * 255).astype(np.uint8)
        region[:] = region_bg_u8
        act_bg = region_bg.reshape(-1, 3)[act]
        paint_static()

    def paint_static():
        """번지는 빛만 있는 고정 픽셀을 칠함 (색·크기·배경이 바뀔 때만)"""
        n = hole.renderer.n_dyn
        B, G, R, a = hole.compute_static()
        px = np.stack([B, G, R], axis=1) + (1 - a)[:, None] * act_bg[n:]
        region[act[n:]] = (px * 255).astype(np.uint8)

    paint_background(hole.tint)
    version = hole.version
    last = last_bg = time.perf_counter()

    @WNDPROC
    def wndproc(hwnd, msg, wp, lp):
        if msg == WM_PAINT:
            ps = PAINTSTRUCT()
            hdc = user32.BeginPaint(hwnd, ctypes.byref(ps))
            gdi32.BitBlt(hdc, 0, 0, W, H, mem_dc, 0, 0, SRCCOPY)
            user32.EndPaint(hwnd, ctypes.byref(ps))
            return 0
        if msg == WM_ERASEBKGND:
            return 1
        return user32.DefWindowProcW(hwnd, msg, wp, lp)

    wc = WNDCLASSW()
    wc.lpfnWndProc = wndproc
    wc.lpszClassName = "BlackHoleWallpaper"
    user32.RegisterClassW(ctypes.byref(wc))
    # Windows 11 24H2 부터 바탕화면이 DirectComposition 으로 합성돼서,
    # 자식 창도 layered 여야 화면에 보임 (불투명도 255 로 설정)
    hwnd = user32.CreateWindowExW(WS_EX_LAYERED, "BlackHoleWallpaper", "BlackHole", WS_CHILD | WS_VISIBLE,
                                  0, 0, W, H, host, None, None, None)
    if not hwnd:
        raise ctypes.WinError(ctypes.get_last_error())
    user32.SetLayeredWindowAttributes.argtypes = [wintypes.HWND, wintypes.COLORREF, ctypes.c_ubyte, wintypes.DWORD]
    user32.SetLayeredWindowAttributes(hwnd, 0, 255, 0x2)
    user32.InvalidateRect(hwnd, None, False)
    user32.RegisterHotKey(None, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, ord("Q"))

    msg = wintypes.MSG()
    t0 = time.perf_counter()
    frame_dt = 1.0 / FPS
    paused, last_check = False, 0.0
    running = True
    while running:
        start = time.perf_counter()
        while user32.PeekMessageW(ctypes.byref(msg), None, 0, 0, PM_REMOVE):
            if msg.message in (WM_HOTKEY, WM_QUIT):
                running = False
            user32.TranslateMessage(ctypes.byref(msg))
            user32.DispatchMessageW(ctypes.byref(msg))
        if not running or not user32.IsWindow(hwnd):   # 탐색기가 재시작되면 종료
            break

        if start - last_check > 0.5:
            last_check = start
            paused = foreground_covers_screen(sw, sh)

        if not paused:
            hole.update(start - last)
            last = start
            if hole.version != version:   # 크기가 바뀌면 블랙홀 영역을 배경으로 다시 칠하고 시작
                version = hole.version
                region[:] = region_bg_u8
                act = hole.renderer.act
                act_bg = region_bg.reshape(-1, 3)[act]
                paint_static()
            # 언어 색이 바뀌는 중이면 배경 빛도 따라 바꿈 (0.4초에 한 번만)
            if np.abs(hole.tint - bg_tint).max() > 0.02 and start - last_bg > 0.4:
                last_bg = start
                paint_background(hole.tint)
                user32.InvalidateRect(hwnd, None, False)
            B, G, R, a = hole.compute(start - t0, dyn_only=True)
            n = hole.renderer.n_dyn
            px = np.stack([B, G, R], axis=1) + (1 - a)[:, None] * act_bg[:n]
            region[act[:n]] = (px * 255).astype(np.uint8)
            canvas[ys, xs, :3] = region_view
            hdc = user32.GetDC(hwnd)
            gdi32.BitBlt(hdc, xs.start, ys.start, xs.stop - xs.start, ys.stop - ys.start,
                         mem_dc, xs.start, ys.start, SRCCOPY)
            user32.ReleaseDC(hwnd, hdc)
            wait = frame_dt
        else:
            wait = 0.25
            last = start

        left = wait - (time.perf_counter() - start)
        if left > 0:
            time.sleep(left)

    user32.UnregisterHotKey(None, 1)
    if user32.IsWindow(hwnd):
        user32.DestroyWindow(hwnd)
    refresh_wallpaper()


if __name__ == "__main__":
    if "--bench" in sys.argv:   # 개발용: 한 프레임 그리는 데 걸리는 시간 측정
        r = BlackHoleRenderer(864, 0.8)
        s = time.perf_counter()
        for i in range(10):
            r.frame(i * 0.1)
        print(f"{(time.perf_counter() - s) / 10 * 1000:.1f} ms/frame")
    elif "--overlay" in sys.argv:
        main_overlay()
    else:
        main_wallpaper()
