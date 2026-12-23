#ifndef MONPEEK_CALC_H
#define MONPEEK_CALC_H

#include <stdint.h>

/* MonPeek geometry, free of Win32 so host tests can run it: where the preview
 * sits in the window, and how a point maps between the preview and the monitor
 * it shows. Coordinates use fixed-width 32-bit integers matching Win32 RECT /
 * POINT across LLP64 (Windows) and LP64 (Linux/macOS host tests). Rectangles
 * are half-open: right and bottom are one past the last pixel. */

typedef struct {
    int32_t left, top, right, bottom;
} MpRect;

typedef struct {
    int32_t x, y;
} MpPoint;

/* The largest rectangle with the source's aspect ratio that fits in the area,
 * centred; the rest of the area is the letterbox. An empty area, an oversized
 * span (> INT32_MAX), or an empty source gives an empty rectangle at the area's
 * top-left. */
MpRect mp_fit(MpRect area, int32_t src_w, int32_t src_h);

/* A point on the preview to the same place on the monitor. Returns 0, leaving
 * *out alone, when out is NULL, dimensions are invalid, or the point is outside
 * the preview (the letterbox included). */
int mp_view_to_screen(MpRect view, MpRect mon, MpPoint pt, MpPoint *out);

/* A point on the screen to the preview. Returns 0 when out is NULL, dimensions
 * are invalid, or the point is not on the monitor. */
int mp_screen_to_view(MpRect view, MpRect mon, MpPoint pt, MpPoint *out);

/* Which side of a size leads when it is brought to the source's shape. */
enum { MP_LEAD_FIT = 0, MP_LEAD_WIDTH = 1, MP_LEAD_HEIGHT = 2 };

/* Brings *w x *h (a client size) to the source's shape. MP_LEAD_FIT takes the
 * largest such size inside it, but keeps a size already within a pixel of the
 * shape as it is; MP_LEAD_WIDTH keeps *w, MP_LEAD_HEIGHT keeps *h. The result
 * is then grown, still in shape, to at least min_w x min_h (clamped to >= 0).
 * An empty source or NULL w/h leaves the size alone. */
void mp_keep_ratio(int32_t src_w, int32_t src_h, int lead, int32_t min_w, int32_t min_h, int32_t *w, int32_t *h);

/* The side of `from` on which `to` lies; MP_WAY_NONE when they overlap. */
enum { MP_WAY_NONE = 0, MP_WAY_LEFT, MP_WAY_RIGHT, MP_WAY_UP, MP_WAY_DOWN };
int mp_way_to(MpRect from, MpRect to);

/* Milliseconds between frames: -1 draws nothing (hidden or minimized), 0 follows
 * the display. A window on the monitor it shows is capped, since each frame it
 * presents changes that monitor again. */
int mp_frame_interval_ms(int visible, int covered, int on_shown_monitor, int gpu);

/* Maps desktop coordinates (u, v in 0..1) into the captured image, which is
 * stored unrotated: x = m[0]*u + m[1]*v + off[0], y = m[2]*u + m[3]*v + off[1].
 * rotation is a DXGI_MODE_ROTATION value; unknown ones mean no rotation. */
void mp_rotation_uv(int rotation, float m[4], float off[2]);

/* How much of a preview pixel the scaler's samples span along one axis. Bilinear
 * sampling already covers one source pixel, so this is 0 at 1:1 and above. */
float mp_sample_spread(int32_t view, int32_t src);

#endif /* MONPEEK_CALC_H */
