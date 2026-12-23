#ifndef MONPEEK_NOTICE_H
#define MONPEEK_NOTICE_H

#include <windows.h>

/* The line above the preview. The crosshair looks like a pointer inside the
 * window, so this says where the real one is and how to bring it back. */

typedef enum {
    MP_NOTICE_NONE,
    MP_NOTICE_OWN,   /* the window is on the shown monitor: clicks do nothing */
    MP_NOTICE_CLICK, /* a click moves the pointer to the shown monitor */
    MP_NOTICE_AWAY   /* the pointer is on the shown monitor */
} MpNoticeKind;

typedef struct {
    MpNoticeKind kind;
    int number; /* shown monitor, as in the menu */
    int way;    /* MP_WAY_*: from the shown monitor back to this window's */
} MpNotice;

typedef struct {
    MpNotice now;
    HFONT font;
    UINT dpi; /* what font was made for */
} MpNoticeLine;

int mp_notice_height(UINT dpi);

/* Stores the notice; TRUE when it differs from the one before. */
BOOL mp_notice_set(MpNoticeLine *line, MpNotice notice);

/* Fills area, choosing the longest wording that fits its width. */
void mp_notice_paint(MpNoticeLine *line, HDC dc, RECT area, UINT dpi);

void mp_notice_free(MpNoticeLine *line);

#endif /* MONPEEK_NOTICE_H */
