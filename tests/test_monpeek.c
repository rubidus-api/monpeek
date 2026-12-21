/* Host-native test for MonPeek's geometry: the letterboxed preview, the two
 * point mappings, and aspect-ratio sizing. The unit is included directly so a
 * plain host gcc needs no extra link step. */
#include <stdio.h>

#include "src/monpeek_calc.c"

static int failures = 0;

static void expect(int cond, const char *what)
{
    if (!cond) {
        printf("[FAIL] %s\n", what);
        failures++;
    }
}

static MpRect rect(long l, long t, long r, long b)
{
    MpRect x = {l, t, r, b};
    return x;
}

static MpPoint pt(long x, long y)
{
    MpPoint p = {x, y};
    return p;
}

static int rect_is(MpRect a, long l, long t, long r, long b)
{
    return a.left == l && a.top == t && a.right == r && a.bottom == b;
}

int main(void)
{
    MpPoint out;

    /* Fit: same ratio fills; wider area gets side bars; taller area top/bottom bars. */
    expect(rect_is(mp_fit(rect(0, 0, 640, 360), 1920, 1080), 0, 0, 640, 360), "fit: same ratio fills");
    expect(rect_is(mp_fit(rect(0, 0, 800, 360), 1920, 1080), 80, 0, 720, 360), "fit: side bars, centred");
    expect(rect_is(mp_fit(rect(0, 0, 640, 500), 1920, 1080), 0, 70, 640, 430), "fit: top and bottom bars");
    expect(rect_is(mp_fit(rect(10, 20, 650, 380), 1920, 1080), 10, 20, 650, 380), "fit: offset area kept");
    /* A portrait monitor in a landscape window. */
    expect(rect_is(mp_fit(rect(0, 0, 800, 600), 1080, 1920), 231, 0, 568, 600), "fit: portrait source");
    expect(rect_is(mp_fit(rect(0, 0, 0, 600), 1920, 1080), 0, 0, 0, 0), "fit: empty area");
    expect(rect_is(mp_fit(rect(5, 5, 100, 100), 0, 1080), 5, 5, 5, 5), "fit: empty source");

    /* View to screen: a monitor to the right of the primary one, preview at half size. */
    MpRect mon = rect(1920, 0, 3840, 1080);
    MpRect view = rect(0, 0, 960, 540);
    expect(mp_view_to_screen(view, mon, pt(0, 0), &out) && out.x == 1921 && out.y == 1,
           "view->screen: top-left pixel lands inside the monitor");
    expect(mp_view_to_screen(view, mon, pt(959, 539), &out) && out.x == 3839 && out.y == 1079,
           "view->screen: last pixel stays on the monitor");
    expect(mp_view_to_screen(view, mon, pt(480, 270), &out) && out.x == 2881 && out.y == 541,
           "view->screen: centre to centre");
    out = pt(-7, -7);
    expect(!mp_view_to_screen(view, mon, pt(960, 10), &out) && out.x == -7, "view->screen: right edge is outside");
    expect(!mp_view_to_screen(rect(80, 0, 720, 360), mon, pt(40, 100), &out), "view->screen: letterbox is outside");
    /* 1:1 maps every pixel to itself. */
    expect(mp_view_to_screen(rect(0, 0, 1920, 1080), rect(0, 0, 1920, 1080), pt(1234, 567), &out) && out.x == 1234 &&
               out.y == 567,
           "view->screen: 1:1 is identity");
    /* A monitor left of and above the primary one (negative coordinates). */
    expect(mp_view_to_screen(rect(0, 0, 640, 400), rect(-2560, -1600, 0, 0), pt(639, 399), &out) && out.x == -2 &&
               out.y == -2,
           "view->screen: negative monitor coordinates");

    /* Screen to view, and back near the same place. */
    expect(mp_screen_to_view(view, mon, pt(1920, 0), &out) && out.x == 0 && out.y == 0, "screen->view: origin");
    expect(mp_screen_to_view(view, mon, pt(3839, 1079), &out) && out.x == 959 && out.y == 539,
           "screen->view: last pixel");
    expect(!mp_screen_to_view(view, mon, pt(100, 100), &out), "screen->view: other monitor is outside");
    expect(!mp_screen_to_view(view, mon, pt(3840, 100), &out), "screen->view: right edge is outside");
    MpPoint back;
    expect(mp_screen_to_view(view, mon, pt(2500, 700), &out) && mp_view_to_screen(view, mon, out, &back) &&
               back.x >= 2499 && back.x <= 2501 && back.y >= 699 && back.y <= 701,
           "round trip within a source pixel");

    /* Keeping the monitor's shape. */
    long w = 960, h = 1040;
    mp_keep_ratio(1920, 1080, MP_LEAD_FIT, 160, 90, &w, &h);
    expect(w == 960 && h == 540, "keep ratio: a snapped half keeps its width");
    w = 2000, h = 300;
    mp_keep_ratio(1920, 1080, MP_LEAD_FIT, 160, 90, &w, &h);
    expect(w == 533 && h == 300, "keep ratio: a wide box keeps its height");
    w = 641, h = 360;
    mp_keep_ratio(1920, 1080, MP_LEAD_FIT, 160, 90, &w, &h);
    expect(w == 641 && h == 360, "keep ratio: within a pixel is left alone");
    w = 800, h = 10;
    mp_keep_ratio(1920, 1080, MP_LEAD_WIDTH, 160, 90, &w, &h);
    expect(w == 800 && h == 450, "keep ratio: width leads");
    w = 10, h = 400;
    mp_keep_ratio(1920, 1080, MP_LEAD_HEIGHT, 160, 90, &w, &h);
    expect(w == 711 && h == 400, "keep ratio: height leads");
    w = 50, h = 50;
    mp_keep_ratio(1920, 1080, MP_LEAD_FIT, 160, 90, &w, &h);
    expect(w == 160 && h == 90, "keep ratio: grown to the minimum");
    w = 100, h = 900;
    mp_keep_ratio(1080, 1920, MP_LEAD_FIT, 160, 90, &w, &h);
    expect(w == 160 && h == 284, "keep ratio: a portrait monitor, grown to the minimum width");
    w = 300, h = 200;
    mp_keep_ratio(0, 1080, MP_LEAD_FIT, 160, 90, &w, &h);
    expect(w == 300 && h == 200, "keep ratio: no source leaves the size alone");

    if (failures) {
        printf("test_monpeek: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_monpeek: OK\n");
    return 0;
}
