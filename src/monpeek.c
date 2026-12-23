/* MonPeek (monpeek.exe): a live, aspect-ratio-locked preview of any monitor
 * in an ordinary window, with click-to-jump remote pointer control.
 *
 * The client area shows one monitor, letterboxed to its aspect ratio, with the
 * pointer drawn as a crosshair (red; green, blue or yellow while the left,
 * right or middle button is down). Clicking another monitor's preview jumps
 * the real pointer to the same physical pixel and clicks without activating
 * MonPeek (MA_NOACTIVATE), while the preview keeps drawing the live crosshair.
 * When this window sits on the monitor shown, clicks do nothing. A line above
 * the preview says which case applies and how to bring the pointer back. Right-click
 * the title bar (or press Shift+F10) to pick a monitor, toggle Always on Top,
 * read the help (also F1), or exit.
 *
 * Settings (chosen monitor, window placement, maximized state, Always on Top)
 * are kept in monpeek.ini beside monpeek.exe. */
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
#define _WIN32_WINNT 0x0A00 /* Windows 10 1607+ (GetDpiForWindow, GetSystemMetricsForDpi) */
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif

#include <stdint.h>
#include <wchar.h>
#include <windows.h>
#include <windowsx.h>

#include "monpeek_calc.h"
#include "monpeek_help.h"
#include "monpeek_notice.h"
#include "monpeek_render.h"
#include "monpeek_util.h"

#define MP_CLASS L"monpeek_main_class"
#define MP_VIEW_CLASS L"monpeek_view_class"
#define MP_TITLE L"MonPeek"
#define MP_HINT L"(right-click title bar for menu)"
#define MP_INI_SECTION L"monpeek"
#define MP_MAX_MONITORS 16
#define MP_MAX_EXE_PATH 32768u
#define MP_TIMER_REFRESH 1
#define MP_CMD_EXIT 0x10
#define MP_CMD_TOPMOST 0x11
#define MP_CMD_HELP 0x12
#define MP_WM_OPEN_HELP (WM_APP + 2) /* WM_APP + 1 is MP_WM_RENDER_MODE */
#define MP_CMD_MONITOR 0x100 /* + monitor snapshot index */
#define MP_MIN_CW 160        /* smallest client size, before the monitor's shape */
#define MP_MIN_CH 90
#define MP_COUNT(a) (sizeof(a) / sizeof((a)[0]))

enum {
    MP_BTN_LEFT = 1u << 0,
    MP_BTN_RIGHT = 1u << 1,
    MP_BTN_MIDDLE = 1u << 2
};

typedef struct {
    HMONITOR handle;
    RECT rc;
    BOOL primary;
    WCHAR device[CCHDEVICENAME]; /* GDI name, \\.\DISPLAYn: what the setting is keyed on */
    WCHAR label[64];             /* the monitor's own friendly name, when Windows knows it */
} MpMonitor;

typedef struct {
    DISPLAYCONFIG_PATH_INFO *paths;
    UINT32 path_count;
    DISPLAYCONFIG_MODE_INFO *modes;
    UINT32 mode_count;
} MpDisplayConfig;

typedef struct {
    MpMonitor monitors[MP_MAX_MONITORS];
    int monitor_count;
    int selected;
    WCHAR selected_device[CCHDEVICENAME];
    WCHAR *ini_path; /* NULL disables INI I/O (never passes a bare filename to %WINDIR%) */
    unsigned int forwarded_buttons;
    HWND view; /* child the GPU renderer presents to; hidden under GDI */
    MpRender *render;
    MpNoticeLine notice;
    BOOL cleaned_up;
} MpApp;

typedef struct {
    MpApp *app;
    const MpDisplayConfig *dc;
} MpEnumCtx;

/* ---- small helpers ------------------------------------------------------- */

static BOOL mp_fmt_ok(WCHAR *buf, size_t cap, int written)
{
    if (!buf || cap == 0)
        return FALSE;
    if (written < 0 || (size_t)written >= cap) {
        buf[cap - 1u] = L'\0';
        return FALSE;
    }
    return TRUE;
}

static UINT mp_window_dpi(HWND hwnd)
{
    UINT dpi = hwnd ? GetDpiForWindow(hwnd) : 0u;
    return dpi > 0u ? dpi : 96u;
}

static MpApp *mp_app(HWND hwnd)
{
    return (MpApp *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
}

static const MpMonitor *mp_selected_monitor(const MpApp *app)
{
    if (!app || app->selected < 0 || app->selected >= app->monitor_count)
        return NULL;
    return &app->monitors[app->selected];
}

static const WCHAR *mp_monitor_name(const MpApp *app, int idx)
{
    if (!app || idx < 0 || idx >= app->monitor_count)
        return L"";
    if (app->monitors[idx].label[0])
        return app->monitors[idx].label;
    const WCHAR *d = app->monitors[idx].device;
    return wcsncmp(d, L"\\\\.\\", 4) == 0 ? d + 4 : d;
}

/* ---- resource cleanup ---------------------------------------------------- */

static void mp_app_cleanup(MpApp *app)
{
    if (!app || app->cleaned_up)
        return;
    app->cleaned_up = TRUE;
    mp_notice_free(&app->notice);
    if (app->ini_path) {
        HANDLE heap = GetProcessHeap();
        if (heap)
            HeapFree(heap, 0, app->ini_path);
        app->ini_path = NULL;
    }
}

/* ---- settings (beside monpeek.exe; never %WINDIR%) ----------------------- */

static void mp_init_ini_path(MpApp *app)
{
    HANDLE heap = GetProcessHeap();
    if (!app || !heap)
        return;

    size_t cap = MAX_PATH;
    WCHAR *exe = NULL;
    DWORD len = 0;
    while (cap <= MP_MAX_EXE_PATH) {
        if (cap > SIZE_MAX / sizeof(WCHAR))
            break;
        WCHAR *buf = (WCHAR *)HeapAlloc(heap, 0, cap * sizeof(WCHAR));
        if (!buf)
            break;
        len = GetModuleFileNameW(NULL, buf, (DWORD)cap);
        if (len == 0) {
            HeapFree(heap, 0, buf);
            break;
        }
        if ((size_t)len < cap) {
            exe = buf;
            break;
        }
        HeapFree(heap, 0, buf);
        if (cap == MP_MAX_EXE_PATH)
            break;
        cap = (cap > MP_MAX_EXE_PATH / 2u) ? MP_MAX_EXE_PATH : (cap * 2u);
    }
    if (!exe)
        return;

    size_t out_cap = (size_t)len + 16u;
    if (out_cap <= SIZE_MAX / sizeof(WCHAR)) {
        WCHAR *ini = (WCHAR *)HeapAlloc(heap, HEAP_ZERO_MEMORY, out_cap * sizeof(WCHAR));
        if (ini) {
            if (mp_build_ini_path_w(exe, ini, out_cap))
                app->ini_path = ini;
            else
                HeapFree(heap, 0, ini);
        }
    }
    HeapFree(heap, 0, exe);
}

static void mp_ini_read_str(const MpApp *app, const WCHAR *key, WCHAR *out, DWORD out_cap)
{
    if (!out || out_cap == 0)
        return;
    out[0] = L'\0';
    if (!app || !app->ini_path || !app->ini_path[0])
        return;
    GetPrivateProfileStringW(MP_INI_SECTION, key, L"", out, out_cap, app->ini_path);
}

static int mp_ini_read_int(const MpApp *app, const WCHAR *key, int def_val)
{
    if (!app || !app->ini_path || !app->ini_path[0])
        return def_val;
    return (int)GetPrivateProfileIntW(MP_INI_SECTION, key, def_val, app->ini_path);
}

static void mp_ini_write_str(const MpApp *app, const WCHAR *key, const WCHAR *val)
{
    if (!app || !app->ini_path || !app->ini_path[0] || !val)
        return;
    (void)WritePrivateProfileStringW(MP_INI_SECTION, key, val, app->ini_path);
}

static void mp_save_place(HWND hwnd, const MpApp *app)
{
    if (!app || !app->ini_path || !app->ini_path[0])
        return;
    WINDOWPLACEMENT wp;
    ZeroMemory(&wp, sizeof(wp));
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(hwnd, &wp))
        return;
    RECT r = wp.rcNormalPosition;
    int64_t w = (int64_t)r.right - (int64_t)r.left;
    int64_t h = (int64_t)r.bottom - (int64_t)r.top;
    if (w <= 0 || h <= 0 || w > (int64_t)INT32_MAX || h > (int64_t)INT32_MAX)
        return;
    WCHAR buf[96];
    int n = swprintf(buf, MP_COUNT(buf), L"%ld,%ld,%ld,%ld", (long)r.left, (long)r.top, (long)w, (long)h);
    if (!mp_fmt_ok(buf, MP_COUNT(buf), n))
        return;
    mp_ini_write_str(app, L"place", buf);
    mp_ini_write_str(app, L"maximized", wp.showCmd == SW_SHOWMAXIMIZED ? L"1" : L"0");
}

/* The saved place, when strictly valid and still overlapping some monitor. */
static BOOL mp_load_place(const MpApp *app, RECT *out, BOOL *maximized)
{
    if (!app || !out || !maximized)
        return FALSE;
    WCHAR buf[96];
    mp_ini_read_str(app, L"place", buf, (DWORD)MP_COUNT(buf));
    if (!buf[0])
        return FALSE;

    int32_t max_w = (int32_t)GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int32_t max_h = (int32_t)GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (max_w < 4096)
        max_w = 4096;
    if (max_w > 16384)
        max_w = 16384;
    if (max_h < 4096)
        max_h = 4096;
    if (max_h > 16384)
        max_h = 16384;

    MpRect parsed;
    if (!mp_parse_place_w(buf, MP_MIN_CW, 100, max_w, max_h, &parsed))
        return FALSE;
    RECT r = {(LONG)parsed.left, (LONG)parsed.top, (LONG)parsed.right, (LONG)parsed.bottom};
    if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL))
        return FALSE;
    *out = r;
    *maximized = mp_ini_read_int(app, L"maximized", 0) != 0;
    return TRUE;
}

/* ---- DisplayConfig snapshot & monitors ----------------------------------- */

static void mp_display_config_free(MpDisplayConfig *dc)
{
    if (!dc)
        return;
    HANDLE heap = GetProcessHeap();
    if (heap) {
        if (dc->paths)
            HeapFree(heap, 0, dc->paths);
        if (dc->modes)
            HeapFree(heap, 0, dc->modes);
    }
    ZeroMemory(dc, sizeof(*dc));
}

static void mp_display_config_load(MpDisplayConfig *dc)
{
    ZeroMemory(dc, sizeof(*dc));
    HANDLE heap = GetProcessHeap();
    if (!heap)
        return;

    for (int attempt = 0; attempt < 3; ++attempt) {
        UINT32 path_count = 0, mode_count = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS ||
            path_count == 0)
            return;
        UINT32 alloc_modes = mode_count ? mode_count : 1u;
        if (path_count > 1024u || alloc_modes > 4096u)
            return;

        dc->paths = (DISPLAYCONFIG_PATH_INFO *)HeapAlloc(heap, HEAP_ZERO_MEMORY,
                                                         (size_t)path_count * sizeof(*dc->paths));
        dc->modes = (DISPLAYCONFIG_MODE_INFO *)HeapAlloc(heap, HEAP_ZERO_MEMORY,
                                                         (size_t)alloc_modes * sizeof(*dc->modes));
        if (!dc->paths || !dc->modes) {
            mp_display_config_free(dc);
            return;
        }
        dc->path_count = path_count;
        dc->mode_count = mode_count;
        LONG status =
            QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &dc->path_count, dc->paths, &dc->mode_count, dc->modes, NULL);
        if (status == ERROR_SUCCESS)
            return;
        mp_display_config_free(dc);
        if (status != ERROR_INSUFFICIENT_BUFFER)
            return;
    }
}

static void mp_display_config_lookup(const MpDisplayConfig *dc, const WCHAR *device, WCHAR *out, size_t out_count)
{
    if (!out || out_count == 0)
        return;
    out[0] = L'\0';
    if (!dc || !dc->paths || !device || !device[0])
        return;
    for (UINT32 i = 0; i < dc->path_count; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME src;
        ZeroMemory(&src, sizeof(src));
        src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        src.header.size = sizeof(src);
        src.header.adapterId = dc->paths[i].sourceInfo.adapterId;
        src.header.id = dc->paths[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS || lstrcmpiW(src.viewGdiDeviceName, device))
            continue;
        DISPLAYCONFIG_TARGET_DEVICE_NAME tgt;
        ZeroMemory(&tgt, sizeof(tgt));
        tgt.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
        tgt.header.size = sizeof(tgt);
        tgt.header.adapterId = dc->paths[i].targetInfo.adapterId;
        tgt.header.id = dc->paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&tgt.header) == ERROR_SUCCESS && tgt.monitorFriendlyDeviceName[0]) {
            lstrcpynW(out, tgt.monitorFriendlyDeviceName, (int)out_count);
            return;
        }
    }
}

static BOOL CALLBACK mp_enum_proc(HMONITOR mon, HDC dc, LPRECT rc, LPARAM data)
{
    (void)dc;
    (void)rc;
    MpEnumCtx *ctx = (MpEnumCtx *)data;
    if (!ctx || !ctx->app)
        return FALSE;
    MpApp *app = ctx->app;
    if (app->monitor_count >= MP_MAX_MONITORS)
        return FALSE;
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, (MONITORINFO *)&mi))
        return TRUE;
    MpMonitor *m = &app->monitors[app->monitor_count++];
    m->handle = mon;
    m->rc = mi.rcMonitor;
    m->primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    lstrcpynW(m->device, mi.szDevice, (int)MP_COUNT(m->device));
    mp_display_config_lookup(ctx->dc, m->device, m->label, MP_COUNT(m->label));
    return TRUE;
}

/* Enumerate again and match the chosen monitor by GDI device name. When absent
 * or unset, default to the first monitor that is not this window's own. */
static void mp_refresh_monitors(HWND hwnd, MpApp *app)
{
    if (!app)
        return;
    MpDisplayConfig dc;
    mp_display_config_load(&dc);
    app->monitor_count = 0;
    MpEnumCtx ctx = {app, &dc};
    EnumDisplayMonitors(NULL, NULL, mp_enum_proc, (LPARAM)&ctx);
    mp_display_config_free(&dc);

    app->selected = -1;
    if (app->selected_device[0]) {
        for (int i = 0; i < app->monitor_count; ++i) {
            if (!lstrcmpiW(app->monitors[i].device, app->selected_device)) {
                app->selected = i;
                break;
            }
        }
    }
    if (app->selected < 0 && app->monitor_count > 0) {
        POINT origin = {0, 0};
        HMONITOR own = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
                            : MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
        app->selected = 0;
        for (int i = 0; i < app->monitor_count; ++i) {
            if (app->monitors[i].handle != own) {
                app->selected = i;
                break;
            }
        }
        /* Held for this run only (not written until the user picks one). */
        lstrcpynW(app->selected_device, app->monitors[app->selected].device, (int)MP_COUNT(app->selected_device));
    }
}

static void mp_update_title(HWND hwnd, const MpApp *app)
{
    WCHAR title[160];
    const MpMonitor *sel = mp_selected_monitor(app);
    int n;
    if (sel) {
        n = swprintf(title, MP_COUNT(title), L"%ls - %d. %ls %ls", MP_TITLE, app->selected + 1,
                     mp_monitor_name(app, app->selected), MP_HINT);
    } else {
        n = swprintf(title, MP_COUNT(title), L"%ls %ls", MP_TITLE, MP_HINT);
    }
    (void)mp_fmt_ok(title, MP_COUNT(title), n);
    SetWindowTextW(hwnd, title);
}

/* ---- the monitor's shape ------------------------------------------------- */

/* Everything around the preview: the window frame and the notice line. */
static void mp_frame_size(HWND hwnd, int32_t *fw, int32_t *fh)
{
    RECT r = {0, 0, 0, 0};
    AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE), FALSE,
                             (DWORD)GetWindowLongPtrW(hwnd, GWL_EXSTYLE), mp_window_dpi(hwnd));
    *fw = (int32_t)((int64_t)r.right - (int64_t)r.left);
    *fh = (int32_t)((int64_t)r.bottom - (int64_t)r.top) + mp_notice_height(mp_window_dpi(hwnd));
}

static BOOL mp_shape(HWND hwnd, const MpApp *app, int lead, int32_t *cx, int32_t *cy)
{
    const MpMonitor *sel = mp_selected_monitor(app);
    if (!sel || !cx || !cy)
        return FALSE;
    const RECT *m = &sel->rc;
    int64_t mw = (int64_t)m->right - (int64_t)m->left;
    int64_t mh = (int64_t)m->bottom - (int64_t)m->top;
    if (mw <= 0 || mh <= 0 || mw > (int64_t)INT32_MAX || mh > (int64_t)INT32_MAX)
        return FALSE;
    int32_t fw = 0, fh = 0;
    mp_frame_size(hwnd, &fw, &fh);
    int64_t cw64 = (int64_t)*cx - (int64_t)fw;
    int64_t ch64 = (int64_t)*cy - (int64_t)fh;
    int32_t cw = cw64 > 0 ? (cw64 > (int64_t)INT32_MAX ? INT32_MAX : (int32_t)cw64) : 0;
    int32_t ch = ch64 > 0 ? (ch64 > (int64_t)INT32_MAX ? INT32_MAX : (int32_t)ch64) : 0;
    mp_keep_ratio((int32_t)mw, (int32_t)mh, lead, MP_MIN_CW, MP_MIN_CH, &cw, &ch);
    int64_t out_w = (int64_t)cw + (int64_t)fw;
    int64_t out_h = (int64_t)ch + (int64_t)fh;
    *cx = out_w > (int64_t)INT32_MAX ? INT32_MAX : (int32_t)out_w;
    *cy = out_h > (int64_t)INT32_MAX ? INT32_MAX : (int32_t)out_h;
    return TRUE;
}

static void mp_apply_shape(HWND hwnd, const MpApp *app)
{
    if (IsZoomed(hwnd) || IsIconic(hwnd))
        return;
    RECT r = {0, 0, 0, 0};
    if (!GetWindowRect(hwnd, &r))
        return;
    int64_t rw = (int64_t)r.right - (int64_t)r.left;
    int64_t rh = (int64_t)r.bottom - (int64_t)r.top;
    if (rw <= 0 || rh <= 0 || rw > (int64_t)INT32_MAX || rh > (int64_t)INT32_MAX)
        return;
    int32_t cx = (int32_t)rw, cy = (int32_t)rh;
    if (mp_shape(hwnd, app, MP_LEAD_WIDTH, &cx, &cy))
        SetWindowPos(hwnd, NULL, 0, 0, (int)cx, (int)cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void mp_sync_render(HWND hwnd, const MpApp *app);
static void mp_update_notice(HWND hwnd, MpApp *app);

static void mp_select(HWND hwnd, MpApp *app, int idx)
{
    if (!app || idx < 0 || idx >= app->monitor_count)
        return;
    app->selected = idx;
    app->forwarded_buttons = 0u;
    lstrcpynW(app->selected_device, app->monitors[idx].device, (int)MP_COUNT(app->selected_device));
    mp_ini_write_str(app, L"monitor", app->selected_device);
    mp_update_title(hwnd, app);
    mp_update_notice(hwnd, app);
    mp_apply_shape(hwnd, app);
    mp_sync_render(hwnd, app);
}

static void mp_select_by_device(HWND hwnd, MpApp *app, const WCHAR *device)
{
    if (!app || !device || !device[0])
        return;
    mp_refresh_monitors(hwnd, app);
    for (int i = 0; i < app->monitor_count; ++i) {
        if (!lstrcmpiW(app->monitors[i].device, device)) {
            mp_select(hwnd, app, i);
            return;
        }
    }
    mp_update_title(hwnd, app);
    mp_apply_shape(hwnd, app);
    mp_sync_render(hwnd, app);
}

/* ---- geometry ------------------------------------------------------------ */

static MpRect mp_rect(RECT r)
{
    MpRect x = {(int32_t)r.left, (int32_t)r.top, (int32_t)r.right, (int32_t)r.bottom};
    return x;
}

/* The client area below the notice line. */
static BOOL mp_preview_area(HWND hwnd, RECT *area)
{
    if (!GetClientRect(hwnd, area))
        return FALSE;
    area->top = min((LONG)mp_notice_height(mp_window_dpi(hwnd)), area->bottom);
    return TRUE;
}

/* Single source of truth for the preview rectangle used by painting and both
 * coordinate mappings. */
static BOOL mp_view_rect(HWND hwnd, const MpApp *app, MpRect *view)
{
    const MpMonitor *sel = mp_selected_monitor(app);
    if (!sel || !view)
        return FALSE;
    RECT client = {0, 0, 0, 0};
    if (!mp_preview_area(hwnd, &client))
        return FALSE;
    RECT mon = sel->rc;
    int64_t mw = (int64_t)mon.right - (int64_t)mon.left;
    int64_t mh = (int64_t)mon.bottom - (int64_t)mon.top;
    if (mw <= 0 || mh <= 0 || mw > (int64_t)INT32_MAX || mh > (int64_t)INT32_MAX)
        return FALSE;
    *view = mp_fit(mp_rect(client), (int32_t)mw, (int32_t)mh);
    return view->right > view->left && view->bottom > view->top;
}

/* ---- what the renderer shows --------------------------------------------- */

/* Hovering counts as visible; otherwise covered means hidden at five points. */
static BOOL mp_is_covered(HWND hwnd)
{
    POINT pt = {0, 0};
    RECT rc = {0, 0, 0, 0};
    if (!GetCursorPos(&pt) || !GetWindowRect(hwnd, &rc) || PtInRect(&rc, pt))
        return FALSE;
    LONG mid_x = rc.left + (rc.right - rc.left) / 2;
    LONG mid_y = rc.top + (rc.bottom - rc.top) / 2;
    POINT probes[5] = {{rc.left + 8, rc.top + 8},
                       {rc.right - 9, rc.top + 8},
                       {rc.left + 8, rc.bottom - 9},
                       {rc.right - 9, rc.bottom - 9},
                       {mid_x, mid_y}};
    for (int i = 0; i < 5; ++i) {
        HWND hit = WindowFromPoint(probes[i]);
        if (hit == hwnd || (hit && GetAncestor(hit, GA_ROOT) == hwnd))
            return FALSE;
    }
    return TRUE;
}

/* Tells the render thread what to draw; it draws at its own pace. */
static void mp_sync_render(HWND hwnd, const MpApp *app)
{
    if (!app || !app->render)
        return;
    MpRenderView v;
    ZeroMemory(&v, sizeof(v));
    RECT client = {0, 0, 0, 0};
    v.visible = IsWindowVisible(hwnd) && !IsIconic(hwnd) && mp_preview_area(hwnd, &client);
    v.client_w = client.right;
    v.top = client.top;
    v.client_h = client.bottom - client.top;
    v.covered = v.visible && mp_is_covered(hwnd);
    v.dpi = mp_window_dpi(hwnd);
    const MpMonitor *sel = mp_selected_monitor(app);
    if (sel) {
        lstrcpynW(v.device, sel->device, (int)MP_COUNT(v.device));
        v.monitor = sel->rc;
        /* The client area, not the window: invisible borders reach next door. */
        RECT both;
        MapWindowPoints(hwnd, NULL, (POINT *)&client, 2);
        v.on_shown_monitor = IntersectRect(&both, &client, &sel->rc);
    }
    mp_render_update(app->render, &v);
}

static void mp_update_notice(HWND hwnd, MpApp *app)
{
    MpNotice n = {MP_NOTICE_NONE, 0, MP_WAY_NONE};
    const MpMonitor *sel = mp_selected_monitor(app);
    HMONITOR own = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    POINT pt = {0, 0};
    if (sel) {
        n.number = app->selected + 1;
        if (own == sel->handle) {
            n.kind = MP_NOTICE_OWN;
        } else if (GetCursorPos(&pt) && PtInRect(&sel->rc, pt)) {
            n.kind = MP_NOTICE_AWAY;
            MONITORINFO mi;
            ZeroMemory(&mi, sizeof(mi));
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(own, &mi))
                n.way = mp_way_to(mp_rect(sel->rc), mp_rect(mi.rcMonitor));
        } else {
            n.kind = MP_NOTICE_CLICK;
        }
    }
    if (!mp_notice_set(&app->notice, n))
        return;
    RECT line = {0, 0, 0, 0};
    GetClientRect(hwnd, &line);
    line.bottom = mp_notice_height(mp_window_dpi(hwnd));
    InvalidateRect(hwnd, &line, FALSE);
}

static LRESULT CALLBACK mp_view_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    switch (msg) {
    case WM_NCHITTEST:
        return HTTRANSPARENT; /* the main window handles all input */
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        ValidateRect(hwnd, NULL);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}

/* ---- click-to-jump forwarding -------------------------------------------- */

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
    default:
        return 0;
    }
}

static DWORD mp_up_of(UINT down_msg)
{
    switch (down_msg) {
    case WM_LBUTTONDOWN:
        return MOUSEEVENTF_LEFTUP;
    case WM_RBUTTONDOWN:
        return MOUSEEVENTF_RIGHTUP;
    case WM_MBUTTONDOWN:
        return MOUSEEVENTF_MIDDLEUP;
    default:
        return 0;
    }
}

static unsigned int mp_button_bit(UINT msg)
{
    switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
        return MP_BTN_LEFT;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        return MP_BTN_RIGHT;
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
        return MP_BTN_MIDDLE;
    default:
        return 0u;
    }
}

/* No-op when showing this window's own monitor. Otherwise jump the real cursor
 * to the mapped pixel on the target monitor, verify it landed there (preventing
 * self-click loops under UIPI/lock/clamping), and forward matching inputs. */
static void mp_forward_click(HWND hwnd, MpApp *app, UINT msg, LPARAM l_param)
{
    unsigned int bit = mp_button_bit(msg);
    DWORD flag = mp_button_flag(msg);
    if (!app || bit == 0u || flag == 0)
        return;

    BOOL down = (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN);
    if (!down) {
        if ((app->forwarded_buttons & bit) == 0u)
            return; /* ignore stray UP from drags originating outside MonPeek */
        app->forwarded_buttons &= ~bit;
    }

    const MpMonitor *sel = mp_selected_monitor(app);
    if (!sel)
        return;
    if (MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) == sel->handle)
        return;

    MpRect view;
    MpPoint target;
    if (!mp_view_rect(hwnd, app, &view) ||
        !mp_view_to_screen(view, mp_rect(sel->rc),
                           (MpPoint){(int32_t)GET_X_LPARAM(l_param), (int32_t)GET_Y_LPARAM(l_param)}, &target))
        return;

    INPUT inputs[2];
    ZeroMemory(inputs, sizeof(inputs));
    UINT n = 0;
    if (down) {
        DWORD up_flag = mp_up_of(msg);
        if (up_flag == 0)
            return;
        inputs[n].type = INPUT_MOUSE;
        inputs[n++].mi.dwFlags = up_flag;
    }
    inputs[n].type = INPUT_MOUSE;
    inputs[n++].mi.dwFlags = flag;

    if (!SetCursorPos((int)target.x, (int)target.y))
        return;
    POINT actual = {0, 0};
    if (!GetCursorPos(&actual) || MonitorFromPoint(actual, MONITOR_DEFAULTTONULL) != sel->handle)
        return;

    UINT sent = SendInput(n, inputs, sizeof(INPUT));
    if (down && sent == n)
        app->forwarded_buttons |= bit;
}

/* ---- the title bar's menu ------------------------------------------------ */

/* The open menu keeps F1 to itself, so take it from the menu's message loop. */
static LRESULT CALLBACK mp_menu_keys(int code, WPARAM w_param, LPARAM l_param)
{
    const MSG *m = (const MSG *)l_param;
    if (code == MSGF_MENU && m->message == WM_KEYDOWN && m->wParam == VK_F1) {
        EndMenu();
        PostMessageW(m->hwnd, MP_WM_OPEN_HELP, 0, 0);
        return 1;
    }
    return CallNextHookEx(NULL, code, w_param, l_param);
}

static void mp_show_menu(HWND hwnd, MpApp *app, int x, int y)
{
    if (!app)
        return;
    mp_refresh_monitors(hwnd, app);
    mp_update_title(hwnd, app);
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;

    HMONITOR own = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    WCHAR snap_devices[MP_MAX_MONITORS][CCHDEVICENAME];
    int snap_count = app->monitor_count;
    for (int i = 0; i < snap_count; ++i) {
        const MpMonitor *m = &app->monitors[i];
        lstrcpynW(snap_devices[i], m->device, (int)MP_COUNT(snap_devices[i]));
        WCHAR clean_name[128];
        mp_sanitize_menu_label_w(mp_monitor_name(app, i), clean_name, MP_COUNT(clean_name));
        int64_t mw = (int64_t)m->rc.right - (int64_t)m->rc.left;
        int64_t mh = (int64_t)m->rc.bottom - (int64_t)m->rc.top;
        WCHAR text[192];
        int n = swprintf(text, MP_COUNT(text), L"&%d. %ls\t%ld x %ld%ls%ls", i + 1, clean_name, (long)mw, (long)mh,
                         m->primary ? L", primary" : L"", m->handle == own ? L", this window" : L"");
        (void)mp_fmt_ok(text, MP_COUNT(text), n);
        AppendMenuW(menu, MF_STRING, (UINT_PTR)(MP_CMD_MONITOR + i), text);
    }
    if (snap_count > 0 && app->selected >= 0 && app->selected < snap_count) {
        CheckMenuRadioItem(menu, MP_CMD_MONITOR, (UINT)(MP_CMD_MONITOR + snap_count - 1),
                           (UINT)(MP_CMD_MONITOR + app->selected), MF_BYCOMMAND);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    BOOL topmost = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    AppendMenuW(menu, MF_STRING | (topmost ? MF_CHECKED : MF_UNCHECKED), MP_CMD_TOPMOST, L"Always on &Top");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, MP_CMD_HELP, L"&Help\tF1");
    AppendMenuW(menu, MF_STRING, MP_CMD_EXIT, L"E&xit");

    SetForegroundWindow(hwnd);
    HHOOK keys = SetWindowsHookExW(WH_MSGFILTER, mp_menu_keys, NULL, GetCurrentThreadId());
    UINT cmd = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, x, y, 0, hwnd, NULL);
    if (keys)
        UnhookWindowsHookEx(keys);
    PostMessageW(hwnd, WM_NULL, 0, 0); /* KB135788 */
    DestroyMenu(menu);

    if (cmd == MP_CMD_EXIT) {
        DestroyWindow(hwnd);
    } else if (cmd == MP_CMD_HELP) {
        mp_help_show(hwnd);
    } else if (cmd == MP_CMD_TOPMOST) {
        SetWindowPos(hwnd, topmost ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        mp_ini_write_str(app, L"topmost", topmost ? L"0" : L"1");
    } else if (cmd >= MP_CMD_MONITOR && cmd < (UINT)(MP_CMD_MONITOR + snap_count)) {
        mp_select_by_device(hwnd, app, snap_devices[cmd - MP_CMD_MONITOR]);
    }
}

/* ---- the window ---------------------------------------------------------- */

static LRESULT CALLBACK mp_wnd_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    if (msg == WM_NCCREATE) {
        const CREATESTRUCTW *cs = (const CREATESTRUCTW *)l_param;
        if (cs && cs->lpCreateParams)
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return DefWindowProcW(hwnd, msg, w_param, l_param);
    }

    MpApp *app = mp_app(hwnd);
    if (!app)
        return DefWindowProcW(hwnd, msg, w_param, l_param);

    switch (msg) {
    case WM_CREATE:
        mp_refresh_monitors(hwnd, app);
        mp_update_title(hwnd, app);
        app->view = CreateWindowExW(0, MP_VIEW_CLASS, NULL, WS_CHILD, 0, 0, 0, 0, hwnd, NULL,
                                    (HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE), NULL);
        app->render = app->view ? mp_render_start(hwnd, app->view) : NULL;
        if (!app->render)
            return -1;
        SetTimer(hwnd, MP_TIMER_REFRESH, 100, NULL);
        return 0;
    case WM_MOUSEACTIVATE:
        if (LOWORD(l_param) == HTCLIENT)
            return MA_NOACTIVATE;
        break;
    case WM_CONTEXTMENU: {
        if ((HWND)w_param != hwnd)
            break;
        int x = GET_X_LPARAM(l_param), y = GET_Y_LPARAM(l_param);
        if (x == -1 && y == -1) {
            RECT rc = {0, 0, 0, 0};
            if (!GetWindowRect(hwnd, &rc))
                break;
            UINT dpi = mp_window_dpi(hwnd);
            x = rc.left + GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) * 2;
            y = rc.top + GetSystemMetricsForDpi(SM_CYCAPTION, dpi) + GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi);
        } else if (SendMessageW(hwnd, WM_NCHITTEST, 0, l_param) != HTCAPTION) {
            break;
        }
        mp_show_menu(hwnd, app, x, y);
        return 0;
    }
    case WM_TIMER:
        if (w_param == MP_TIMER_REFRESH) {
            mp_sync_render(hwnd, app);
            mp_update_notice(hwnd, app);
        }
        return 0;
    case WM_HELP: /* F1 */
        mp_help_show(hwnd);
        return TRUE;
    case MP_WM_OPEN_HELP: /* F1 in the menu */
        mp_help_show(hwnd);
        return 0;
    case MP_WM_RENDER_MODE:
        ShowWindow(app->view, w_param ? SW_SHOWNA : SW_HIDE);
        mp_render_redraw(app->render);
        return 0;
    case WM_DISPLAYCHANGE:
        app->forwarded_buttons = 0u;
        mp_refresh_monitors(hwnd, app);
        mp_update_title(hwnd, app);
        mp_apply_shape(hwnd, app);
        mp_render_reset(app->render);
        mp_sync_render(hwnd, app);
        return 0;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)l_param;
        if (!r)
            break;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)l_param;
        if (!mmi)
            break;
        int32_t fw = 0, fh = 0;
        mp_frame_size(hwnd, &fw, &fh);
        mmi->ptMinTrackSize.x = (LONG)(fw + MP_MIN_CW / 2);
        mmi->ptMinTrackSize.y = (LONG)(fh + MP_MIN_CH / 2);
        return 0;
    }
    case WM_SIZING: {
        RECT *r = (RECT *)l_param;
        if (!r)
            break;
        int64_t rw = (int64_t)r->right - (int64_t)r->left;
        int64_t rh = (int64_t)r->bottom - (int64_t)r->top;
        int32_t cx = rw > 0 ? (rw > (int64_t)INT32_MAX ? INT32_MAX : (int32_t)rw) : 0;
        int32_t cy = rh > 0 ? (rh > (int64_t)INT32_MAX ? INT32_MAX : (int32_t)rh) : 0;
        int lead = (w_param == WMSZ_TOP || w_param == WMSZ_BOTTOM) ? MP_LEAD_HEIGHT : MP_LEAD_WIDTH;
        if (!mp_shape(hwnd, app, lead, &cx, &cy))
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
        WINDOWPOS *wp = (WINDOWPOS *)l_param;
        if (!wp)
            break;
        if ((wp->flags & SWP_NOSIZE) || (GetWindowLongPtrW(hwnd, GWL_STYLE) & (WS_MAXIMIZE | WS_MINIMIZE)))
            break;
        int32_t cx = wp->cx > 0 ? (int32_t)wp->cx : 0;
        int32_t cy = wp->cy > 0 ? (int32_t)wp->cy : 0;
        if (!mp_shape(hwnd, app, MP_LEAD_FIT, &cx, &cy) || (cx == wp->cx && cy == wp->cy))
            break;
        if (!(wp->flags & SWP_NOMOVE)) {
            wp->x += (int)(((int64_t)wp->cx - (int64_t)cx) / 2);
            wp->y += (int)(((int64_t)wp->cy - (int64_t)cy) / 2);
        }
        wp->cx = (int)cx;
        wp->cy = (int)cy;
        break;
    }
    case WM_SIZE:
        if (w_param != SIZE_MINIMIZED) {
            RECT line = {0, 0, LOWORD(l_param), min(mp_notice_height(mp_window_dpi(hwnd)), (int)HIWORD(l_param))};
            SetWindowPos(app->view, NULL, 0, line.bottom, line.right, HIWORD(l_param) - line.bottom,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            InvalidateRect(hwnd, &line, FALSE); /* centred, and worded to fit the width */
        }
        mp_sync_render(hwnd, app);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!mp_render_has_frame(app->render))
            FillRect(hdc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
        RECT line = {0, 0, 0, 0};
        GetClientRect(hwnd, &line);
        line.bottom = mp_notice_height(mp_window_dpi(hwnd));
        mp_notice_paint(&app->notice, hdc, line, mp_window_dpi(hwnd));
        EndPaint(hwnd, &ps);
        mp_render_redraw(app->render);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        mp_forward_click(hwnd, app, msg, l_param);
        return 0;
    case WM_ENDSESSION:
        if (w_param)
            mp_save_place(hwnd, app);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, MP_TIMER_REFRESH);
        mp_save_place(hwnd, app);
        mp_render_stop(app->render);
        app->render = NULL;
        PostQuitMessage(0);
        return 0;
    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        mp_app_cleanup(app);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, PWSTR cmd_line, int show)
{
    (void)prev;
    (void)cmd_line;

    /* Block DLL search-order hijacking when launched directly from Downloads\. */
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);

    MpApp app;
    ZeroMemory(&app, sizeof(app));
    app.selected = -1;

    mp_init_ini_path(&app);
    mp_ini_read_str(&app, L"monitor", app.selected_device, (DWORD)MP_COUNT(app.selected_device));
    BOOL saved_device = app.selected_device[0] != L'\0';

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = mp_wnd_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = MP_CLASS;
    if (!RegisterClassExW(&wc)) {
        mp_app_cleanup(&app);
        return 1;
    }

    WNDCLASSEXW view_wc;
    ZeroMemory(&view_wc, sizeof(view_wc));
    view_wc.cbSize = sizeof(view_wc);
    view_wc.lpfnWndProc = mp_view_proc;
    view_wc.hInstance = instance;
    view_wc.lpszClassName = MP_VIEW_CLASS;
    if (!RegisterClassExW(&view_wc)) {
        mp_app_cleanup(&app);
        return 1;
    }

    POINT pt = {0, 0};
    (void)GetCursorPos(&pt);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY), &mi))
        work = mi.rcWork;
    if (work.right <= work.left || work.bottom <= work.top) {
        work.left = 0;
        work.top = 0;
        work.right = 1024;
        work.bottom = 768;
    }

    UINT dpi = 96u;
    HDC screen = GetDC(NULL);
    if (screen) {
        int raw_dpi = GetDeviceCaps(screen, LOGPIXELSX);
        if (raw_dpi > 0)
            dpi = (UINT)raw_dpi;
        ReleaseDC(NULL, screen);
    }
    int w = MulDiv(640, (int)dpi, 96);
    int h = MulDiv(400, (int)dpi, 96);
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;

    HWND hwnd = CreateWindowExW(0, MP_CLASS, MP_TITLE, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, w, h, NULL, NULL, instance, &app);
    if (!hwnd) {
        mp_app_cleanup(&app);
        return 1;
    }

    RECT place = {0, 0, 0, 0};
    BOOL maximized = FALSE;
    if (mp_load_place(&app, &place, &maximized)) {
        WINDOWPLACEMENT wp;
        ZeroMemory(&wp, sizeof(wp));
        wp.length = sizeof(wp);
        if (GetWindowPlacement(hwnd, &wp)) {
            wp.rcNormalPosition = place;
            wp.showCmd = maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
            if (show == SW_SHOWMINIMIZED || show == SW_SHOWMINNOACTIVE || show == SW_MINIMIZE)
                wp.showCmd = (UINT)show;
            SetWindowPlacement(hwnd, &wp);
        } else {
            ShowWindow(hwnd, show);
        }
    } else {
        ShowWindow(hwnd, show);
    }
    UpdateWindow(hwnd);

    if (!saved_device)
        app.selected_device[0] = L'\0';
    mp_refresh_monitors(hwnd, &app);
    mp_update_title(hwnd, &app);
    mp_apply_shape(hwnd, &app);
    if (mp_ini_read_int(&app, L"topmost", 0))
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    mp_sync_render(hwnd, &app);
    mp_update_notice(hwnd, &app);

    MSG m;
    ZeroMemory(&m, sizeof(m));
    BOOL ret;
    while ((ret = GetMessageW(&m, NULL, 0, 0)) > 0) {
        if (mp_help_key(&m))
            continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    mp_app_cleanup(&app);
    return ret < 0 ? 1 : (int)m.wParam;
}
