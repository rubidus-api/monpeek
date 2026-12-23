#ifndef MONPEEK_RENDER_H
#define MONPEEK_RENDER_H

#include <windows.h>

/* The preview renderer: one thread that captures the shown monitor and draws it.
 *
 * Preferred path: DXGI Desktop Duplication, scaled by Direct3D 11 and presented
 * to `view`, a child window covering the preview area. Fallback path: GDI, drawn
 * on `parent` with the child hidden. A flip-model swap chain and GDI cannot
 * share one window, hence the child. Both DLLs are Windows components, loaded
 * from System32 at run time. */

/* Posted to the parent when the path changes: wParam 1 = show the child (GPU),
 * 0 = hide it (GDI). */
#define MP_WM_RENDER_MODE (WM_APP + 1)

typedef struct MpRender MpRender;

typedef struct {
    WCHAR device[CCHDEVICENAME]; /* GDI name of the shown monitor; empty = none */
    RECT monitor;
    int top;                /* where the preview area starts in the parent's client area */
    int client_w, client_h; /* size of the preview area */
    UINT dpi;
    BOOL visible;          /* shown and not minimized */
    BOOL covered;          /* fully behind other windows */
    BOOL on_shown_monitor; /* the window overlaps the monitor it shows */
} MpRenderView;

MpRender *mp_render_start(HWND parent, HWND view);

/* Publishes the state to draw. Cheap; wakes the thread only on a change. */
void mp_render_update(MpRender *r, const MpRenderView *v);

/* Draws again even if the monitor did not change. */
void mp_render_redraw(MpRender *r);

/* Rebuilds capture from scratch (display configuration changed). */
void mp_render_reset(MpRender *r);

/* TRUE once a frame has been drawn. */
BOOL mp_render_has_frame(const MpRender *r);

/* Stops the thread and frees everything. Call on the parent's thread before the
 * windows are destroyed. */
void mp_render_stop(MpRender *r);

#endif /* MONPEEK_RENDER_H */
