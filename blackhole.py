"""블랙홀 움직이는 배경화면 (초안)

- 화면 정중앙에 블랙홀이 있고, 강착원반(사건의 지평선 주변 빛 고리)이 계속 돌아갑니다.
- 기본: 배경화면 모드. 바탕화면 아이콘 뒤, 별이 박힌 우주 배경 위에 그려집니다.
  창이 화면을 덮고 있으면(최대화·전체화면) 멈춰서 CPU를 아낍니다.
- 깃허브 사건에 반응: 커밋을 푸시하면 가스가 감겨 들어 사라지고, PR 머지·릴리스면 핫스팟 플레어가 돎.
  오래 쉬면 원반이 식어서 붉고 어두워지고, 연속 작업일(스트릭)이 길수록 빨리 돎 (triggers.py, effects.py)
- --overlay 로 실행하면 예전처럼 모든 창 위에 떠 있는 시메지 모드 (클릭은 통과).
- 끄기: Ctrl + Alt + Q  (끄면 원래 배경화면으로 돌아감)
- 바탕화면 창이 다시 만들어지거나 모니터 구성이 바뀌거나 오류가 나도 스스로 다시 붙음.
  무슨 일이 있었는지는 %LOCALAPPDATA%/github_blackhole/blackhole.log 에 남음

실행: run_blackhole.bat  (또는  pythonw blackhole.py [--overlay])
효과 확인: pythonw blackhole.py --demo   (몇 초마다 가짜 커밋·머지·릴리스를 일으킴)
필요: Windows, Python 3.13, numpy (_lib 폴더에 들어 있음)
"""
import ctypes
import math
import os
import sys
import time
import traceback
from ctypes import wintypes

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "_lib"))
import numpy as np  # noqa: E402
import threading  # noqa: E402

from effects import HoleEffects  # noqa: E402
from render import CACHE_DIR, HORIZON, SPIN_A_MAX, BlackHoleRenderer, cool_dim, cool_palette, make_space_background, palette_avg  # noqa: E402
from triggers import MAX_SPIN, Triggers, weights_palette  # noqa: E402

# ---------------- 설정 ----------------
# 모양 설정(회전 속도·기울기·지평선 크기 등)은 render.py 위쪽에 있음
SIZE_RATIO = 0.8       # 화면 높이 대비 블랙홀 최대 크기 (실제 크기는 최근 7일 contribution 으로 정해짐, triggers.py)
FPS = 30
TOPMOST = True         # (오버레이 모드) True: 항상 위, False: 일반 창처럼 다른 창 뒤로 감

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
gdi32.DeleteObject.argtypes = [wintypes.HGDIOBJ]
gdi32.DeleteDC.argtypes = [wintypes.HDC]


# ---------------- 색·크기 변화 ----------------
class HoleController:
    """트리거가 정한 목표 색·크기로 블랙홀을 부드럽게 바꿔 줌
    - 색: 매 프레임 조금씩 목표 색으로 섞음
    - 크기: 새 크기의 그림 준비(무거움)를 백그라운드에서 하고, 다 되면 바꿔 끼움 (조금씩 여러 번)
    - 회전: 스트릭에 따라 속도가 바뀜. 시간 대신 '돈 양(phase)'을 쌓아서 속도가 바뀌어도 튀지 않음
    - 자전: 스트릭이 길수록 블랙홀 자체가 빨리 자전해서 그림자가 한쪽으로 납작해짐 (크기처럼 새 그림을 준비해 바꿈)
    - 열기: 오래 쉬면 식음. 바뀔 때 무거운 계산을 피하려고 0.02 단위로만 바꿈 (heat_q)"""

    STEP = 0.03   # 한 번에 바꾸는 크기
    KERR_STEP = 0.05   # 한 번에 바꾸는 자전 빠르기

    def __init__(self, size, triggers):
        self.size = size
        self.triggers = triggers
        self.weights = np.array(triggers.target_weights, np.float32)   # 언어별 비중 (서서히 바뀜)
        self.renderer = BlackHoleRenderer(size, triggers.target_scale, spin=self.target_kerr)
        self.version = 0          # 그림이 바뀔 때마다 1씩 (배경화면 모드에서 영역 다시 칠할 때 씀)
        self._next = None
        self._building = False
        self.phase = 0.0          # 지금까지 돈 양 (초 단위, 기본 속도 기준)
        self.spin = triggers.target_spin
        self.heat = triggers.target_heat
        self.heat_q = round(self.heat * 50) / 50

    def update(self, dt):
        target = np.array(self.triggers.target_weights, np.float32)
        self.weights += (target - self.weights) * (1 - math.exp(-dt / 1.5))
        if np.abs(target - self.weights).max() < 1e-3:
            self.weights[:] = target
        self.spin += (self.triggers.target_spin - self.spin) * (1 - math.exp(-dt / 3.0))
        self.phase += dt * self.spin
        self.heat += (self.triggers.target_heat - self.heat) * (1 - math.exp(-dt / 4.0))
        self.heat_q = round(self.heat * 50) / 50

        if self._next is not None:
            self.renderer, self._next = self._next, None
            self.version += 1
        elif not self._building:
            diff = self.triggers.target_scale - self.renderer.scale
            dk = self.target_kerr - self.renderer.spin
            if abs(diff) > 0.005 or abs(dk) > 0.01:
                # 조금씩 바꾸되, 차이가 크면 (처음 켤 때 등) 서너 번 만에 닿게 한 번에 더 많이 바꿈
                st, kst = max(self.STEP, abs(diff) / 3), max(self.KERR_STEP, abs(dk) / 3)
                scale = self.renderer.scale + max(-st, min(st, diff))
                kerr = self.renderer.spin + max(-kst, min(kst, dk))
                self._building = True
                threading.Thread(target=self._build, args=(scale, kerr), daemon=True).start()

    @property
    def target_kerr(self):
        """스트릭에 따른 블랙홀 자전 빠르기 (0 ~ SPIN_A_MAX)"""
        k = (self.triggers.target_spin - 1.0) / max(MAX_SPIN - 1.0, 1e-6)
        return round(SPIN_A_MAX * min(max(k, 0.0), 1.0), 3)

    def _build(self, scale, kerr):
        try:
            self._next = BlackHoleRenderer(self.size, scale, spin=kerr)
        finally:
            self._building = False

    def compute(self, t, dyn_only=False):
        return self.renderer.compute(t, self.palette, dyn_only)

    def compute_static(self):
        return self.renderer.compute_static(self.palette)

    def frame(self, t):
        return self.renderer.frame(t, self.palette)

    @property
    def palette(self):
        return cool_palette(weights_palette(self.weights), self.heat_q)   # 식을수록 붉은빛으로

    @property
    def dim(self):
        """밝기 배율 (식을수록 어두워짐)"""
        return cool_dim(self.heat_q)

    @property
    def tint(self):
        """섞은 한 가지 색 (배경 은은한 빛에 씀)"""
        return np.array(palette_avg(self.palette), np.float32)


def parse_overrides():
    """테스트용: 트리거 값을 직접 지정
    --lang Kotlin (또는 Python:3,Kotlin:1)  /  --contrib 40  /  --streak 10 (연속 작업일)
    --idle 120 (마지막 활동 뒤 지난 시간)  /  --today 8 (오늘 contribution)  /  --demo (몇 초마다 가짜 사건)"""
    a = sys.argv
    val = lambda k, f: f(a[a.index(k) + 1]) if k in a else None
    return Triggers(val("--lang", str), val("--contrib", int), demo="--demo" in a,
                    streak_override=val("--streak", int), idle_override=val("--idle", float),
                    today_override=val("--today", int)).start()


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
        img = hole.frame(hole.phase)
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


class MONITORINFO(ctypes.Structure):
    _fields_ = [("cbSize", wintypes.DWORD), ("rcMonitor", wintypes.RECT), ("rcWork", wintypes.RECT),
                ("dwFlags", wintypes.DWORD)]


MONITORENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HMONITOR, wintypes.HDC,
                                     ctypes.POINTER(wintypes.RECT), wintypes.LPARAM)
user32.EnumDisplayMonitors.argtypes = [wintypes.HDC, ctypes.POINTER(wintypes.RECT), MONITORENUMPROC, wintypes.LPARAM]
user32.GetMonitorInfoW.argtypes = [wintypes.HMONITOR, ctypes.POINTER(MONITORINFO)]


def list_monitors():
    """연결된 모니터들의 화면 좌표 (left, top, right, bottom). 주 모니터가 맨 앞"""
    mons = []

    def cb(hmon, hdc, rect, lp):
        mi = MONITORINFO()
        mi.cbSize = ctypes.sizeof(MONITORINFO)
        user32.GetMonitorInfoW(hmon, ctypes.byref(mi))
        r = mi.rcMonitor
        mons.append(((r.left, r.top, r.right, r.bottom), bool(mi.dwFlags & 1)))
        return True

    user32.EnumDisplayMonitors(None, None, MONITORENUMPROC(cb), 0)
    mons.sort(key=lambda m: not m[1])
    return [m[0] for m in mons]


def covered_monitors(monitors):
    """앞에 있는 창이 가리고 있는 모니터 번호들 (최대화/전체화면)"""
    fg = user32.GetForegroundWindow()
    if not fg:
        return set()
    buf = ctypes.create_unicode_buffer(64)
    user32.GetClassNameW(fg, buf, 64)
    if buf.value in ("Progman", "WorkerW", "Shell_TrayWnd", "Shell_SecondaryTrayWnd"):
        return set()
    rc = wintypes.RECT()
    user32.GetWindowRect(fg, ctypes.byref(rc))
    zoomed = user32.IsZoomed(fg)
    cx, cy = (rc.left + rc.right) // 2, (rc.top + rc.bottom) // 2
    out = set()
    for i, (l, t, r, b) in enumerate(monitors):
        if zoomed and l <= cx < r and t <= cy < b:
            out.add(i)
        elif rc.left <= l and rc.top <= t and rc.right >= r and rc.bottom >= b:
            out.add(i)
    return out


def refresh_wallpaper():
    """원래 배경화면 다시 그리기"""
    buf = ctypes.create_unicode_buffer(520)
    user32.SystemParametersInfoW(SPI_GETDESKWALLPAPER, 520, buf, 0)
    user32.SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, buf, 0)


class MonitorHole:
    """모니터 하나의 블랙홀: 그 모니터 중앙에 모니터 높이에 맞는 크기로 그림"""

    def __init__(self, rect, origin, triggers, canvas, W, H):
        l, t, r, b = rect
        vx, vy = origin
        self.rect = rect
        self.cx, self.cy = l - vx + (r - l) // 2, t - vy + (b - t) // 2   # 그림판(WorkerW) 좌표
        self.size = int((b - t) * SIZE_RATIO) // 2 * 2
        size = self.size
        x0, y0 = self.cx - size // 2, self.cy - size // 2
        self.ys = slice(max(y0, 0), min(y0 + size, H))
        self.xs = slice(max(x0, 0), min(x0 + size, W))
        self.ry = slice(self.ys.start - y0, self.ys.stop - y0)
        self.rx = slice(self.xs.start - x0, self.xs.stop - x0)
        self.canvas = canvas
        self.hole = HoleController(size, triggers)
        self.region = np.zeros((size * size, 3), np.uint8)      # 블랙홀 영역 (배경 + 블랙홀)
        self.region_view = self.region.reshape(size, size, 3)[self.ry, self.rx]
        self.region_bg = np.zeros((size, size, 3), np.float32)
        self.region_bg_raw = None        # 별빛 휘기 전 배경 (그림이 바뀌면 새 그림의 휘기로 다시 계산)
        self.region_bg_u8 = None
        self.act = self.hole.renderer.act
        self.act_bg = None
        self.version = self.hole.version
        self.last = time.perf_counter()
        self.fx = HoleEffects(size)        # 깃허브 사건 효과 (감겨 드는 가스·핫스팟 플레어)
        self.dim = self.hole.dim

    @property
    def hole_r(self):
        return self.size / 2 * HORIZON

    def update(self, now):
        """색·크기를 목표 쪽으로 움직이고, 크기가 바뀌었으면 칠할 픽셀 목록도 새 크기로 바꿈"""
        self.hole.update(now - self.last)
        self.last = now
        if self.hole.version != self.version:
            self.version = self.hole.version
            self.act = self.hole.renderer.act
            if self.region_bg_raw is not None:   # 새 그림의 별빛 휘기로 배경을 다시 만들고 칠하고 시작
                self._lens_background()

    def set_background(self, bg):
        """배경(색이 바뀌면 새로 칠한 것)에서 블랙홀 영역 배경을 가져옴"""
        raw = np.zeros_like(self.region_bg)
        raw[self.ry, self.rx] = bg[self.ys, self.xs]
        self.region_bg_raw = raw
        self._lens_background()

    def _lens_background(self):
        """블랙홀 근처 배경 별빛을 휘게 한 뒤 영역을 다시 칠함 (배경·크기·자전이 바뀔 때만)"""
        self.region_bg = self.hole.renderer.lens(self.region_bg_raw)
        self.region_bg_u8 = (self.region_bg.reshape(-1, 3) * 255).astype(np.uint8)
        self.region[:] = self.region_bg_u8
        self.act_bg = self.region_bg.reshape(-1, 3)[self.act]
        self.paint_static()

    def paint_static(self):
        """번지는 빛만 있는 고정 픽셀을 칠함 (색·크기·배경이 바뀔 때만)"""
        n = self.hole.renderer.n_dyn
        self.dim = self.hole.dim
        B, G, R, a = self.hole.compute_static()
        px = np.stack([B, G, R], axis=1) * self.dim + (1 - a)[:, None] * self.act_bg[n:]
        self.region[self.act[n:]] = (px * 255).astype(np.uint8)

    def draw(self, now, hwnd, mem_dc):
        self.update(now)
        B, G, R, a = self.hole.compute(self.hole.phase, dyn_only=True)
        n = self.hole.renderer.n_dyn
        px = np.stack([B, G, R], axis=1) * self.dim + (1 - a)[:, None] * self.act_bg[:n]
        self.region[self.act[:n]] = (px * 255).astype(np.uint8)
        self.canvas[self.ys, self.xs, :3] = self.region_view
        self._draw_fx(now)
        hdc = user32.GetDC(hwnd)
        gdi32.BitBlt(hdc, self.xs.start, self.ys.start, self.xs.stop - self.xs.start, self.ys.stop - self.ys.start,
                     mem_dc, self.xs.start, self.ys.start, SRCCOPY)
        user32.ReleaseDC(hwnd, hdc)

    def _draw_fx(self, now):
        """사건 효과의 빛을 블랙홀 그림 위에 더함 (그림은 매 프레임 새로 복사되니 지난 효과는 저절로 지워짐)"""
        add = self.fx.render(now, self.hole.renderer.scale, self.hole.tint * self.dim)
        if add is None:
            return
        y0, x0, arr = add
        h, w = arr.shape[:2]
        # 그림(size×size) 좌표 → 화면에 보이는 부분(ry, rx)만
        sy0, sy1 = max(y0, self.ry.start), min(y0 + h, self.ry.stop)
        sx0, sx1 = max(x0, self.rx.start), min(x0 + w, self.rx.stop)
        if sy0 >= sy1 or sx0 >= sx1:
            return
        src = arr[sy0 - y0:sy1 - y0, sx0 - x0:sx1 - x0, ::-1]   # RGB → BGR
        cy0, cx0 = self.ys.start + sy0 - self.ry.start, self.xs.start + sx0 - self.rx.start
        dst = self.canvas[cy0:cy0 + (sy1 - sy0), cx0:cx0 + (sx1 - sx0), :3]
        dst[:] = np.minimum(dst + np.minimum(src * 255, 255).astype(np.uint16), 255).astype(np.uint8)


LOG_FILE = os.path.join(CACHE_DIR, "blackhole.log")
LOG_MAX = 256 * 1024     # 이보다 커지면 blackhole.log.old 로 넘기고 새로 씀
CRASH_LIMIT = 5          # 10분 안에 이만큼 오류로 멈추면 포기 (계속 죽으면서 CPU 쓰지 않게)


def log(text):
    """pythonw 는 오류를 어디에도 안 보여 주니까, 오류·복구 기록을 파일로 남김"""
    try:
        os.makedirs(CACHE_DIR, exist_ok=True)
        if os.path.exists(LOG_FILE) and os.path.getsize(LOG_FILE) > LOG_MAX:
            os.replace(LOG_FILE, LOG_FILE + ".old")
        with open(LOG_FILE, "a", encoding="utf-8") as f:
            f.write(f"{time.strftime('%Y-%m-%d %H:%M:%S')}  {text.rstrip()}\n")
    except OSError:
        pass


def _log_thread_error(args):
    log(f"백그라운드 작업 오류 ({args.thread.name if args.thread else '?'})\n"
        + "".join(traceback.format_exception(args.exc_type, args.exc_value, args.exc_traceback)))


threading.excepthook = _log_thread_error
user32.UnregisterClassW.argtypes = [wintypes.LPCWSTR, wintypes.HINSTANCE]


def wait_wallpaper_host(timeout):
    """바탕화면 아이콘 뒤 창이 생길 때까지 기다림 (부팅 직후·탐색기 재시작 중엔 잠깐 없음)"""
    end = time.monotonic() + timeout
    while True:
        host = find_wallpaper_host()
        if host or time.monotonic() > end:
            return host
        time.sleep(2)


def main_wallpaper():
    triggers = parse_overrides()
    log("시작")
    crashes, first = [], True
    while True:
        host = wait_wallpaper_host(60 if first else 600)
        if not host:
            if first:
                user32.MessageBoxW(None, "바탕화면 뒤 창(WorkerW)을 찾지 못했어요.\n--overlay 모드로 실행해 보세요.",
                                   "블랙홀", 0x10)
            log("바탕화면 뒤 창을 찾지 못해서 끝냄")
            break
        try:
            reason = wallpaper_session(host, triggers)
        except Exception:  # noqa: BLE001  오류가 나도 꺼지지 말고 다시 시작
            log("오류로 멈춤, 5초 뒤 다시 시작\n" + traceback.format_exc())
            now = time.monotonic()
            crashes = [t for t in crashes if now - t < 600] + [now]
            if len(crashes) >= CRASH_LIMIT:
                log(f"10분 안에 {CRASH_LIMIT}번 멈춰서 끝냄")
                break
            first = False
            time.sleep(5)
            continue
        if reason == "quit":
            log("Ctrl+Alt+Q 로 끔")
            break
        log(f"{reason} → 다시 붙임")
        first = False
        time.sleep(2)
    refresh_wallpaper()


def wallpaper_session(host, triggers):
    """바탕화면 뒤 창 하나에 붙어서 그림. 끝난 이유를 돌려줌 ("quit" 이면 사용자가 끈 것)"""
    rc = wintypes.RECT()
    user32.GetClientRect(host, ctypes.byref(rc))
    W, H = rc.right - rc.left, rc.bottom - rc.top
    # WorkerW 는 모든 모니터를 덮으므로, 화면 좌표를 가상 화면 원점 기준으로 바꿔서 씀
    origin = (user32.GetSystemMetrics(76), user32.GetSystemMetrics(77))
    monitors = list_monitors()

    # 화면 전체 크기 그림판 (DIB) 하나에 배경 + 블랙홀들을 그려 두고, 창에 복사
    screen_dc = user32.GetDC(None)
    mem_dc = gdi32.CreateCompatibleDC(screen_dc)
    user32.ReleaseDC(None, screen_dc)
    bmi = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), W, -H, 1, 32, 0, 0, 0, 0, 0, 0)
    bits = ctypes.c_void_p()
    hbmp = gdi32.CreateDIBSection(mem_dc, ctypes.byref(bmi), 0, ctypes.byref(bits), None, 0)
    gdi32.SelectObject(mem_dc, hbmp)
    canvas = np.ctypeslib.as_array((ctypes.c_ubyte * (W * H * 4)).from_address(bits.value)).reshape(H, W, 4)
    canvas[..., 3] = 255
    hwnd = None
    try:
        holes = [MonitorHole(m, origin, triggers, canvas, W, H) for m in monitors]   # 모니터마다 블랙홀 하나
        main = holes[0]
        bg_static, glow = make_space_background(W, H, main.cx, main.cy, main.hole_r,
                                                [(h.cx, h.cy, h.hole_r) for h in holes[1:]])
        bg_weights = bg_heat = None

        def paint_background():
            """우주 배경 + 언어 색 빛을 화면 전체에 다시 칠함 (색·열기가 바뀔 때만, 무거움)"""
            nonlocal bg_weights, bg_heat
            bg_weights = main.hole.weights.copy()
            bg_heat = main.hole.heat_q
            bgr = np.array(main.hole.tint, np.float32)[::-1]
            bg = bg_static + glow[..., None] * bgr
            np.clip(bg, 0, 1, out=bg)
            canvas[..., :3] = (bg * 255).astype(np.uint8)
            for h in holes:
                h.set_background(bg)
                h.canvas[h.ys, h.xs, :3] = h.region_view

        paint_background()
        last_bg = time.perf_counter()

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
        frame_dt = 1.0 / FPS
        covered, last_check, last_layout = set(), 0.0, time.perf_counter()
        running = True
        while True:
            start = time.perf_counter()
            while user32.PeekMessageW(ctypes.byref(msg), None, 0, 0, PM_REMOVE):
                if msg.message in (WM_HOTKEY, WM_QUIT):
                    running = False
                user32.TranslateMessage(ctypes.byref(msg))
                user32.DispatchMessageW(ctypes.byref(msg))
            if not running:
                return "quit"
            if not user32.IsWindow(hwnd):
                return "바탕화면 창이 사라짐 (탐색기 재시작·업데이트 등)"
            if start - last_layout > 2.0:                # 모니터를 꽂거나 빼거나 해상도를 바꾸면 처음부터 다시 붙음
                last_layout = start
                if list_monitors() != monitors:
                    return "모니터 구성이 바뀜"
                user32.GetClientRect(host, ctypes.byref(rc))
                if (rc.right - rc.left, rc.bottom - rc.top) != (W, H):
                    return "바탕화면 크기가 바뀜"

            if start - last_check > 0.5:
                last_check = start
                covered = covered_monitors(monitors)     # 창에 가려진 모니터는 그리기를 멈춤
            for kind, n in triggers.pop_events():        # 깃허브 사건 → 모든 모니터의 블랙홀에 효과
                for h in holes:
                    h.fx.trigger(kind, n, start)
            for h in holes:                              # 오늘 contribution 수만큼 천천히 감겨 드는 빛
                h.fx.set_ambient(triggers.today_contrib, start)

            visible = [h for i, h in enumerate(holes) if i not in covered]
            if visible:
                # 언어 색·열기가 바뀌는 중이면 배경 빛도 따라 바꿈 (0.4초에 한 번만)
                changed = np.abs(main.hole.weights - bg_weights).max() > 0.01 or main.hole.heat_q != bg_heat
                if changed and start - last_bg > 0.4:
                    last_bg = start
                    paint_background()
                    user32.InvalidateRect(hwnd, None, False)
                for h in holes:
                    if h in visible:
                        h.draw(start, hwnd, mem_dc)
                    else:
                        h.update(start)   # 가려진 모니터도 색·크기는 같이 따라가게
                wait = frame_dt
            else:
                wait = 0.25
                for h in holes:
                    h.last = start

            left = wait - (time.perf_counter() - start)
            if left > 0:
                time.sleep(left)
    finally:
        user32.UnregisterHotKey(None, 1)
        if hwnd and user32.IsWindow(hwnd):
            user32.DestroyWindow(hwnd)
        user32.UnregisterClassW("BlackHoleWallpaper", None)
        gdi32.DeleteObject(hbmp)
        gdi32.DeleteDC(mem_dc)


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
