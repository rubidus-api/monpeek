#include "monpeek_calc.h"

static long mp_width(MpRect r)
{
    return r.right - r.left;
}

static long mp_height(MpRect r)
{
    return r.bottom - r.top;
}

MpRect mp_fit(MpRect area, long src_w, long src_h)
{
    MpRect out = {area.left, area.top, area.left, area.top};
    long aw = mp_width(area);
    long ah = mp_height(area);
    if (aw <= 0 || ah <= 0 || src_w <= 0 || src_h <= 0)
        return out;

    /* Compare aw/ah with src_w/src_h without division: wider than the source
     * means bars left and right, else bars above and below. */
    long long lhs = (long long)aw * src_h;
    long long rhs = (long long)ah * src_w;
    long w, h;
    if (lhs > rhs) {
        h = ah;
        w = (long)(rhs / src_h);
    } else {
        w = aw;
        h = (long)(lhs / src_w);
    }
    if (w < 1)
        w = 1;
    if (h < 1)
        h = 1;
    out.left = area.left + (aw - w) / 2;
    out.top = area.top + (ah - h) / 2;
    out.right = out.left + w;
    out.bottom = out.top + h;
    return out;
}

int mp_view_to_screen(MpRect view, MpRect mon, MpPoint pt, MpPoint *out)
{
    long vw = mp_width(view), vh = mp_height(view);
    long mw = mp_width(mon), mh = mp_height(mon);
    if (vw <= 0 || vh <= 0 || mw <= 0 || mh <= 0 || !out)
        return 0;
    if (pt.x < view.left || pt.x >= view.right || pt.y < view.top || pt.y >= view.bottom)
        return 0;
    /* The centre of the preview pixel, so the last pixel stays on the monitor
     * and a 1:1 preview maps each pixel to itself. */
    out->x = mon.left + (long)(((long long)(pt.x - view.left) * 2 + 1) * mw / ((long long)vw * 2));
    out->y = mon.top + (long)(((long long)(pt.y - view.top) * 2 + 1) * mh / ((long long)vh * 2));
    return 1;
}

int mp_screen_to_view(MpRect view, MpRect mon, MpPoint pt, MpPoint *out)
{
    long vw = mp_width(view), vh = mp_height(view);
    long mw = mp_width(mon), mh = mp_height(mon);
    if (vw <= 0 || vh <= 0 || mw <= 0 || mh <= 0 || !out)
        return 0;
    if (pt.x < mon.left || pt.x >= mon.right || pt.y < mon.top || pt.y >= mon.bottom)
        return 0;
    out->x = view.left + (long)((long long)(pt.x - mon.left) * vw / mw);
    out->y = view.top + (long)((long long)(pt.y - mon.top) * vh / mh);
    return 1;
}

/* n * num / den, rounded to the nearest. */
static long mp_scale(long n, long num, long den)
{
    return (long)(((long long)n * num + den / 2) / den);
}

static long mp_diff(long a, long b)
{
    return a > b ? a - b : b - a;
}

void mp_keep_ratio(long src_w, long src_h, int lead, long min_w, long min_h, long *w, long *h)
{
    if (src_w <= 0 || src_h <= 0)
        return;
    long cw = *w > 0 ? *w : 0;
    long ch = *h > 0 ? *h : 0;
    switch (lead) {
    case MP_LEAD_WIDTH:
        ch = mp_scale(cw, src_h, src_w);
        break;
    case MP_LEAD_HEIGHT:
        cw = mp_scale(ch, src_w, src_h);
        break;
    default:
        if (mp_diff(ch, mp_scale(cw, src_h, src_w)) <= 1 || mp_diff(cw, mp_scale(ch, src_w, src_h)) <= 1)
            break; /* already in shape: rounding is not a change */
        if ((long long)cw * src_h > (long long)ch * src_w)
            cw = mp_scale(ch, src_w, src_h);
        else
            ch = mp_scale(cw, src_h, src_w);
        break;
    }
    if (cw < min_w) {
        cw = min_w;
        ch = mp_scale(cw, src_h, src_w);
    }
    if (ch < min_h) {
        ch = min_h;
        cw = mp_scale(ch, src_w, src_h);
    }
    *w = cw;
    *h = ch;
}
