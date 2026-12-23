#include "monpeek_calc.h"

static int64_t mp_width(MpRect r)
{
    return (int64_t)r.right - (int64_t)r.left;
}

static int64_t mp_height(MpRect r)
{
    return (int64_t)r.bottom - (int64_t)r.top;
}

static int mp_valid_extent(int64_t extent)
{
    return extent > 0 && extent <= (int64_t)INT32_MAX;
}

MpRect mp_fit(MpRect area, int32_t src_w, int32_t src_h)
{
    MpRect out = {area.left, area.top, area.left, area.top};
    int64_t aw = mp_width(area);
    int64_t ah = mp_height(area);
    if (!mp_valid_extent(aw) || !mp_valid_extent(ah) || src_w <= 0 || src_h <= 0)
        return out;

    /* Compare aw/ah with src_w/src_h without division. Both operands are at
     * most INT32_MAX, so each uint64_t product is below 2^62. */
    uint64_t lhs = (uint64_t)aw * (uint64_t)src_h;
    uint64_t rhs = (uint64_t)ah * (uint64_t)src_w;
    int64_t w, h;
    if (lhs > rhs) {
        h = ah;
        w = (int64_t)(rhs / (uint64_t)src_h);
    } else {
        w = aw;
        h = (int64_t)(lhs / (uint64_t)src_w);
    }
    if (w < 1)
        w = 1;
    if (h < 1)
        h = 1;
    int64_t left = (int64_t)area.left + (aw - w) / 2;
    int64_t top = (int64_t)area.top + (ah - h) / 2;
    out.left = (int32_t)left;
    out.top = (int32_t)top;
    out.right = (int32_t)(left + w);
    out.bottom = (int32_t)(top + h);
    return out;
}

int mp_view_to_screen(MpRect view, MpRect mon, MpPoint pt, MpPoint *out)
{
    if (!out)
        return 0;
    int64_t vw = mp_width(view), vh = mp_height(view);
    int64_t mw = mp_width(mon), mh = mp_height(mon);
    if (!mp_valid_extent(vw) || !mp_valid_extent(vh) || !mp_valid_extent(mw) || !mp_valid_extent(mh))
        return 0;
    if (pt.x < view.left || pt.x >= view.right || pt.y < view.top || pt.y >= view.bottom)
        return 0;
    /* Pixel-centre formula: the last pixel stays on the monitor and a 1:1
     * preview maps each pixel to itself. With vw, mw <= INT32_MAX,
     * (2 * dx + 1) * mw < 2^63, fitting safely in uint64_t. */
    uint64_t dx = (uint64_t)((int64_t)pt.x - (int64_t)view.left);
    uint64_t dy = (uint64_t)((int64_t)pt.y - (int64_t)view.top);
    uint64_t ox = (dx * 2u + 1u) * (uint64_t)mw / ((uint64_t)vw * 2u);
    uint64_t oy = (dy * 2u + 1u) * (uint64_t)mh / ((uint64_t)vh * 2u);
    out->x = (int32_t)((int64_t)mon.left + (int64_t)ox);
    out->y = (int32_t)((int64_t)mon.top + (int64_t)oy);
    return 1;
}

int mp_screen_to_view(MpRect view, MpRect mon, MpPoint pt, MpPoint *out)
{
    if (!out)
        return 0;
    int64_t vw = mp_width(view), vh = mp_height(view);
    int64_t mw = mp_width(mon), mh = mp_height(mon);
    if (!mp_valid_extent(vw) || !mp_valid_extent(vh) || !mp_valid_extent(mw) || !mp_valid_extent(mh))
        return 0;
    if (pt.x < mon.left || pt.x >= mon.right || pt.y < mon.top || pt.y >= mon.bottom)
        return 0;
    uint64_t dx = (uint64_t)((int64_t)pt.x - (int64_t)mon.left);
    uint64_t dy = (uint64_t)((int64_t)pt.y - (int64_t)mon.top);
    uint64_t ox = dx * (uint64_t)vw / (uint64_t)mw;
    uint64_t oy = dy * (uint64_t)vh / (uint64_t)mh;
    out->x = (int32_t)((int64_t)view.left + (int64_t)ox);
    out->y = (int32_t)((int64_t)view.top + (int64_t)oy);
    return 1;
}

/* n * num / den, rounded to the nearest and clamped to [0, INT32_MAX]. */
static int32_t mp_scale_i32(int32_t n, int32_t num, int32_t den)
{
    if (n <= 0 || num <= 0 || den <= 0)
        return 0;
    uint64_t scaled = ((uint64_t)n * (uint64_t)num + (uint64_t)den / 2u) / (uint64_t)den;
    if (scaled > (uint64_t)INT32_MAX)
        return INT32_MAX;
    return (int32_t)scaled;
}

static uint64_t mp_abs_diff_u64(int32_t a, int32_t b)
{
    int64_t d = (int64_t)a - (int64_t)b;
    return d < 0 ? (uint64_t)(-d) : (uint64_t)d;
}

void mp_keep_ratio(int32_t src_w, int32_t src_h, int lead, int32_t min_w, int32_t min_h, int32_t *w, int32_t *h)
{
    if (src_w <= 0 || src_h <= 0 || !w || !h)
        return;
    int32_t lo_w = min_w > 0 ? min_w : 0;
    int32_t lo_h = min_h > 0 ? min_h : 0;
    int32_t cw = *w > 0 ? *w : 0;
    int32_t ch = *h > 0 ? *h : 0;
    switch (lead) {
    case MP_LEAD_WIDTH:
        ch = mp_scale_i32(cw, src_h, src_w);
        break;
    case MP_LEAD_HEIGHT:
        cw = mp_scale_i32(ch, src_w, src_h);
        break;
    default:
        if (mp_abs_diff_u64(ch, mp_scale_i32(cw, src_h, src_w)) <= 1u ||
            mp_abs_diff_u64(cw, mp_scale_i32(ch, src_w, src_h)) <= 1u)
            break; /* already in shape: rounding is not a change */
        if ((uint64_t)cw * (uint64_t)src_h > (uint64_t)ch * (uint64_t)src_w)
            cw = mp_scale_i32(ch, src_w, src_h);
        else
            ch = mp_scale_i32(cw, src_h, src_w);
        break;
    }
    if (cw < lo_w) {
        cw = lo_w;
        ch = mp_scale_i32(cw, src_h, src_w);
    }
    if (ch < lo_h) {
        ch = lo_h;
        cw = mp_scale_i32(ch, src_w, src_h);
    }
    *w = cw;
    *h = ch;
}

int mp_frame_interval_ms(int visible, int covered, int on_shown_monitor, int gpu)
{
    if (!visible)
        return -1;
    if (covered)
        return 1000;
    if (on_shown_monitor)
        return 66;
    return gpu ? 0 : 33;
}

void mp_rotation_uv(int rotation, float m[4], float off[2])
{
    static const float table[4][6] = {
        {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f},   /* identity */
        {0.0f, 1.0f, -1.0f, 0.0f, 0.0f, 1.0f},  /* 90 */
        {-1.0f, 0.0f, 0.0f, -1.0f, 1.0f, 1.0f}, /* 180 */
        {0.0f, -1.0f, 1.0f, 0.0f, 1.0f, 0.0f},  /* 270 */
    };
    int row = (rotation >= 2 && rotation <= 4) ? rotation - 1 : 0;
    for (int i = 0; i < 4; ++i)
        m[i] = table[row][i];
    off[0] = table[row][4];
    off[1] = table[row][5];
}

float mp_sample_spread(int32_t view, int32_t src)
{
    if (view <= 0 || src <= 0 || view >= src)
        return 0.0f;
    return 1.0f - (float)view / (float)src;
}

int mp_way_to(MpRect from, MpRect to)
{
    if (to.right <= from.left)
        return MP_WAY_LEFT;
    if (to.left >= from.right)
        return MP_WAY_RIGHT;
    if (to.bottom <= from.top)
        return MP_WAY_UP;
    if (to.top >= from.bottom)
        return MP_WAY_DOWN;
    return MP_WAY_NONE;
}
