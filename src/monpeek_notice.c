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

#include <wchar.h>
#include <windows.h>

#include "monpeek_calc.h"
#include "monpeek_help.h"
#include "monpeek_notice.h"

#define MP_NOTICE_H 26 /* at 96 DPI */
#define MP_WORDINGS 3
#define MP_NOTICE_CCH 160

typedef struct {
    const WCHAR *text[MP_WORDINGS]; /* longest first; %d = monitor, %ls = way */
} MpWording;

enum { MP_SAY_OWN, MP_SAY_CLICK, MP_SAY_AWAY, MP_SAY_AWAY_BACK, MP_SAY_COUNT };

static const MpWording mp_say_en[MP_SAY_COUNT] = {
    {{L"This window is on monitor %d, so clicks do nothing. Move it to another monitor.",
      L"Clicks do nothing: this window is on monitor %d", L"Monitor %d (no clicks)"}},
    {{L"Click the preview to move the mouse pointer to that spot on monitor %d.",
      L"Click: the pointer goes to monitor %d", L"Click: go to monitor %d"}},
    {{L"The real pointer is on monitor %d. Only its position is shown here.", L"The real pointer is on monitor %d",
      L"Pointer: monitor %d"}},
    {{L"The real pointer is on monitor %d, not here. To come back, keep moving the mouse %ls.",
      L"Pointer is on monitor %d. Move %ls to come back.", L"On monitor %d, go %ls"}},
};

static const MpWording mp_say_ko[MP_SAY_COUNT] = {
    {{L"이 창이 모니터 %d 위에 있어 클릭해도 커서가 이동하지 않습니다. 창을 다른 모니터로 옮기세요.",
      L"이 창이 모니터 %d 위에 있어 클릭해도 이동하지 않습니다", L"모니터 %d (클릭 안 됨)"}},
    {{L"미리보기를 클릭하면 마우스 커서가 모니터 %d의 그 위치로 이동합니다.", L"클릭하면 커서가 모니터 %d번으로 이동합니다",
      L"클릭: 모니터 %d번으로"}},
    {{L"실제 커서는 모니터 %d에 있습니다. 여기에는 위치만 표시됩니다.", L"실제 커서는 모니터 %d에 있습니다",
      L"커서: 모니터 %d"}},
    {{L"실제 커서는 모니터 %d에 있고 여기에는 위치만 표시됩니다. 돌아오려면 마우스를 %ls 계속 움직이세요.",
      L"실제 커서는 모니터 %d에 있습니다. 마우스를 %ls 움직이면 돌아옵니다.", L"커서: 모니터 %d, %ls 복귀"}},
};

static const WCHAR *const mp_way_en[] = {L"", L"left", L"right", L"up", L"down"};
static const WCHAR *const mp_way_ko[] = {L"", L"왼쪽으로", L"오른쪽으로", L"위로", L"아래로"};

int mp_notice_height(UINT dpi)
{
    return MulDiv(MP_NOTICE_H, (int)dpi, 96);
}

BOOL mp_notice_set(MpNoticeLine *line, MpNotice notice)
{
    BOOL changed =
        notice.kind != line->now.kind || notice.number != line->now.number || notice.way != line->now.way;
    line->now = notice;
    return changed;
}

static void mp_notice_font(MpNoticeLine *line, UINT dpi)
{
    if (line->font && line->dpi == dpi)
        return;
    NONCLIENTMETRICSW m;
    ZeroMemory(&m, sizeof(m));
    m.cbSize = sizeof(m);
    if (!SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(m), &m, 0, dpi))
        return;
    HFONT font = CreateFontIndirectW(&m.lfMessageFont);
    if (!font)
        return;
    mp_notice_free(line);
    line->font = font;
    line->dpi = dpi;
}

void mp_notice_paint(MpNoticeLine *line, HDC dc, RECT area, UINT dpi)
{
    /* Amber when the pointer is away, the case people miss. */
    BOOL away = line->now.kind == MP_NOTICE_AWAY;
    SetDCBrushColor(dc, away ? RGB(255, 193, 7) : RGB(38, 50, 56));
    FillRect(dc, &area, (HBRUSH)GetStockObject(DC_BRUSH));
    if (line->now.kind == MP_NOTICE_NONE)
        return;

    int say = line->now.kind == MP_NOTICE_OWN     ? MP_SAY_OWN
              : line->now.kind == MP_NOTICE_CLICK ? MP_SAY_CLICK
              : line->now.way == MP_WAY_NONE      ? MP_SAY_AWAY
                                                  : MP_SAY_AWAY_BACK;
    BOOL korean = mp_ui_korean();
    const MpWording *wording = korean ? &mp_say_ko[say] : &mp_say_en[say];
    const WCHAR *way = korean ? mp_way_ko[line->now.way] : mp_way_en[line->now.way];

    mp_notice_font(line, dpi);
    HGDIOBJ old = SelectObject(dc, line->font ? (HGDIOBJ)line->font : GetStockObject(DEFAULT_GUI_FONT));
    InflateRect(&area, -MulDiv(8, (int)dpi, 96), 0);
    WCHAR text[MP_NOTICE_CCH] = L"";
    for (int i = 0; i < MP_WORDINGS; ++i) {
        SIZE size;
        /* Wordings without %ls leave the last argument unused. */
        (void)swprintf(text, MP_NOTICE_CCH, wording->text[i], line->now.number, way);
        text[MP_NOTICE_CCH - 1] = L'\0';
        if (GetTextExtentPoint32W(dc, text, lstrlenW(text), &size) && size.cx <= area.right - area.left)
            break;
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, away ? RGB(0, 0, 0) : RGB(255, 255, 255));
    DrawTextW(dc, text, -1, &area, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

void mp_notice_free(MpNoticeLine *line)
{
    if (line->font)
        DeleteObject(line->font);
    line->font = NULL;
    line->dpi = 0;
}
