/* MonPeek (monpeek.exe): a live, aspect-ratio-locked preview of any monitor
 * in an ordinary window, with click-through remote pointer control.
 *
 * The client area shows one monitor, letterboxed to its aspect ratio, with the
 * pointer drawn as a crosshair (red; green, blue or yellow while the left,
 * right or middle button is down). A click on the preview follows one rule:
 * when this window is on the monitor shown nothing happens, else the pointer
 * goes to the same place on that monitor and the click lands there. A
 * right-click on the title bar (or Shift+F10) opens a menu that picks the
 * monitor, turns Always on Top on or off, and exits; the title says so.
 * The restored window keeps the monitor's shape however it is sized;
 * maximized, it fills the screen, letterboxed.
 *
 * Settings (chosen monitor, window placement, maximized state, Always on Top)
 * are kept in %USERPROFILE%\.monpeek\monpeek.ini (beside the exe if
 * USERPROFILE is unavailable). */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 /* GetDpiForWindow: Windows 10 1607 and later */
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif

#include <windows.h>
#include <windowsx.h>
#include <wchar.h>

#include "monpeek_calc.h"

#define MP_CLASS L"monpeek_main_class"
#define MP_TITLE L"MonPeek"
#define MP_HINT L"(right-click title bar for menu)"
#define MP_MAX_MONITORS 16
#define MP_TIMER_REFRESH 1
#define MP_CMD_EXIT 0x10
#define MP_CMD_TOPMOST 0x11
#define MP_MIN_CW 160 /* smallest client size, before the monitor's shape */
#define MP_MIN_CH 90
#define MP_CMD_MONITOR 0x100 /* + monitor index */
#define MP_COUNT(a) (sizeof(a) / sizeof((a)[0]))

typedef struct {
    HMONITOR handle;
    RECT rc;
    BOOL primary;
    WCHAR device[CCHDEVICENAME]; /* GDI name, \\.\DISPLAYn: what the setting is keyed on */
    WCHAR label[64];             /* the monitor's own name, when Windows knows it */
} MpMonitor;

static MpMonitor s_monitors[MP_MAX_MONITORS];
static int s_monitor_count = 0;
static int s_selected = -1;
static WCHAR s_selected_device[CCHDEVICENAME];
static WCHAR s_ini_path[MAX_PATH];
static int s_preview_tick = 0;
static HDC s_buffer_dc = NULL;
static HBITMAP s_buffer_bmp = NULL;
static HBITMAP s_buffer_old = NULL;
static int s_buffer_w = 0;
static int s_buffer_h = 0;

/* ---- monitors ------------------------------------------------------------ */

/* The friendly name ("DELL U2720Q") of the monitor behind a GDI device name,
 * through DisplayConfig. Left empty when Windows does not say. */
static void mp_friendly_name(const WCHAR *device, WCHAR *out, size_t out_count)
{
    UINT32 path_count = 0, mode_count = 0;
    out[0] = L'\0';
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS ||
        path_count == 0)
        return;
    HANDLE heap = GetProcessHeap();
    DISPLAYCONFIG_PATH_INFO *paths =
        (DISPLAYCONFIG_PATH_INFO *)HeapAlloc(heap, HEAP_ZERO_MEMORY, path_count * sizeof(*paths));
    DISPLAYCONFIG_MODE_INFO *modes =
        (DISPLAYCONFIG_MODE_INFO *)HeapAlloc(heap, HEAP_ZERO_MEMORY, (mode_count ? mode_count : 1) * sizeof(*modes));
    if (paths && modes &&
        QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths, &mode_count, modes, NULL) == ERROR_SUCCESS) {
        for (UINT32 i = 0; i < path_count; ++i) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src;
            ZeroMemory(&src, sizeof(src));
            src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            src.header.size = sizeof(src);
            src.header.adapterId = paths[i].sourceInfo.adapterId;
            src.header.id = paths[i].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS || lstrcmpiW(src.viewGdiDeviceName, device))
                continue;
            DISPLAYCONFIG_TARGET_DEVICE_NAME tgt;
            ZeroMemory(&tgt, sizeof(tgt));
            tgt.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
            tgt.header.size = sizeof(tgt);
            tgt.header.adapterId = paths[i].targetInfo.adapterId;
            tgt.header.id = paths[i].targetInfo.id;
            if (DisplayConfigGetDeviceInfo(&tgt.header) == ERROR_SUCCESS && tgt.monitorFriendlyDeviceName[0]) {
                lstrcpynW(out, tgt.monitorFriendlyDeviceName, (int)out_count);
                break;
            }
        }
    }
    if (paths)
        HeapFree(heap, 0, paths);
    if (modes)
        HeapFree(heap, 0, modes);
}

static BOOL CALLBACK mp_enum_proc(HMONITOR mon, HDC dc, LPRECT rc, LPARAM data)
{
    (void)dc;
    (void)rc;
    (void)data;
    if (s_monitor_count >= MP_MAX_MONITORS)
        return FALSE;
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, (MONITORINFO *)&mi))
        return TRUE;
    MpMonitor *m = &s_monitors[s_monitor_count++];
    m->handle = mon;
    m->rc = mi.rcMonitor;
    m->primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    lstrcpynW(m->device, mi.szDevice, (int)MP_COUNT(m->device));
    mp_friendly_name(m->device, m->label, MP_COUNT(m->label));
    return TRUE;
}

/* Enumerate again and find the chosen monitor by its device name, so a monitor
 * that comes, goes or is reordered keeps the choice. When it is gone, or none
 * was chosen yet, the first monitor that is not this window's own is shown,
 * since watching the monitor the window is on is the case with nothing to do. */
static void mp_refresh_monitors(HWND hwnd)
{
    s_monitor_count = 0;
    EnumDisplayMonitors(NULL, NULL, mp_enum_proc, 0);
    s_selected = -1;
    if (s_selected_device[0]) {
        for (int i = 0; i < s_monitor_count; ++i) {
            if (!lstrcmpiW(s_monitors[i].device, s_selected_device)) {
                s_selected = i;
                break;
            }
        }
    }
    if (s_selected < 0 && s_monitor_count > 0) {
        HMONITOR own = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
                            : MonitorFromPoint((POINT){0, 0}, MONITOR_DEFAULTTOPRIMARY);
        s_selected = 0;
        for (int i = 0; i < s_monitor_count; ++i) {
            if (s_monitors[i].handle != own) {
                s_selected = i;
                break;
            }
        }
        /* Held for this run only (not written): a later refresh, after the
         * window has moved, keeps showing the same monitor. */
        lstrcpynW(s_selected_device, s_monitors[s_selected].device, (int)MP_COUNT(s_selected_device));
    }
}

/* The monitor's own name; without one, its device name less the "\\.\" prefix. */
static const WCHAR *mp_monitor_name(int idx)
{
    if (s_monitors[idx].label[0])
        return s_monitors[idx].label;
    const WCHAR *d = s_monitors[idx].device;
    return wcsncmp(d, L"\\\\.\\", 4) == 0 ? d + 4 : d;
}

static void mp_update_title(HWND hwnd)
{
    WCHAR title[160];
    if (s_selected >= 0)
        wsprintfW(title, L"%s - %d. %s %s", MP_TITLE, s_selected + 1, mp_monitor_name(s_selected), MP_HINT);
    else
        wsprintfW(title, L"%s %s", MP_TITLE, MP_HINT);
    SetWindowTextW(hwnd, title);
}

/* ---- the monitor's shape ------------------------------------------------- */

/* Width and height the frame (caption and borders) adds to the client area, at
 * the window's own scale. */
static void mp_frame_size(HWND hwnd, long *fw, long *fh)
{
    RECT r = {0, 0, 0, 0};
    AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE), FALSE,
                             (DWORD)GetWindowLongPtrW(hwnd, GWL_EXSTYLE), GetDpiForWindow(hwnd));
    *fw = r.right - r.left;
    *fh = r.bottom - r.top;
}

/* A window size brought to the shown monitor's shape: the client area is what
 * keeps the shape, the frame is added on top. Returns FALSE when no monitor is
 * shown. */
static BOOL mp_shape(HWND hwnd, int lead, long *cx, long *cy)
{
    if (s_selected < 0)
        return FALSE;
    const RECT *m = &s_monitors[s_selected].rc;
    long fw, fh;
    mp_frame_size(hwnd, &fw, &fh);
    long cw = *cx - fw, ch = *cy - fh;
    mp_keep_ratio(m->right - m->left, m->bottom - m->top, lead, MP_MIN_CW, MP_MIN_CH, &cw, &ch);
    *cx = cw + fw;
    *cy = ch + fh;
    return TRUE;
}

/* After another monitor is picked: the restored window keeps its width and
 * takes the new shape. A maximized one takes it when it is restored. */
static void mp_apply_shape(HWND hwnd)
{
    if (IsZoomed(hwnd) || IsIconic(hwnd))
        return;
    RECT r;
    GetWindowRect(hwnd, &r);
    long cx = r.right - r.left, cy = r.bottom - r.top;
    if (mp_shape(hwnd, MP_LEAD_WIDTH, &cx, &cy))
        SetWindowPos(hwnd, NULL, 0, 0, (int)cx, (int)cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void mp_select(HWND hwnd, int idx)
{
    if (idx < 0 || idx >= s_monitor_count)
        return;
    s_selected = idx;
    lstrcpynW(s_selected_device, s_monitors[idx].device, (int)MP_COUNT(s_selected_device));
    WritePrivateProfileStringW(L"monpeek", L"monitor", s_selected_device, s_ini_path);
    mp_update_title(hwnd);
    mp_apply_shape(hwnd);
    InvalidateRect(hwnd, NULL, FALSE);
}

/* ---- settings ------------------------------------------------------------ */

static void mp_init_ini_path(void)
{
    WCHAR dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 32) {
        /* Beside the exe, when there is no profile to write to. */
        n = GetModuleFileNameW(NULL, dir, MAX_PATH);
        WCHAR *slash = wcsrchr(dir, L'\\');
        if (slash)
            *slash = L'\0';
        wsprintfW(s_ini_path, L"%s\\monpeek.ini", dir);
        return;
    }
    lstrcatW(dir, L"\\.monpeek");
    CreateDirectoryW(dir, NULL);
    wsprintfW(s_ini_path, L"%s\\monpeek.ini", dir);
}

static void mp_save_place(HWND hwnd)
{
    WINDOWPLACEMENT wp;
    ZeroMemory(&wp, sizeof(wp));
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(hwnd, &wp))
        return;
    WCHAR buf[96];
    RECT r = wp.rcNormalPosition;
    wsprintfW(buf, L"%d,%d,%d,%d", r.left, r.top, r.right - r.left, r.bottom - r.top);
    WritePrivateProfileStringW(L"monpeek", L"place", buf, s_ini_path);
    WritePrivateProfileStringW(L"monpeek", L"maximized", wp.showCmd == SW_SHOWMAXIMIZED ? L"1" : L"0", s_ini_path);
}

/* The saved place, when it is still on some monitor. */
static BOOL mp_load_place(RECT *out, BOOL *maximized)
{
    WCHAR buf[96];
    GetPrivateProfileStringW(L"monpeek", L"place", L"", buf, (DWORD)MP_COUNT(buf), s_ini_path);
    int v[4] = {0, 0, 0, 0};
    const WCHAR *p = buf;
    for (int i = 0; i < 4; ++i) {
        WCHAR *end = NULL;
        long n = wcstol(p, &end, 10);
        if (end == p)
            return FALSE;
        v[i] = (int)n;
        p = (*end == L',') ? end + 1 : end;
    }
    if (v[2] < 160 || v[3] < 100)
        return FALSE;
    RECT r = {v[0], v[1], v[0] + v[2], v[1] + v[3]};
    if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL))
        return FALSE;
    *out = r;
    *maximized = GetPrivateProfileIntW(L"monpeek", L"maximized", 0, s_ini_path) != 0;
    return TRUE;
}

/* ---- geometry ------------------------------------------------------------ */

static MpRect mp_rect(RECT r)
{
    MpRect x = {r.left, r.top, r.right, r.bottom};
    return x;
}

/* Where the preview sits in the client area: the chosen monitor's shape,
 * letterboxed. Painting and both mappings use this one rectangle. */
static BOOL mp_view_rect(HWND hwnd, MpRect *view)
{
    if (s_selected < 0)
        return FALSE;
    RECT client;
    GetClientRect(hwnd, &client);
    RECT mon = s_monitors[s_selected].rc;
    *view = mp_fit(mp_rect(client), mon.right - mon.left, mon.bottom - mon.top);
    return view->right > view->left && view->bottom > view->top;
}

/* ---- painting ------------------------------------------------------------ */

static void mp_free_buffer(void)
{
    if (s_buffer_dc) {
        SelectObject(s_buffer_dc, s_buffer_old);
        DeleteDC(s_buffer_dc);
        s_buffer_dc = NULL;
    }
    if (s_buffer_bmp) {
        DeleteObject(s_buffer_bmp);
        s_buffer_bmp = NULL;
    }
    s_buffer_w = s_buffer_h = 0;
}

static HDC mp_buffer(HDC hdc, int w, int h)
{
    if (s_buffer_dc && w == s_buffer_w && h == s_buffer_h)
        return s_buffer_dc;
    mp_free_buffer();
    s_buffer_dc = CreateCompatibleDC(hdc);
    s_buffer_bmp = CreateCompatibleBitmap(hdc, w, h);
    if (!s_buffer_dc || !s_buffer_bmp) {
        mp_free_buffer();
        return NULL;
    }
    s_buffer_old = (HBITMAP)SelectObject(s_buffer_dc, s_buffer_bmp);
    s_buffer_w = w;
    s_buffer_h = h;
    return s_buffer_dc;
}

static void mp_line(HDC dc, int x0, int y0, int x1, int y1)
{
    MoveToEx(dc, x0, y0, NULL);
    LineTo(dc, x1, y1);
}

static void mp_paint(HWND hwnd, HDC hdc)
{
    RECT client;
    GetClientRect(hwnd, &client);
    if (client.right <= 0 || client.bottom <= 0)
        return;
    HDC dc = mp_buffer(hdc, client.right, client.bottom);
    if (!dc)
        return;
    FillRect(dc, &client, (HBRUSH)GetStockObject(BLACK_BRUSH));

    MpRect view;
    if (mp_view_rect(hwnd, &view)) {
        RECT mon = s_monitors[s_selected].rc;
        HDC screen = GetDC(NULL);
        if (screen) {
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, NULL);
            StretchBlt(dc, (int)view.left, (int)view.top, (int)(view.right - view.left),
                       (int)(view.bottom - view.top), screen, mon.left, mon.top, mon.right - mon.left,
                       mon.bottom - mon.top, SRCCOPY);
            ReleaseDC(NULL, screen);
        }

        POINT cursor;
        MpPoint at;
        if (GetCursorPos(&cursor) && mp_screen_to_view(view, mp_rect(mon), (MpPoint){cursor.x, cursor.y}, &at)) {
            COLORREF color = RGB(255, 0, 0);
            if (GetAsyncKeyState(VK_MBUTTON) < 0)
                color = RGB(255, 255, 0);
            else if (GetAsyncKeyState(VK_RBUTTON) < 0)
                color = RGB(0, 0, 255);
            else if (GetAsyncKeyState(VK_LBUTTON) < 0)
                color = RGB(0, 255, 0);
            int len = MulDiv(8, (int)GetDpiForWindow(hwnd), 96);
            int x = (int)at.x, y = (int)at.y;
            HPEN back = CreatePen(PS_SOLID, 3, RGB(0, 0, 0));
            HPEN front = CreatePen(PS_SOLID, 1, color);
            HPEN old = (HPEN)SelectObject(dc, back);
            mp_line(dc, x - len, y, x + len + 1, y);
            mp_line(dc, x, y - len, x, y + len + 1);
            SelectObject(dc, front);
            mp_line(dc, x - len, y, x + len + 1, y);
            mp_line(dc, x, y - len, x, y + len + 1);
            SelectObject(dc, old);
            DeleteObject(back);
            DeleteObject(front);
        }
    }
    BitBlt(hdc, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
}

/* Every paint is a full-source StretchBlt off the screen, so the rate follows
 * who is looking: pointer on the window, every tick (10 fps); merely open,
 * every other tick (5 fps); fully covered (five sample points), once a second;
 * minimized, never. */
static void mp_on_timer(HWND hwnd)
{
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd))
        return;
    int cadence = 2;
    POINT pt;
    RECT rc;
    if (GetCursorPos(&pt) && GetWindowRect(hwnd, &rc)) {
        if (PtInRect(&rc, pt)) {
            cadence = 1;
        } else {
            POINT probes[5] = {{rc.left + 8, rc.top + 8},
                               {rc.right - 9, rc.top + 8},
                               {rc.left + 8, rc.bottom - 9},
                               {rc.right - 9, rc.bottom - 9},
                               {(rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2}};
            BOOL seen = FALSE;
            for (int i = 0; i < 5 && !seen; ++i) {
                HWND hit = WindowFromPoint(probes[i]);
                if (hit == hwnd || (hit && GetAncestor(hit, GA_ROOT) == hwnd))
                    seen = TRUE;
            }
            if (!seen)
                cadence = 10;
        }
    }
    if (++s_preview_tick < cadence)
        return;
    s_preview_tick = 0;
    InvalidateRect(hwnd, NULL, FALSE);
}

/* ---- the click ----------------------------------------------------------- */

static DWORD mp_button_flag(UINT msg)
{
    switch (msg) {
    case WM_LBUTTONDOWN:
        return MOUSEEVENTF_LEFTDOWN;
    case WM_RBUTTONDOWN:
        return MOUSEEVENTF_RIGHTDOWN;
    case WM_MBUTTONDOWN:
        return MOUSEEVENTF_MIDDLEDOWN;
    case WM_LBUTTONUP:
        return MOUSEEVENTF_LEFTUP;
    case WM_RBUTTONUP:
        return MOUSEEVENTF_RIGHTUP;
    case WM_MBUTTONUP:
        return MOUSEEVENTF_MIDDLEUP;
    }
    return 0;
}

static DWORD mp_up_of(UINT down_msg)
{
    return mp_button_flag(down_msg + 1); /* WM_xBUTTONUP follows WM_xBUTTONDOWN */
}

/* Nothing when this window is on the monitor shown; else the pointer goes to
 * the same place there and the button is pressed (or let go) on it. A press
 * first lets go of the real one, which this window holds. */
static void mp_forward_click(HWND hwnd, UINT msg, LPARAM l_param)
{
    if (s_selected < 0)
        return;
    if (MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) == s_monitors[s_selected].handle)
        return;
    MpRect view;
    MpPoint target;
    if (!mp_view_rect(hwnd, &view) ||
        !mp_view_to_screen(view, mp_rect(s_monitors[s_selected].rc),
                           (MpPoint){GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param)}, &target))
        return;
    BOOL down = (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN);
    INPUT inputs[2];
    ZeroMemory(inputs, sizeof(inputs));
    UINT n = 0;
    if (down) {
        inputs[n].type = INPUT_MOUSE;
        inputs[n++].mi.dwFlags = mp_up_of(msg);
    }
    inputs[n].type = INPUT_MOUSE;
    inputs[n++].mi.dwFlags = mp_button_flag(msg);
    SetCursorPos((int)target.x, (int)target.y);
    SendInput(n, inputs, sizeof(INPUT));
}

/* ---- the title bar's menu ------------------------------------------------ */

static void mp_show_menu(HWND hwnd, int x, int y)
{
    mp_refresh_monitors(hwnd);
    mp_update_title(hwnd);
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    HMONITOR own = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    for (int i = 0; i < s_monitor_count; ++i) {
        WCHAR text[160];
        const MpMonitor *m = &s_monitors[i];
        wsprintfW(text, L"&%d. %s\t%d x %d%s%s", i + 1, mp_monitor_name(i), (int)(m->rc.right - m->rc.left),
                  (int)(m->rc.bottom - m->rc.top), m->primary ? L", primary" : L"",
                  m->handle == own ? L", this window" : L"");
        AppendMenuW(menu, MF_STRING, (UINT_PTR)(MP_CMD_MONITOR + i), text);
    }
    if (s_selected >= 0)
        CheckMenuRadioItem(menu, MP_CMD_MONITOR, (UINT)(MP_CMD_MONITOR + s_monitor_count - 1),
                           (UINT)(MP_CMD_MONITOR + s_selected), MF_BYCOMMAND);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    BOOL topmost = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    AppendMenuW(menu, MF_STRING | (topmost ? MF_CHECKED : MF_UNCHECKED), MP_CMD_TOPMOST, L"Always on &Top");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, MP_CMD_EXIT, L"E&xit");
    SetForegroundWindow(hwnd);
    UINT cmd = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, x, y, 0, hwnd, NULL);
    DestroyMenu(menu);
    if (cmd == MP_CMD_EXIT) {
        DestroyWindow(hwnd);
    } else if (cmd == MP_CMD_TOPMOST) {
        SetWindowPos(hwnd, topmost ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        WritePrivateProfileStringW(L"monpeek", L"topmost", topmost ? L"0" : L"1", s_ini_path);
    } else if (cmd >= MP_CMD_MONITOR && cmd < (UINT)(MP_CMD_MONITOR + s_monitor_count)) {
        mp_select(hwnd, (int)(cmd - MP_CMD_MONITOR));
    }
}

/* ---- the window ---------------------------------------------------------- */

static LRESULT CALLBACK mp_wnd_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    switch (msg) {
    case WM_CREATE:
        mp_refresh_monitors(hwnd);
        mp_update_title(hwnd);
        SetTimer(hwnd, MP_TIMER_REFRESH, 100, NULL);
        return 0;
    case WM_MOUSEACTIVATE:
        /* A click on the preview is meant for the other monitor: this window
         * does not take focus for it. The title bar and buttons behave normally. */
        if (LOWORD(l_param) == HTCLIENT)
            return MA_NOACTIVATE;
        break;
    case WM_CONTEXTMENU: {
        /* The title bar's right-click (and Shift+F10 / menu key) opens this
         * tool's menu; Alt+Space and the icon keep the system menu. */
        if ((HWND)w_param != hwnd)
            break;
        int x = GET_X_LPARAM(l_param), y = GET_Y_LPARAM(l_param);
        if (l_param == -1) {
            RECT rc;
            GetWindowRect(hwnd, &rc);
            x = rc.left + GetSystemMetrics(SM_CXSIZEFRAME) * 2;
            y = rc.top + GetSystemMetrics(SM_CYCAPTION) + GetSystemMetrics(SM_CYSIZEFRAME);
        } else if (SendMessageW(hwnd, WM_NCHITTEST, 0, l_param) != HTCAPTION) {
            break;
        }
        mp_show_menu(hwnd, x, y);
        return 0;
    }
    case WM_TIMER:
        if (w_param == MP_TIMER_REFRESH)
            mp_on_timer(hwnd);
        return 0;
    case WM_DISPLAYCHANGE:
        mp_refresh_monitors(hwnd);
        mp_update_title(hwnd);
        mp_apply_shape(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)l_param;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        /* Below the shape's own minimum, so the two never pull apart. */
        MINMAXINFO *mmi = (MINMAXINFO *)l_param;
        long fw, fh;
        mp_frame_size(hwnd, &fw, &fh);
        mmi->ptMinTrackSize.x = (LONG)(fw + MP_MIN_CW / 2);
        mmi->ptMinTrackSize.y = (LONG)(fh + MP_MIN_CH / 2);
        return 0;
    }
    case WM_SIZING: {
        /* A drag keeps the shape: the dragged edge leads, the opposite edges
         * stay where they are. */
        RECT *r = (RECT *)l_param;
        long cx = r->right - r->left, cy = r->bottom - r->top;
        int lead = (w_param == WMSZ_TOP || w_param == WMSZ_BOTTOM) ? MP_LEAD_HEIGHT : MP_LEAD_WIDTH;
        if (!mp_shape(hwnd, lead, &cx, &cy))
            break;
        if (w_param == WMSZ_LEFT || w_param == WMSZ_TOPLEFT || w_param == WMSZ_BOTTOMLEFT)
            r->left = r->right - (LONG)cx;
        else
            r->right = r->left + (LONG)cx;
        if (w_param == WMSZ_TOP || w_param == WMSZ_TOPLEFT || w_param == WMSZ_TOPRIGHT)
            r->top = r->bottom - (LONG)cy;
        else
            r->bottom = r->top + (LONG)cy;
        return TRUE;
    }
    case WM_WINDOWPOSCHANGING: {
        /* Every other size the restored window is given (Win+Arrow snapping,
         * a drag to a screen edge, a scale change, another program) is brought
         * to the shape too: the largest that fits, centred where it was meant
         * to go. A maximized window fills the screen, letterboxed. */
        WINDOWPOS *wp = (WINDOWPOS *)l_param;
        if ((wp->flags & SWP_NOSIZE) || (GetWindowLongPtrW(hwnd, GWL_STYLE) & (WS_MAXIMIZE | WS_MINIMIZE)))
            break;
        long cx = wp->cx, cy = wp->cy;
        if (!mp_shape(hwnd, MP_LEAD_FIT, &cx, &cy) || (cx == wp->cx && cy == wp->cy))
            break;
        if (!(wp->flags & SWP_NOMOVE)) {
            wp->x += (int)((wp->cx - cx) / 2);
            wp->y += (int)((wp->cy - cy) / 2);
        }
        wp->cx = (int)cx;
        wp->cy = (int)cy;
        break;
    }
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        mp_paint(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        mp_forward_click(hwnd, msg, l_param);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, MP_TIMER_REFRESH);
        mp_save_place(hwnd);
        mp_free_buffer();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, PWSTR cmd_line, int show)
{
    (void)prev;
    (void)cmd_line;
    mp_init_ini_path();
    GetPrivateProfileStringW(L"monpeek", L"monitor", L"", s_selected_device, (DWORD)MP_COUNT(s_selected_device),
                             s_ini_path);
    BOOL saved_device = s_selected_device[0] != L'\0';

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = mp_wnd_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = MP_CLASS;
    if (!RegisterClassExW(&wc))
        return 1;

    /* 640 x 400 at the pointer's monitor's scale, in the middle of it; then
     * the saved place, if it is still on some monitor. The place is saved and
     * restored as a WINDOWPLACEMENT (work-area coordinates) on both sides. */
    POINT pt;
    GetCursorPos(&pt);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY), &mi);
    UINT dpi = 96;
    HDC screen = GetDC(NULL);
    if (screen) {
        dpi = (UINT)GetDeviceCaps(screen, LOGPIXELSX);
        ReleaseDC(NULL, screen);
    }
    int w = MulDiv(640, (int)dpi, 96);
    int h = MulDiv(400, (int)dpi, 96);
    RECT work = mi.rcWork;
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;

    HWND hwnd = CreateWindowExW(0, MP_CLASS, MP_TITLE, WS_OVERLAPPEDWINDOW, x, y, w, h, NULL, NULL, instance, NULL);
    if (!hwnd)
        return 1;

    RECT place;
    BOOL maximized = FALSE;
    if (mp_load_place(&place, &maximized)) {
        WINDOWPLACEMENT wp;
        ZeroMemory(&wp, sizeof(wp));
        wp.length = sizeof(wp);
        GetWindowPlacement(hwnd, &wp);
        wp.rcNormalPosition = place;
        wp.showCmd = maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        if (show == SW_SHOWMINIMIZED || show == SW_SHOWMINNOACTIVE || show == SW_MINIMIZE)
            wp.showCmd = (UINT)show;
        SetWindowPlacement(hwnd, &wp);
    } else {
        ShowWindow(hwnd, show);
    }
    UpdateWindow(hwnd);
    /* The monitor first shown is chosen against where the window now is,
     * unless one was saved. */
    if (!saved_device)
        s_selected_device[0] = L'\0';
    mp_refresh_monitors(hwnd);
    mp_update_title(hwnd);
    mp_apply_shape(hwnd);
    if (GetPrivateProfileIntW(L"monpeek", L"topmost", 0, s_ini_path))
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return (int)m.wParam;
}
