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
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif

#include <windows.h>

#include "monpeek_help.h"

/* Top: name, version, copyright, and each link with Copy and Open buttons.
 * Below: the instructions in a read-only edit control, which wraps to the
 * window. mp_help_layout places everything again whenever the size changes.
 * shell32.dll is a Windows component, loaded from System32 on the first Open. */

#define MP_HELP_CLASS L"monpeek_help_class"
#define MP_COPIED_MS 1500

enum {
    MP_ID_TEXT = 1,
    MP_ID_NAME,
    MP_ID_COPYRIGHT,
    MP_ID_LABEL = 10, /* + link index; also for the next three */
    MP_ID_URL = 20,
    MP_ID_COPY = 30,
    MP_ID_OPEN = 40
};

enum { MP_LINKS = 2 };

static const WCHAR *const mp_urls[MP_LINKS] = {L"https://rubidus-api.github.io/monpeek/",
                                               L"https://github.com/rubidus-api/monpeek"};

typedef struct {
    HFONT font, title_font;
    BOOL korean;
} MpHelp;

typedef HINSTANCE(WINAPI *MpShellExecute)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);

static const WCHAR mp_help_en[] =
    L"A live preview of another monitor. Watch and control a projector, TV or second display without looking away "
    L"from your main screen.\r\n\r\n"
    L"[Getting started]\r\n"
    L"1. Set Windows to extend the desktop to the other monitor.\r\n"
    L"2. Right-click MonPeek's title bar and pick the monitor to show.\r\n"
    L"3. Click in the preview. The mouse pointer jumps to that spot on the other monitor and clicks there.\r\n"
    L"4. Keep moving the mouse while watching the crosshair in the preview.\r\n"
    L"5. The real pointer is now on the other monitor; the crosshair only shows where. To come back, keep moving the "
    L"mouse the way the line above the preview says.\r\n\r\n"
    L"[Crosshair colors]\r\n"
    L"Red: no button. Green: left button. Blue: right button. Yellow: middle button.\r\n\r\n"
    L"[Menu and keys]\r\n"
    L"Right-click the title bar, or press Shift+F10 or the menu key: choose a monitor, Always on Top, Help, Exit.\r\n"
    L"F1: this help. Esc: close it.\r\n\r\n"
    L"[Good to know]\r\n"
    L"Clicks do nothing while MonPeek is on the monitor it is showing. Move it to another monitor.\r\n"
    L"Copy-protected video may look black, because Windows blocks its capture.\r\n"
    L"Settings are kept in monpeek.ini, in the same folder as the program.";

static const WCHAR mp_help_ko[] =
    L"다른 모니터의 화면을 실시간으로 보여 주는 프로그램입니다. 메인 모니터만 보면서 프로젝터, TV, 서브 모니터를 "
    L"확인하고 조작할 수 있습니다.\r\n\r\n"
    L"[사용법]\r\n"
    L"1. Windows 디스플레이 설정에서 다른 모니터를 '확장'으로 연결합니다.\r\n"
    L"2. MonPeek 제목줄을 오른쪽 클릭해 보여 줄 모니터를 고릅니다.\r\n"
    L"3. 미리보기를 클릭하면 마우스 포인터가 그 모니터의 같은 위치로 이동해 클릭합니다.\r\n"
    L"4. 이어서 미리보기의 십자 표시를 보면서 마우스를 움직이면 됩니다.\r\n"
    L"5. 이때 실제 커서는 다른 모니터에 있고, 십자는 그 위치만 보여 줍니다. 돌아오려면 미리보기 위쪽 안내줄에 나온 "
    L"방향으로 마우스를 계속 움직이세요.\r\n\r\n"
    L"[십자 표시 색]\r\n"
    L"빨강: 버튼을 누르지 않음, 초록: 왼쪽 버튼, 파랑: 오른쪽 버튼, 노랑: 가운데 버튼\r\n\r\n"
    L"[메뉴와 단축키]\r\n"
    L"제목줄 오른쪽 클릭, Shift+F10 또는 메뉴 키: 모니터 선택, 항상 위(Always on Top), 도움말(Help), 종료(Exit)\r\n"
    L"F1: 이 도움말 열기, Esc: 도움말 닫기\r\n\r\n"
    L"[알아 두기]\r\n"
    L"MonPeek 창이 보여 주는 모니터 위에 있으면 클릭해도 동작하지 않습니다. 창을 다른 모니터로 옮겨 주세요.\r\n"
    L"저작권 보호 영상은 Windows가 캡처를 막아 검게 보일 수 있습니다.\r\n"
    L"설정은 실행 파일과 같은 폴더의 monpeek.ini에 저장됩니다.";

BOOL mp_ui_korean(void)
{
#ifdef MP_HELP_ENGLISH
    return FALSE; /* test builds only */
#else
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN;
#endif
}

/* ---- the buttons --------------------------------------------------------- */

static void mp_help_open(HWND hwnd, const WCHAR *url)
{
    HMODULE shell = GetModuleHandleW(L"shell32.dll");
    if (!shell)
        shell = LoadLibraryExW(L"shell32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    MpShellExecute run = shell ? (MpShellExecute)(void (*)(void))GetProcAddress(shell, "ShellExecuteW") : NULL;
    if (!run || (INT_PTR)run(hwnd, L"open", url, NULL, NULL, SW_SHOWNORMAL) <= 32)
        MessageBeep(MB_ICONWARNING);
}

static BOOL mp_help_copy(HWND hwnd, const WCHAR *text)
{
    size_t bytes = ((size_t)lstrlenW(text) + 1u) * sizeof(WCHAR);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    WCHAR *p = mem ? (WCHAR *)GlobalLock(mem) : NULL;
    if (!p) {
        if (mem)
            GlobalFree(mem);
        return FALSE;
    }
    CopyMemory(p, text, bytes);
    GlobalUnlock(mem);
    BOOL ok = FALSE;
    if (OpenClipboard(hwnd)) {
        EmptyClipboard();
        ok = SetClipboardData(CF_UNICODETEXT, mem) != NULL; /* owns mem on success */
        CloseClipboard();
    }
    if (!ok)
        GlobalFree(mem);
    return ok;
}

static void mp_help_command(HWND hwnd, const MpHelp *help, int id)
{
    for (int i = 0; i < MP_LINKS; ++i) {
        if (id == MP_ID_OPEN + i) {
            mp_help_open(hwnd, mp_urls[i]);
        } else if (id == MP_ID_COPY + i) {
            if (mp_help_copy(hwnd, mp_urls[i])) {
                SetDlgItemTextW(hwnd, id, help->korean ? L"복사됨" : L"Copied");
                SetTimer(hwnd, (UINT_PTR)id, MP_COPIED_MS, NULL);
            } else {
                MessageBeep(MB_ICONWARNING);
            }
        }
    }
}

/* ---- layout -------------------------------------------------------------- */

static SIZE mp_help_measure(HWND hwnd, int id)
{
    WCHAR text[128];
    SIZE size = {0, 0};
    HWND item = GetDlgItem(hwnd, id);
    int len = GetWindowTextW(item, text, ARRAYSIZE(text));
    HDC dc = GetDC(item);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(item, WM_GETFONT, 0, 0));
        GetTextExtentPoint32W(dc, text, len, &size);
        SelectObject(dc, old);
        ReleaseDC(item, dc);
    }
    return size;
}

static void mp_help_place(HWND hwnd, int id, int x, int y, int w, int h)
{
    SetWindowPos(GetDlgItem(hwnd, id), NULL, x, y, max(w, 0), max(h, 0),
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}

static void mp_help_layout(HWND hwnd)
{
    RECT rc;
    if (!GetDlgItem(hwnd, MP_ID_TEXT) || !GetClientRect(hwnd, &rc))
        return;
    int dpi = (int)GetDpiForWindow(hwnd);
    int pad = MulDiv(14, dpi, 96), gap = MulDiv(6, dpi, 96);
    int width = rc.right - pad * 2, y = pad;

    SIZE name = mp_help_measure(hwnd, MP_ID_NAME), line = mp_help_measure(hwnd, MP_ID_COPYRIGHT);
    mp_help_place(hwnd, MP_ID_NAME, pad, y, width, name.cy);
    y += name.cy + gap / 2;
    mp_help_place(hwnd, MP_ID_COPYRIGHT, pad, y, width, line.cy);
    y += line.cy + gap * 2;

    int label_w = 0, url_w = 0;
    for (int i = 0; i < MP_LINKS; ++i) {
        label_w = max(label_w, (int)mp_help_measure(hwnd, MP_ID_LABEL + i).cx);
        url_w = max(url_w, (int)mp_help_measure(hwnd, MP_ID_URL + i).cx);
    }
    int button_w = MulDiv(72, dpi, 96), button_h = line.cy + MulDiv(10, dpi, 96);
    int url_x = pad + label_w + gap * 2;
    /* The buttons follow the address, or go under it when the window is narrow. */
    BOOL one_row = url_x + url_w + gap * 2 + button_w * 2 + gap <= rc.right - pad;
    for (int i = 0; i < MP_LINKS; ++i) {
        int text_y = one_row ? y + (button_h - line.cy) / 2 : y;
        int button_x = one_row ? url_x + url_w + gap * 2 : url_x;
        mp_help_place(hwnd, MP_ID_LABEL + i, pad, text_y, label_w, line.cy);
        mp_help_place(hwnd, MP_ID_URL + i, url_x, text_y, one_row ? url_w : rc.right - pad - url_x, line.cy);
        if (!one_row)
            y += line.cy + gap / 2;
        mp_help_place(hwnd, MP_ID_COPY + i, button_x, y, button_w, button_h);
        mp_help_place(hwnd, MP_ID_OPEN + i, button_x + button_w + gap, y, button_w, button_h);
        y += button_h + gap;
    }
    y += gap;
    mp_help_place(hwnd, MP_ID_TEXT, pad, y, width, rc.bottom - pad - y);
    /* Controls pass over each other on the way to their places. */
    RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

static void mp_help_fonts(HWND hwnd, MpHelp *help)
{
    UINT dpi = GetDpiForWindow(hwnd);
    NONCLIENTMETRICSW m;
    ZeroMemory(&m, sizeof(m));
    m.cbSize = sizeof(m);
    if (!SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(m), &m, 0, dpi))
        return;
    HFONT old = help->font, old_title = help->title_font;
    m.lfMessageFont.lfHeight = -MulDiv(10, (int)dpi, 72);
    help->font = CreateFontIndirectW(&m.lfMessageFont);
    m.lfMessageFont.lfHeight = -MulDiv(16, (int)dpi, 72);
    m.lfMessageFont.lfWeight = FW_BOLD;
    help->title_font = CreateFontIndirectW(&m.lfMessageFont);
    for (HWND c = GetWindow(hwnd, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        SendMessageW(c, WM_SETFONT, (WPARAM)(GetDlgCtrlID(c) == MP_ID_NAME ? help->title_font : help->font), TRUE);
    if (old)
        DeleteObject(old);
    if (old_title)
        DeleteObject(old_title);
}

/* ---- the window ---------------------------------------------------------- */

static HWND mp_help_add(HWND hwnd, const WCHAR *cls, const WCHAR *text, DWORD style, int id)
{
    return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE), NULL);
}

static BOOL mp_help_create(HWND hwnd)
{
    MpHelp *help = (MpHelp *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*help));
    if (!help)
        return FALSE;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)help); /* freed in WM_NCDESTROY */
    help->korean = mp_ui_korean();

    WCHAR version[32] = L"", name[64];
    LoadStringW((HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE), MP_IDS_VERSION, version, ARRAYSIZE(version));
    lstrcpynW(name, help->korean ? L"MonPeek(몬픽) " : L"MonPeek ", ARRAYSIZE(name) - ARRAYSIZE(version));
    lstrcatW(name, version);

    const WCHAR *labels[MP_LINKS] = {help->korean ? L"홈페이지" : L"Homepage", help->korean ? L"깃허브" : L"GitHub"};
    const DWORD text_style = SS_LEFTNOWORDWRAP | SS_NOPREFIX;
    BOOL ok = mp_help_add(hwnd, L"STATIC", name, text_style, MP_ID_NAME) != NULL;
    ok = ok && mp_help_add(hwnd, L"STATIC", L"Copyright (c) 2026 rubidus-api. MIT License.", text_style,
                           MP_ID_COPYRIGHT);
    for (int i = 0; ok && i < MP_LINKS; ++i) {
        ok = mp_help_add(hwnd, L"STATIC", labels[i], text_style, MP_ID_LABEL + i) &&
             mp_help_add(hwnd, L"STATIC", mp_urls[i], text_style, MP_ID_URL + i) &&
             mp_help_add(hwnd, L"BUTTON", help->korean ? L"복사" : L"Copy", WS_TABSTOP, MP_ID_COPY + i) &&
             mp_help_add(hwnd, L"BUTTON", help->korean ? L"열기" : L"Open", WS_TABSTOP, MP_ID_OPEN + i);
    }
    ok = ok && mp_help_add(hwnd, L"EDIT", help->korean ? mp_help_ko : mp_help_en,
                           WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY, MP_ID_TEXT);
    if (ok) {
        mp_help_fonts(hwnd, help);
        mp_help_layout(hwnd);
    }
    return ok;
}

static LRESULT CALLBACK mp_help_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    MpHelp *help = (MpHelp *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE:
        return mp_help_create(hwnd) ? 0 : -1;
    case WM_SIZE:
        mp_help_layout(hwnd);
        return 0;
    case WM_SETFOCUS:
        SetFocus(GetDlgItem(hwnd, MP_ID_TEXT));
        return 0;
    case WM_GETMINMAXINFO: {
        int dpi = (int)GetDpiForWindow(hwnd);
        ((MINMAXINFO *)l_param)->ptMinTrackSize.x = MulDiv(380, dpi, 96);
        ((MINMAXINFO *)l_param)->ptMinTrackSize.y = MulDiv(340, dpi, 96);
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)l_param;
        if (help)
            mp_help_fonts(hwnd, help);
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        mp_help_layout(hwnd);
        return 0;
    }
    case WM_CTLCOLORSTATIC: /* the labels and the read-only edit control */
        SetTextColor((HDC)w_param, GetSysColor(COLOR_WINDOWTEXT));
        SetBkColor((HDC)w_param, GetSysColor(COLOR_WINDOW));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_COMMAND:
        if (help && HIWORD(w_param) == BN_CLICKED)
            mp_help_command(hwnd, help, LOWORD(w_param));
        return 0;
    case WM_TIMER:
        KillTimer(hwnd, w_param);
        if (help)
            SetDlgItemTextW(hwnd, (int)w_param, help->korean ? L"복사" : L"Copy");
        return 0;
    case WM_HELP:
        return TRUE; /* already here */
    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        if (help) {
            if (help->font)
                DeleteObject(help->font);
            if (help->title_font)
                DeleteObject(help->title_font);
            HeapFree(GetProcessHeap(), 0, help);
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}

BOOL mp_help_key(const MSG *m)
{
    WCHAR cls[32];
    if (m->message != WM_KEYDOWN)
        return FALSE;
    HWND root = GetAncestor(m->hwnd, GA_ROOT);
    if (!root || !GetClassNameW(root, cls, ARRAYSIZE(cls)) || lstrcmpW(cls, MP_HELP_CLASS))
        return FALSE;
    if (m->wParam == VK_ESCAPE) {
        PostMessageW(root, WM_CLOSE, 0, 0);
        return TRUE;
    }
    if (m->wParam == VK_TAB) {
        SetFocus(GetNextDlgTabItem(root, m->hwnd, GetKeyState(VK_SHIFT) < 0));
        return TRUE;
    }
    if (m->wParam == VK_RETURN && GetDlgCtrlID(m->hwnd) >= MP_ID_COPY) {
        SendMessageW(m->hwnd, BM_CLICK, 0, 0);
        return TRUE;
    }
    return FALSE;
}

static HWND mp_help_find(HWND owner)
{
    HWND h = NULL;
    while ((h = FindWindowExW(NULL, h, MP_HELP_CLASS, NULL)) != NULL) {
        if (GetWindow(h, GW_OWNER) == owner)
            return h;
    }
    return NULL;
}

void mp_help_show(HWND owner)
{
    HWND hwnd = mp_help_find(owner);
    if (hwnd) {
        if (IsIconic(hwnd))
            ShowWindow(hwnd, SW_RESTORE);
        SetForegroundWindow(hwnd);
        return;
    }
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(owner, GWLP_HINSTANCE);
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    if (!GetClassInfoExW(inst, MP_HELP_CLASS, &wc)) {
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = mp_help_proc;
        wc.hInstance = inst;
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = MP_HELP_CLASS;
        RegisterClassExW(&wc);
    }

    /* Centred on the preview, inside that monitor's work area. */
    RECT o = {0, 0, 0, 0};
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetWindowRect(owner, &o);
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi);
    int dpi = (int)GetDpiForWindow(owner);
    int work_w = mi.rcWork.right - mi.rcWork.left, work_h = mi.rcWork.bottom - mi.rcWork.top;
    int w = min(MulDiv(560, dpi, 96), work_w), h = min(MulDiv(640, dpi, 96), work_h);
    int x = o.left + (o.right - o.left - w) / 2, y = o.top + (o.bottom - o.top - h) / 2;
    x = max(mi.rcWork.left, min(x, mi.rcWork.right - w));
    y = max(mi.rcWork.top, min(y, mi.rcWork.bottom - h));

    DWORD top = (DWORD)GetWindowLongPtrW(owner, GWL_EXSTYLE) & WS_EX_TOPMOST;
    BOOL korean = mp_ui_korean();
    hwnd = CreateWindowExW(top, MP_HELP_CLASS, korean ? L"MonPeek 도움말" : L"MonPeek Help",
                           (WS_OVERLAPPEDWINDOW & ~WS_MINIMIZEBOX) | WS_CLIPCHILDREN, x, y, w, h, owner, NULL, inst, NULL);
    if (!hwnd)
        return;
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
}
