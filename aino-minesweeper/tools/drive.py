"""启动 aino 扫雷、注入真实窗口消息并保存交互截图。

仅用于本项目的实窗验收：
  python tools/drive.py --out screenshots
"""

import argparse
import ctypes
import os
import subprocess
import sys
import time
from ctypes import wintypes
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
AINO_TOOLS = ROOT.parent / "aino-v0.5.4" / "tools"
sys.path.insert(0, str(AINO_TOOLS))
import verify_render as vr  # noqa: E402

user32 = ctypes.WinDLL("user32", use_last_error=True)
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
user32.PostMessageW.restype = wintypes.BOOL
user32.SetForegroundWindow.argtypes = [wintypes.HWND]
user32.SetForegroundWindow.restype = wintypes.BOOL
user32.ClientToScreen.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.POINT)]

WM_MOUSEMOVE = 0x0200
WM_LBUTTONDOWN = 0x0201
WM_LBUTTONUP = 0x0202
WM_RBUTTONDOWN = 0x0204
WM_RBUTTONUP = 0x0205
WM_MOUSEWHEEL = 0x020A
WM_KEYDOWN = 0x0100
WM_KEYUP = 0x0101
MK_LBUTTON = 0x0001
MK_RBUTTON = 0x0002
VK_CONTROL = 0x11


def save_shot(hwnd, path):
    raw, w, h, ox, oy, cw, ch, ok = vr.grab_raw(hwnd)
    Image.frombuffer("RGB", (w, h), raw, "raw", "BGRX", 0, 1).save(path)
    print(f"  screenshot -> {path}  ({w}x{h}, PrintWindow={ok})")


def lparam(x, y):
    return wintypes.LPARAM(((int(y) & 0xFFFF) << 16) | (int(x) & 0xFFFF))


def send(hwnd, msg, wparam=0, x=0, y=0, scale=1.0):
    user32.PostMessageW(hwnd, msg, wintypes.WPARAM(wparam),
                        lparam(round(x * scale), round(y * scale)))


def move(hwnd, x, y, scale, buttons=0):
    send(hwnd, WM_MOUSEMOVE, buttons, x, y, scale)


def key(hwnd, vk, down):
    send(hwnd, WM_KEYDOWN if down else WM_KEYUP, vk, 0, 0, 1.0)


def wheel(hwnd, x, y, scale, notches):
    pt = wintypes.POINT(round(x * scale), round(y * scale))
    user32.ClientToScreen(hwnd, ctypes.byref(pt))
    delta = int(notches * 120)
    wparam = (delta & 0xFFFF) << 16
    lp = ((pt.y & 0xFFFF) << 16) | (pt.x & 0xFFFF)
    user32.PostMessageW(hwnd, WM_MOUSEWHEEL, wintypes.WPARAM(wparam), wintypes.LPARAM(lp))


def click(hwnd, x, y, scale, right=False, hold=0.12):
    move(hwnd, x, y, scale)
    time.sleep(0.04)
    send(hwnd, WM_RBUTTONDOWN if right else WM_LBUTTONDOWN,
         MK_RBUTTON if right else MK_LBUTTON, x, y, scale)
    time.sleep(hold)
    send(hwnd, WM_RBUTTONUP if right else WM_LBUTTONUP, 0, x, y, scale)
    time.sleep(0.12)


def drag(hwnd, points, scale, right=False, step_delay=0.025):
    down = WM_RBUTTONDOWN if right else WM_LBUTTONDOWN
    up = WM_RBUTTONUP if right else WM_LBUTTONUP
    button = MK_RBUTTON if right else MK_LBUTTON
    x0, y0 = points[0]
    move(hwnd, x0, y0, scale)
    time.sleep(0.04)
    send(hwnd, down, button, x0, y0, scale)
    time.sleep(0.08)
    for x, y in points[1:]:
        move(hwnd, x, y, scale, button)
        time.sleep(step_delay)
    time.sleep(0.10)
    x1, y1 = points[-1]
    send(hwnd, up, 0, x1, y1, scale)
    time.sleep(0.15)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=str(ROOT / "build" / "Release" / "aino_minesweeper.exe"))
    ap.add_argument("--out", default=str(ROOT / "screenshots"))
    ap.add_argument("--logical", type=float, default=1180.0)
    args = ap.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)

    proc = subprocess.Popen([args.exe])
    try:
        hwnd = vr.find_window_by_pid(proc.pid, 10.0)
        if not hwnd:
            raise SystemExit("window not found")
        time.sleep(1.0)
        user32.SetForegroundWindow(hwnd)
        raw, w, h, ox, oy, cw, ch, ok = vr.grab_raw(hwnd)
        scale = cw / args.logical
        print(f"hwnd={hwnd} client={cw}x{ch} scale={scale:.3f}")

        # 布局常量：视口 x=260..1152、y=148..734（1180x780 逻辑窗口）。
        viewport_center = (706.0, 441.0)
        board_left, board_top = 469.5, 199.0
        cell = 52.7
        cell_center = lambda r, c: (board_left + (c + 0.5) * cell,
                                    board_top + (r + 0.5) * cell)

        save_shot(hwnd, out / "01-ready.png")

        # 按下左键但不抬起：验证“按下即翻开”。
        move(hwnd, *viewport_center, scale)
        time.sleep(0.08)
        send(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, *viewport_center, scale)
        time.sleep(0.35)
        save_shot(hwnd, out / "02-pressed-left.png")
        send(hwnd, WM_LBUTTONUP, 0, *viewport_center, scale)
        time.sleep(0.25)
        save_shot(hwnd, out / "03-after-first-click.png")

        # 右键按下但不抬起：验证“按下即标记”，并且没有问号态。
        flag_cell = cell_center(0, 8)
        move(hwnd, *flag_cell, scale)
        time.sleep(0.08)
        send(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, *flag_cell, scale)
        time.sleep(0.30)
        save_shot(hwnd, out / "04-pressed-right-flag.png")
        send(hwnd, WM_RBUTTONUP, 0, *flag_cell, scale)
        time.sleep(0.20)

        # 右键拖动：连续标记一整排。
        drag(hwnd, [cell_center(0, 0), cell_center(0, 1), cell_center(0, 2),
                    cell_center(0, 3), cell_center(0, 4)], scale, right=True)
        save_shot(hwnd, out / "05-right-drag-flags.png")

        # 左键拖动：连续翻开经过的格子（若踩雷也是正确行为）。
        drag(hwnd, [cell_center(8, 0), cell_center(8, 1), cell_center(8, 2),
                    cell_center(8, 3), cell_center(8, 4), cell_center(8, 5)],
             scale, right=False)
        save_shot(hwnd, out / "06-left-drag.png")

        # Ctrl + 滚轮：放大。
        key(hwnd, VK_CONTROL, True)
        time.sleep(0.10)
        move(hwnd, *viewport_center, scale)
        time.sleep(0.05)
        wheel(hwnd, *viewport_center, scale, 2)
        time.sleep(0.30)
        wheel(hwnd, *viewport_center, scale, 1)
        time.sleep(0.35)
        key(hwnd, VK_CONTROL, False)
        time.sleep(0.25)
        save_shot(hwnd, out / "07-ctrl-wheel-zoom.png")

        # Ctrl + 左键拖动：平移地图。
        key(hwnd, VK_CONTROL, True)
        time.sleep(0.08)
        drag(hwnd, [viewport_center, (viewport_center[0] + 70, viewport_center[1] + 40),
                    (viewport_center[0] + 140, viewport_center[1] + 80)],
             scale, right=False)
        key(hwnd, VK_CONTROL, False)
        time.sleep(0.25)
        save_shot(hwnd, out / "08-ctrl-drag-pan.png")

        # 点击“适应窗口”恢复，便于最终演示图。
        click(hwnd, 1088.0, 43.0, scale)
        time.sleep(0.5)
        save_shot(hwnd, out / "09-fit-window.png")

        print("interaction drive complete")
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()


if __name__ == "__main__":
    main()
