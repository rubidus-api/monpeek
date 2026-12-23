/* Host-native test for MonPeek's pure C11 geometry and utility modules:
 * letterbox fit, coordinate mappings, aspect-ratio sizing, strict INI
 * placement parsing, executable-sibling INI path assembly, and menu label
 * sanitization. Sources are included directly so a plain host gcc needs no
 * extra link step. */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

#include "src/monpeek_calc.c"
#include "src/monpeek_util.c"

static int failures = 0;

static void expect(int cond, const char *what)
{
    if (!cond) {
        printf("[FAIL] %s\n", what);
        failures++;
    }
}

static MpRect rect(int32_t l, int32_t t, int32_t r, int32_t b)
{
    MpRect x = {l, t, r, b};
    return x;
}

static MpPoint pt(int32_t x, int32_t y)
{
    MpPoint p = {x, y};
    return p;
}

static int rect_is(MpRect a, int32_t l, int32_t t, int32_t r, int32_t b)
{
    return a.left == l && a.top == t && a.right == r && a.bottom == b;
}

static int near_f(float a, float b)
{
    float d = a - b;
    return d < 0.0001f && d > -0.0001f;
}

int main(void)
{
    MpPoint out;

    /* Fit: same ratio fills; wider area gets side bars; taller area top/bottom bars. */
    expect(rect_is(mp_fit(rect(0, 0, 640, 360), 1920, 1080), 0, 0, 640, 360), "fit: same ratio fills");
    expect(rect_is(mp_fit(rect(0, 0, 800, 360), 1920, 1080), 80, 0, 720, 360), "fit: side bars, centred");
    expect(rect_is(mp_fit(rect(0, 0, 640, 500), 1920, 1080), 0, 70, 640, 430), "fit: top and bottom bars");
    expect(rect_is(mp_fit(rect(10, 20, 650, 380), 1920, 1080), 10, 20, 650, 380), "fit: offset area kept");
    expect(rect_is(mp_fit(rect(0, 0, 800, 600), 1080, 1920), 231, 0, 568, 600), "fit: portrait source");
    expect(rect_is(mp_fit(rect(0, 0, 0, 600), 1920, 1080), 0, 0, 0, 0), "fit: empty area");
    expect(rect_is(mp_fit(rect(5, 5, 100, 100), 0, 1080), 5, 5, 5, 5), "fit: empty source");
    expect(rect_is(mp_fit(rect(100, 100, 10, 10), 1920, 1080), 100, 100, 100, 100), "fit: inverted area");
    expect(rect_is(mp_fit(rect(-2000000000, 0, 2000000000, 100), 1920, 1080), -2000000000, 0, -2000000000, 0),
           "fit: span > INT32_MAX rejected");
    MpRect extreme = mp_fit(rect(0, 0, 1000, 1000), 100000, 1);
    expect(extreme.bottom - extreme.top >= 1 && extreme.right - extreme.left == 1000, "fit: extreme ratio >= 1 px");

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
    expect(!mp_view_to_screen(view, mon, pt(0, 0), NULL), "view->screen: NULL out");
    expect(mp_view_to_screen(rect(0, 0, 1920, 1080), rect(0, 0, 1920, 1080), pt(1234, 567), &out) && out.x == 1234 &&
               out.y == 567,
           "view->screen: 1:1 is identity");
    expect(mp_view_to_screen(rect(0, 0, 640, 400), rect(-2560, -1600, 0, 0), pt(639, 399), &out) && out.x == -2 &&
               out.y == -2,
           "view->screen: negative monitor coordinates");
    expect(mp_view_to_screen(rect(0, 0, INT32_MAX, 100), rect(0, 0, INT32_MAX, 100), pt(INT32_MAX - 1, 99), &out) &&
               out.x == INT32_MAX - 1 && out.y == 99,
           "view->screen: INT32_MAX width no overflow");
    expect(!mp_view_to_screen(rect(-2000000000, 0, 2000000000, 100), mon, pt(0, 0), &out),
           "view->screen: span > INT32_MAX rejected");

    /* Screen to view, and round-trip. */
    expect(mp_screen_to_view(view, mon, pt(1920, 0), &out) && out.x == 0 && out.y == 0, "screen->view: origin");
    expect(mp_screen_to_view(view, mon, pt(3839, 1079), &out) && out.x == 959 && out.y == 539,
           "screen->view: last pixel");
    expect(!mp_screen_to_view(view, mon, pt(100, 100), &out), "screen->view: other monitor is outside");
    expect(!mp_screen_to_view(view, mon, pt(3840, 100), &out), "screen->view: right edge is outside");
    expect(!mp_screen_to_view(view, mon, pt(1920, 0), NULL), "screen->view: NULL out");
    MpPoint back;
    expect(mp_screen_to_view(view, mon, pt(2500, 700), &out) && mp_view_to_screen(view, mon, out, &back) &&
               back.x >= 2499 && back.x <= 2501 && back.y >= 699 && back.y <= 701,
           "round trip within a source pixel");

    /* Keeping the monitor's shape. */
    int32_t w = 960, h = 1040;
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
    mp_keep_ratio(1920, 1080, MP_LEAD_FIT, 160, 90, NULL, &h);
    mp_keep_ratio(1920, 1080, MP_LEAD_FIT, 160, 90, &w, NULL);
    w = 10, h = 10;
    mp_keep_ratio(1920, 1080, MP_LEAD_FIT, -5, -5, &w, &h);
    expect(w == 10 && h == 6, "keep ratio: negative min normalized");
    w = INT32_MAX, h = INT32_MAX;
    mp_keep_ratio(1, 2, MP_LEAD_WIDTH, 160, 90, &w, &h);
    expect(w == INT32_MAX && h == INT32_MAX, "keep ratio: INT32_MAX clamped safely");

    /* Strict INI placement parser. */
    MpRect pr = rect(-1, -1, -1, -1);
    expect(mp_parse_place_w(L"120,140,640,360", 160, 100, 4096, 4096, &pr) && rect_is(pr, 120, 140, 760, 500),
           "parse_place: valid positive");
    expect(mp_parse_place_w(L" -1920 , -100 , 800 , 600 ", 160, 100, 4096, 4096, &pr) &&
               rect_is(pr, -1920, -100, -1120, 500),
           "parse_place: negative coords with spaces");
    pr = rect(1, 2, 3, 4);
    expect(!mp_parse_place_w(L"2147483640,0,640,400", 160, 100, 4096, 4096, &pr) && rect_is(pr, 1, 2, 3, 4),
           "parse_place: right overflow rejected");
    expect(!mp_parse_place_w(L"999999999999999,0,640,400", 160, 100, 4096, 4096, &pr),
           "parse_place: digit overflow rejected");
    expect(!mp_parse_place_w(L"10,20,640,400abc", 160, 100, 4096, 4096, &pr), "parse_place: trailing junk rejected");
    expect(!mp_parse_place_w(L"10 20 640 400", 160, 100, 4096, 4096, &pr), "parse_place: missing commas rejected");
    expect(!mp_parse_place_w(L"10,20,159,100", 160, 100, 4096, 4096, &pr), "parse_place: width below min rejected");
    expect(!mp_parse_place_w(L"10,20,160,99", 160, 100, 4096, 4096, &pr), "parse_place: height below min rejected");
    expect(!mp_parse_place_w(L"10,20,20000,400", 160, 100, 16384, 16384, &pr), "parse_place: width above max rejected");
    expect(!mp_parse_place_w(L"", 160, 100, 4096, 4096, &pr), "parse_place: empty rejected");
    expect(!mp_parse_place_w(NULL, 160, 100, 4096, 4096, &pr), "parse_place: NULL string rejected");
    expect(!mp_parse_place_w(L"10,20,640,400", 160, 100, 4096, 4096, NULL), "parse_place: NULL out rejected");

    /* Executable-sibling INI path builder. */
    wchar_t ini[64];
    expect(mp_build_ini_path_w(L"C:\\Tools\\monpeek.exe", ini, 64) && wcscmp(ini, L"C:\\Tools\\monpeek.ini") == 0,
           "ini_path: normal path");
    expect(mp_build_ini_path_w(L"C:\\monpeek.exe", ini, 64) && wcscmp(ini, L"C:\\monpeek.ini") == 0,
           "ini_path: drive root");
    expect(mp_build_ini_path_w(L"\\\\srv\\share\\monpeek.exe", ini, 64) &&
               wcscmp(ini, L"\\\\srv\\share\\monpeek.ini") == 0,
           "ini_path: UNC path");
    expect(mp_build_ini_path_w(L"C:\\monpeek.exe", ini, 15) && wcscmp(ini, L"C:\\monpeek.ini") == 0,
           "ini_path: exact fit");
    expect(!mp_build_ini_path_w(L"C:\\monpeek.exe", ini, 14) && ini[0] == L'\0',
           "ini_path: 1 short rejected and cleared");
    expect(!mp_build_ini_path_w(L"monpeek.exe", ini, 64) && ini[0] == L'\0',
           "ini_path: bare relative name rejected");
    expect(!mp_build_ini_path_w(L"\\monpeek.exe", ini, 64) && ini[0] == L'\0',
           "ini_path: leading slash only rejected");
    expect(!mp_build_ini_path_w(L"", ini, 64) && !mp_build_ini_path_w(NULL, ini, 64), "ini_path: empty/NULL rejected");

    /* Menu label sanitizer. */
    wchar_t lbl[32];
    expect(mp_sanitize_menu_label_w(L"DELL U2720Q", lbl, 32) == 11 && wcscmp(lbl, L"DELL U2720Q") == 0,
           "menu_label: plain name");
    expect(mp_sanitize_menu_label_w(L"B&O & Co", lbl, 32) == 10 && wcscmp(lbl, L"B&&O && Co") == 0,
           "menu_label: ampersands escaped");
    expect(mp_sanitize_menu_label_w(L"Dell\tU27\r\n", lbl, 32) == 7 && wcscmp(lbl, L"DellU27") == 0,
           "menu_label: control chars stripped");
    expect(mp_sanitize_menu_label_w(L"ab&", lbl, 4) == 2 && wcscmp(lbl, L"ab") == 0,
           "menu_label: no dangling ampersand on truncation");
    expect(mp_sanitize_menu_label_w(NULL, lbl, 4) == 0 && lbl[0] == L'\0', "menu_label: NULL src");

    /* Which way to move the pointer from one monitor back to another. */
    MpRect home = rect(0, 0, 1920, 1080);
    expect(mp_way_to(rect(1920, 0, 3840, 1080), home) == MP_WAY_LEFT, "way: from the right, go left");
    expect(mp_way_to(rect(-1280, 300, 0, 1324), home) == MP_WAY_RIGHT, "way: from the left, go right");
    expect(mp_way_to(rect(100, 1080, 2020, 2160), home) == MP_WAY_UP, "way: from below, go up");
    expect(mp_way_to(rect(0, -1080, 1920, 0), home) == MP_WAY_DOWN, "way: from above, go down");
    expect(mp_way_to(home, home) == MP_WAY_NONE, "way: same monitor");

    /* Frame pacing. */
    expect(mp_frame_interval_ms(0, 0, 0, 1) == -1 && mp_frame_interval_ms(0, 1, 1, 0) == -1, "pacing: hidden is idle");
    expect(mp_frame_interval_ms(1, 1, 1, 1) == 1000 && mp_frame_interval_ms(1, 1, 0, 0) == 1000, "pacing: covered 1 fps");
    expect(mp_frame_interval_ms(1, 0, 1, 1) == 66 && mp_frame_interval_ms(1, 0, 1, 0) == 66,
           "pacing: a window on its own monitor is capped");
    expect(mp_frame_interval_ms(1, 0, 0, 1) == 0, "pacing: GPU follows the display");
    expect(mp_frame_interval_ms(1, 0, 0, 0) == 33, "pacing: GDI 30 fps");

    /* Where the desktop's top-left and top-right corners sit in the captured image. */
    static const struct {
        int rotation;
        float tl_x, tl_y, tr_x, tr_y;
    } rot[] = {{0, 0, 0, 1, 0}, {1, 0, 0, 1, 0}, {2, 0, 1, 0, 0}, {3, 1, 1, 0, 1}, {4, 1, 0, 1, 1}};
    for (size_t i = 0; i < sizeof(rot) / sizeof(rot[0]); ++i) {
        float m[4], off[2];
        mp_rotation_uv(rot[i].rotation, m, off);
        expect(near_f(off[0], rot[i].tl_x) && near_f(off[1], rot[i].tl_y) && near_f(m[0] + off[0], rot[i].tr_x) &&
                   near_f(m[2] + off[1], rot[i].tr_y),
               "rotation: corners");
    }
    expect(near_f(mp_sample_spread(640, 1920), 2.0f / 3.0f) && near_f(mp_sample_spread(1920, 1920), 0.0f) &&
               near_f(mp_sample_spread(3000, 1920), 0.0f) && near_f(mp_sample_spread(10, 0), 0.0f),
           "sample spread");

    if (failures) {
        printf("test_monpeek: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_monpeek: OK\n");
    return 0;
}
