// The Blood runner destroys hidden windows. Keep placement independently of
// each HWND, and apply it while the next HWND is still invisible.
#include "window_placement.h"

#include <commctrl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windowsx.h>

typedef struct {
    LONG x, y, width, height;
    UINT dpi, maximized;
} Placement;

typedef struct {
    const wchar_t *key;
    Placement saved;
    HWND hwnd;
    bool dirty;
} WindowState;

static WindowState dashboard = {.key = L"Dashboard"};
static WindowState hud = {.key = L"HUD"};
static wchar_t layout_path[MAX_PATH];
static struct {
    bool pressed, moving;
    int button;
    POINT start, offset;
} drag;

static UINT dpi_for(HWND hwnd) {
    UINT dpi = GetDpiForWindow(hwnd);
    return dpi ? dpi : 96;
}

static void load_position(WindowState *state) {
    wchar_t value[128];
    Placement p;
    if (!GetPrivateProfileStringW(L"Windows", state->key, L"", value, ARRAYSIZE(value), layout_path)) return;
    if (swscanf_s(value, L"%ld %ld %ld %ld %u %u", &p.x, &p.y, &p.width, &p.height,
                  &p.dpi, &p.maximized) != 6) return;
    if (p.x < -1000000 || p.x > 1000000 || p.y < -1000000 || p.y > 1000000 ||
        p.width < 1 || p.width > 65536 || p.height < 1 || p.height > 65536 ||
        p.dpi < 48 || p.dpi > 960 || p.maximized > 1) return;
    state->saved = p;
}

void hq_init_placement(const uint8_t *dir, size_t len) {
    // Demo windows keep their placement only for the lifetime of the process.
    if (!len || len > INT_MAX) return;
    wchar_t base[MAX_PATH];
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)dir,
                                (int)len, base, ARRAYSIZE(base) - 1);
    if (!n || n + ARRAYSIZE(L"\\window-positions.ini") > ARRAYSIZE(layout_path)) return;
    base[n] = 0;
    if (swprintf_s(layout_path, ARRAYSIZE(layout_path), L"%ls\\window-positions.ini", base) < 0) return;
    CreateDirectoryW(base, NULL);
    load_position(&dashboard);
    load_position(&hud);
}

static void save_position(WindowState *state) {
    KillTimer(state->hwnd, (UINT_PTR)state);
    if (!state->dirty || !layout_path[0]) return;
    Placement p = state->saved;
    wchar_t value[128];
    swprintf_s(value, ARRAYSIZE(value), L"%ld %ld %ld %ld %u %u",
               p.x, p.y, p.width, p.height, p.dpi, p.maximized);
    if (WritePrivateProfileStringW(L"Windows", state->key, value, layout_path)) state->dirty = false;
}

static void remember(WindowState *state) {
    HWND hwnd = state->hwnd;
    if (IsIconic(hwnd)) return;
    Placement p = state->saved;
    p.maximized = state == &dashboard && IsZoomed(hwnd);
    if (!p.maximized) {
        RECT r;
        if (!GetWindowRect(hwnd, &r) || IsRectEmpty(&r)) return;
        p = (Placement){r.left, r.top, r.right - r.left, r.bottom - r.top, dpi_for(hwnd), 0};
    }
    if (!p.dpi || !memcmp(&state->saved, &p, sizeof(p))) return;
    state->saved = p;
    state->dirty = true;
    // Also cover keyboard moves and snapping. Do not write on every drag event.
    if (layout_path[0]) SetTimer(hwnd, (UINT_PTR)state, 350, NULL);
}

static LONG clamp(LONG value, LONG lo, LONG hi) {
    if (hi < lo || value < lo) return lo;
    return value > hi ? hi : value;
}

static void place(HWND hwnd, WindowState *state) {
    Placement p = state->saved;
    RECT r;
    if (!GetWindowRect(hwnd, &r)) return;
    RECT old = {p.x, p.y, p.x + p.width, p.y + p.height};
    HMONITOR monitor = p.dpi ? MonitorFromRect(&old, MONITOR_DEFAULTTONEAREST)
                             : MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {.cbSize = sizeof(mi)};
    if (!GetMonitorInfoW(monitor, &mi)) return;
    RECT work = mi.rcWork;
    const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
    // Let Blood handle WM_DPICHANGED on the target display before sizing.
    if (MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL) != monitor) {
        SetWindowPos(hwnd, NULL, work.left, work.top, 0, 0, flags | SWP_NOSIZE);
        if (!GetWindowRect(hwnd, &r)) return;
    }
    UINT dpi = dpi_for(hwnd);
    LONG w = r.right - r.left, h = r.bottom - r.top;
    if (p.dpi && state == &dashboard) {
        w = clamp(MulDiv(p.width, dpi, p.dpi), MulDiv(440, dpi, 96), work.right - work.left);
        h = clamp(MulDiv(p.height, dpi, p.dpi), MulDiv(680, dpi, 96), work.bottom - work.top);
    }
    if (w > work.right - work.left) w = work.right - work.left;
    if (h > work.bottom - work.top) h = work.bottom - work.top;
    LONG x = p.x, y = p.y;
    if (!p.dpi) {
        LONG gap = MulDiv(16, dpi, 96);
        x = state == &hud ? work.right - w - gap : work.left + (work.right - work.left - w) / 2;
        y = state == &hud ? work.top + gap : work.top + (work.bottom - work.top - h) / 2;
    }
    SetWindowPos(hwnd, NULL, clamp(x, work.left, work.right - w),
                 clamp(y, work.top, work.bottom - h), w, h, flags);
}

static POINT screen_point(HWND hwnd, LPARAM lp) {
    POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ClientToScreen(hwnd, &pt);
    return pt;
}

static void drag_hud(HWND hwnd, POINT pt) {
    if (!drag.moving) {
        UINT dpi = dpi_for(hwnd);
        if (labs(pt.x - drag.start.x) < GetSystemMetricsForDpi(SM_CXDRAG, dpi) &&
            labs(pt.y - drag.start.y) < GetSystemMetricsForDpi(SM_CYDRAG, dpi)) return;
        drag.moving = true;
        SetCursor(LoadCursorW(NULL, IDC_SIZEALL));
    }
    SetWindowPos(hwnd, NULL, pt.x - drag.offset.x, pt.y - drag.offset.y, 0, 0,
                 SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE);
}

static void end_drag(HWND hwnd) {
    bool moved = drag.moving;
    drag.pressed = drag.moving = false;
    KillTimer(hwnd, (UINT_PTR)&drag);
    if (GetCapture() == hwnd) ReleaseCapture();
    if (moved) {
        place(hwnd, &hud);
        save_position(&hud);
    }
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                    UINT_PTR id, DWORD_PTR data) {
    WindowState *state = (WindowState *)data;
    if (state == &hud) {
        // Defer Blood's click until release. A drag must never open the dashboard.
        if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
            RECT r;
            if (!GetWindowRect(hwnd, &r)) return 0;
            drag.start = screen_point(hwnd, lp);
            drag.offset = (POINT){drag.start.x - r.left, drag.start.y - r.top};
            drag.pressed = true;
            drag.moving = false;
            SetCapture(hwnd);
            // A non-activating panel may lose mouse messages on a fast drag outside
            // its bounds. Track the pointer only while a physical button is down.
            drag.button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
            if (GetAsyncKeyState(drag.button) < 0) SetTimer(hwnd, (UINT_PTR)&drag, 16, NULL);
            return 0;
        }
        if (msg == WM_TIMER && wp == (UINT_PTR)&drag) {
            if (!drag.pressed) return 0;
            POINT pt;
            RECT r;
            if (GetCursorPos(&pt) && GetWindowRect(hwnd, &r) && !PtInRect(&r, pt)) {
                drag_hud(hwnd, pt);
                if (GetAsyncKeyState(drag.button) >= 0) end_drag(hwnd);
            } else if (GetAsyncKeyState(drag.button) >= 0 && !(GetKeyState(VK_LBUTTON) & 0x8000)) {
                end_drag(hwnd);
            }
            return 0;
        }
        if (msg == WM_MOUSEMOVE && drag.pressed && (wp & MK_LBUTTON)) {
            drag_hud(hwnd, screen_point(hwnd, lp));
            return 0;
        }
        if (msg == WM_LBUTTONUP) {
            if (!drag.pressed) return 0;
            drag_hud(hwnd, screen_point(hwnd, lp));
            bool moved = drag.moving;
            end_drag(hwnd);
            if (moved) return 0;
            DefSubclassProc(hwnd, WM_LBUTTONDOWN, wp | MK_LBUTTON, lp);
            return DefSubclassProc(hwnd, msg, wp, lp);
        }
        if (drag.pressed && (msg == WM_CAPTURECHANGED || msg == WM_CANCELMODE || msg == WM_DESTROY))
            end_drag(hwnd);
    } else if (msg == WM_MOUSEWHEEL && !(LOWORD(wp) & (MK_CONTROL | MK_SHIFT))) {
        // Accelerate standard wheel ticks while preserving fine trackpad input.
        int delta = (short)HIWORD(wp);
        if (delta % WHEEL_DELTA == 0 && delta >= -10922 && delta <= 10922)
            wp = MAKEWPARAM(LOWORD(wp), (WORD)(delta * 3));
    }
    if (msg == WM_MOVE || msg == WM_SIZE) remember(state);
    if ((msg == WM_DISPLAYCHANGE || (msg == WM_SETTINGCHANGE && wp == SPI_SETWORKAREA)) &&
        !IsIconic(hwnd) && !IsZoomed(hwnd)) place(hwnd, state);
    if (msg == WM_TIMER && wp == (UINT_PTR)state) {
        save_position(state);
        return 0;
    }
    if (msg == WM_EXITSIZEMOVE || msg == WM_DESTROY || (msg == WM_ENDSESSION && wp))
        save_position(state);
    if (msg == WM_NCDESTROY) {
        state->hwnd = NULL;
        RemoveWindowSubclass(hwnd, window_proc, id);
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

int hq_prepare_window(HWND hwnd, int show) {
    wchar_t title[32];
    GetWindowTextW(hwnd, title, ARRAYSIZE(title));
    WindowState *state = !wcscmp(title, L"HemoQuota") ? &dashboard :
                         !wcscmp(title, L"HemoQuota HUD") ? &hud : NULL;
    if (!state || state->hwnd == hwnd) return show;
    place(hwnd, state);
    if (!SetWindowSubclass(hwnd, window_proc, 1, (DWORD_PTR)state)) return show;
    state->hwnd = hwnd;
    bool maximized = state->saved.maximized;
    remember(state);
    if (state == &dashboard) {
        HINSTANCE app = GetModuleHandleW(NULL);
        HICON large = (HICON)LoadImageW(app, MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_SHARED);
        HICON small = (HICON)LoadImageW(app, MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_SHARED);
        if (large) SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)large);
        if (small) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)small);
        if (maximized) return SW_SHOWMAXIMIZED;
    }
    return show;
}

static BOOL CALLBACK attach_window(HWND hwnd, LPARAM unused) {
    (void)unused;
    if (hwnd != dashboard.hwnd && hwnd != hud.hwnd && IsWindowVisible(hwnd) &&
        hq_prepare_window(hwnd, SW_SHOW) == SW_SHOWMAXIMIZED) ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    return TRUE;
}

void hq_attach_unmanaged_windows(LONG menu_state) {
    if (((menu_state & 2) && !dashboard.hwnd) || ((menu_state & 4) && !hud.hwnd))
        EnumThreadWindows(GetCurrentThreadId(), attach_window, 0);
}
