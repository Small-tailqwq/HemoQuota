"""Windows smoke test. Send messages only to our own process without moving the pointer."""

import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

user = c.WinDLL("user32", use_last_error=True)
user.SetProcessDpiAwarenessContext(c.c_void_p(-4))
visitor = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
user.GetWindowThreadProcessId.argtypes = (w.HWND, c.POINTER(w.DWORD))
user.GetWindowRect.argtypes = (w.HWND, c.POINTER(w.RECT))
user.SetWindowPos.argtypes = (w.HWND, w.HWND, c.c_int, c.c_int, c.c_int, c.c_int, w.UINT)
user.PostMessageW.argtypes = (w.HWND, w.UINT, w.WPARAM, w.LPARAM)
user.IsWindowVisible.argtypes = (w.HWND,)
user.IsZoomed.argtypes = (w.HWND,)
user.GetWindowTextW.argtypes = (w.HWND, w.LPWSTR, c.c_int)
user.GetClassNameW.argtypes = (w.HWND, w.LPWSTR, c.c_int)
user.MonitorFromWindow.argtypes = (w.HWND, w.DWORD)
user.MonitorFromWindow.restype = w.HANDLE
user.GetMonitorInfoW.argtypes = (w.HANDLE, c.c_void_p)


class MonitorInfo(c.Structure):
    _fields_ = [("size", w.DWORD), ("bounds", w.RECT), ("work", w.RECT), ("flags", w.DWORD)]


def work_area(hwnd):
    info = MonitorInfo(c.sizeof(MonitorInfo))
    assert user.GetMonitorInfoW(user.MonitorFromWindow(hwnd, 0), c.byref(info))
    return info.work


def find(process, name):
    found = []

    @visitor
    def visit(hwnd, _):
        pid = w.DWORD()
        user.GetWindowThreadProcessId(hwnd, c.byref(pid))
        if pid.value == process.pid:
            text = c.create_unicode_buffer(128)
            if name == "HemoQuotaTrayMsgWnd":
                user.GetClassNameW(hwnd, text, len(text))
            elif user.IsWindowVisible(hwnd):
                user.GetWindowTextW(hwnd, text, len(text))
            if text.value == name:
                found.append(hwnd)
                return False
        return True

    user.EnumWindows(visit, 0)
    return found[0] if found else None


def wait_for(fn, reason):
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        result = fn()
        if result:
            return result
        time.sleep(0.005)
    raise AssertionError(reason)


def rect(hwnd):
    r = w.RECT()
    assert user.GetWindowRect(hwnd, c.byref(r))
    return r.left, r.top, r.right - r.left, r.bottom - r.top


def post(hwnd, msg, wp=0, lp=0):
    assert user.PostMessageW(hwnd, msg, wp, lp)


def point(x, y):
    return ((y & 0xffff) << 16) | (x & 0xffff)


def run(binary, root):
    home = root / "Test 用户"
    data = home / "HemoQuota"
    data.mkdir(parents=True)
    config = {
        "codex_enabled": False, "claude_enabled": False, "antigravity_enabled": False,
        "skydive_enabled": False, "mini_hud_enabled": True,
    }
    env = dict(APPDATA=str(home), HOME=str(home), USERPROFILE=str(home),
               SYSTEMROOT=os.environ["SYSTEMROOT"], CODEX_HOME=str(home / ".codex"))
    layout = data / "window-positions.ini"
    for launch in range(4):
        if launch == 3:
            layout.write_text("[Windows]\nDashboard=-90000 50000 800 800 96 0\n"
                              "HUD=90000 -90000 312 42 96 0\n", encoding="ascii")
        config["mini_hud_enabled"] = launch != 2
        (data / "config.json").write_text(json.dumps(config), encoding="utf-8")
        args = [binary] if launch == 2 else [binary, "--view", "dashboard"]
        proc = subprocess.Popen(args, env=env, cwd=root)
        try:
            def window(name):
                return wait_for(lambda: find(proc, name), f"missing {name}, exit={proc.poll()}")

            if launch == 2:
                tray = window("HemoQuotaTrayMsgWnd")
                post(tray, 0x8041, 0x4851, 0x202)
                first = rect(window("HemoQuota"))
                print(f"launch {launch}: first visible dashboard from tray {first}")
                assert first == moved
                assert not find(proc, "HemoQuota HUD")
                continue

            main = window("HemoQuota")
            first = rect(main)
            hud = window("HemoQuota HUD")
            print(f"launch {launch}: first visible dashboard {first}, HUD {rect(hud)}")
            if launch == 3:
                for hwnd in (main, hud):
                    x, y, width, height = rect(hwnd)
                    work = work_area(hwnd)
                    assert work.left <= x <= work.right - width and work.top <= y <= work.bottom - height
                break
            if launch == 1:
                assert rect(hud) == dragged
                wait_for(lambda: user.IsZoomed(main), "maximized state not restored")
                post(main, 0x112, 0xF120)  # SC_RESTORE
                wait_for(lambda: rect(main) == moved, "normal rectangle not restored")
                post(main, 0x112, 0xF020)  # SC_MINIMIZE should not overwrite normal bounds.
                post(main, 0x10)
                wait_for(lambda: not find(proc, "HemoQuota"), "minimized window did not close")
                continue

            tray = window("HemoQuotaTrayMsgWnd")
            x, y, width, height = first
            work = work_area(main)
            assert abs(2 * x + width - work.left - work.right) <= 2
            left = work.left + (work.right - work.left - width) // 5
            assert user.SetWindowPos(main, None, left, y, width + 20, height, 0x14)
            wait_for(lambda: rect(main)[0] == left, "move failed")
            moved = rect(main)
            for _ in range(3):
                post(main, 0x10)  # WM_CLOSE
                wait_for(lambda: not find(proc, "HemoQuota"), "dashboard did not hide")
                post(tray, 0x8041, 0x4851, 0x202)  # tray click
                main = window("HemoQuota")
                observed = rect(main)
                assert observed == moved, ("first visible frame", observed, moved)
            post(main, 0x10)
            wait_for(lambda: not find(proc, "HemoQuota"), "dashboard did not hide")
            start = rect(hud)
            post(hud, 0x201, 1, point(80, 12))
            post(hud, 0x1F)  # WM_CANCELMODE
            post(hud, 0x202, 0, point(80, 12))
            # Distinguish a fast drag from a click even when there was no mouse move.
            post(hud, 0x201, 1, point(80, 12))
            post(hud, 0x202, 0, point(40, 32))
            wait_for(lambda: rect(hud) != start, "fast drag did not move the HUD")
            assert rect(hud) == (start[0] - 40, start[1] + 20, *start[2:])
            start = rect(hud)
            post(hud, 0x201, 1, point(80, 12))
            post(hud, 0x200, 1, point(10, 72))
            wait_for(lambda: rect(hud) != start, "HUD did not move")
            post(hud, 0x202, 0, point(80, 12))
            time.sleep(0.2)
            dragged = rect(hud)
            assert dragged == (start[0] - 70, start[1] + 60, *start[2:]), (dragged, start)
            assert not find(proc, "HemoQuota"), "drag activated the dashboard"
            post(hud, 0x201, 1, point(80, 12))
            post(hud, 0x200, 1, point(81, 12))  # small click jitter
            post(hud, 0x202, 0, point(81, 12))
            main = window("HemoQuota")
            assert rect(main) == moved and rect(hud) == dragged
            post(main, 0x112, 0xF030)  # SC_MAXIMIZE
            wait_for(lambda: user.IsZoomed(main), "maximize failed")
            wait_for(lambda: layout.exists() and any(
                line.startswith("Dashboard=") and line.endswith(" 1")
                for line in layout.read_text().splitlines()), "maximized layout not saved")
        finally:
            try:
                tray = find(proc, "HemoQuotaTrayMsgWnd")
                if tray:
                    post(tray, 0x10)  # Remove the test notification icon before termination.
                    wait_for(lambda: not find(proc, "HemoQuotaTrayMsgWnd"), "tray did not close")
            finally:
                if proc.poll() is None:
                    proc.terminate()
                proc.wait(timeout=5)
    print("Window placement, tray, drag and click checks passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run this test with assertions enabled")
    with tempfile.TemporaryDirectory(prefix="hq-placement-") as temp:
        run(Path(sys.argv[1]).resolve(), Path(temp))
