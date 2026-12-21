#include "monpeek_util.h"

static int mp_is_space_w(wchar_t c)
{
    return c == L' ' || c == L'\t';
}

static const wchar_t *mp_skip_space_w(const wchar_t *p)
{
    while (mp_is_space_w(*p))
        ++p;
    return p;
}

static int mp_parse_i32_w(const wchar_t **cursor, int32_t *out)
{
    const wchar_t *p = mp_skip_space_w(*cursor);
    int neg = 0;
    if (*p == L'-') {
        neg = 1;
        ++p;
    } else if (*p == L'+') {
        ++p;
    }
    if (*p < L'0' || *p > L'9')
        return 0;

    int64_t limit = neg ? -(int64_t)INT32_MIN : (int64_t)INT32_MAX;
    int64_t mag = 0;
    while (*p >= L'0' && *p <= L'9') {
        int digit = (int)(*p - L'0');
        if (mag > (limit - digit) / 10)
            return 0;
        mag = mag * 10 + digit;
        ++p;
    }
    *out = neg ? (int32_t)(-mag) : (int32_t)mag;
    *cursor = p;
    return 1;
}

int mp_parse_place_w(const wchar_t *s, int32_t min_w, int32_t min_h, int32_t max_w, int32_t max_h, MpRect *out)
{
    if (!s || !out)
        return 0;
    int32_t v[4] = {0, 0, 0, 0};
    const wchar_t *p = s;
    for (int i = 0; i < 4; ++i) {
        if (!mp_parse_i32_w(&p, &v[i]))
            return 0;
        p = mp_skip_space_w(p);
        if (i < 3) {
            if (*p != L',')
                return 0;
            ++p;
        }
    }
    if (*p != L'\0')
        return 0;

    int32_t x = v[0], y = v[1], w = v[2], h = v[3];
    if (w < min_w || h < min_h || w <= 0 || h <= 0)
        return 0;
    if ((max_w > 0 && w > max_w) || (max_h > 0 && h > max_h))
        return 0;

    int64_t right = (int64_t)x + (int64_t)w;
    int64_t bottom = (int64_t)y + (int64_t)h;
    if (right > (int64_t)INT32_MAX || bottom > (int64_t)INT32_MAX)
        return 0;

    out->left = x;
    out->top = y;
    out->right = (int32_t)right;
    out->bottom = (int32_t)bottom;
    return 1;
}

int mp_build_ini_path_w(const wchar_t *exe_path, wchar_t *out, size_t out_cap)
{
    static const wchar_t k_suffix[] = L"\\monpeek.ini";
    const size_t suffix_len = (sizeof(k_suffix) / sizeof(k_suffix[0])) - 1u;

    if (!out || out_cap == 0)
        return 0;
    out[0] = L'\0';
    if (!exe_path || !exe_path[0])
        return 0;

    size_t sep = 0;
    int found = 0;
    for (size_t i = 0; exe_path[i] != L'\0'; ++i) {
        if (exe_path[i] == L'\\') {
            sep = i;
            found = 1;
        }
    }
    /* Reject relative names ("monpeek.ini") and bare root ("\monpeek.exe") so
     * callers always receive a directory-qualified path. */
    if (!found || sep == 0)
        return 0;
    if (out_cap <= suffix_len + 1u || sep > out_cap - suffix_len - 1u)
        return 0;

    for (size_t i = 0; i < sep; ++i)
        out[i] = exe_path[i];
    for (size_t i = 0; i <= suffix_len; ++i)
        out[sep + i] = k_suffix[i];
    return 1;
}

size_t mp_sanitize_menu_label_w(const wchar_t *src, wchar_t *out, size_t out_cap)
{
    if (!out || out_cap == 0)
        return 0;
    if (!src) {
        out[0] = L'\0';
        return 0;
    }

    size_t pos = 0;
    for (size_t i = 0; src[i] != L'\0'; ++i) {
        wchar_t c = src[i];
        if ((unsigned long)c < 0x20ul || c == 0x7Fu)
            continue;
        if (c == L'&') {
            if (pos + 2u >= out_cap)
                break;
            out[pos++] = L'&';
            out[pos++] = L'&';
        } else {
            if (pos + 1u >= out_cap)
                break;
            out[pos++] = c;
        }
    }
    out[pos] = L'\0';
    return pos;
}
