#ifndef MONPEEK_UTIL_H
#define MONPEEK_UTIL_H

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "monpeek_calc.h"

/* Pure C11 helpers free of Win32 so host tests can verify them under ASan/UBSan:
 * strict INI placement parsing, safe executable-sibling INI path assembly, and
 * popup menu label sanitization. */

/* Parses "x,y,w,h" (optional spaces/tabs around tokens, no trailing garbage).
 * Validates w >= min_w, h >= min_h, optional max bounds (when > 0), and that
 * x + w and y + h stay inside [INT32_MIN, INT32_MAX]. Returns 1 on success;
 * returns 0 leaving *out untouched on any error. */
int mp_parse_place_w(const wchar_t *s, int32_t min_w, int32_t min_h, int32_t max_w, int32_t max_h, MpRect *out);

/* Builds "<dir>\\monpeek.ini" beside exe_path into out (capacity out_cap).
 * Rejects NULL/empty input, relative paths lacking a backslash separator (so
 * callers never trigger Win32's %WINDIR% fallback), and insufficient buffers.
 * Returns 1 on success; returns 0 (clearing out[0] when available) on error. */
int mp_build_ini_path_w(const wchar_t *exe_path, wchar_t *out, size_t out_cap);

/* Copies src into out (capacity out_cap), removing ASCII control characters
 * (including tab/CR/LF and DEL) and escaping '&' to '&&' so monitor friendly
 * names cannot inject menu accelerators or break right-aligned columns. Never
 * writes a trailing unmatched '&'. Always NUL-terminates when out_cap > 0.
 * Returns the number of wide characters written (excluding NUL). */
size_t mp_sanitize_menu_label_w(const wchar_t *src, wchar_t *out, size_t out_cap);

#endif /* MONPEEK_UTIL_H */
