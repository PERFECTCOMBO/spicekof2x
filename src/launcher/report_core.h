/* report_core.h - makes log text safe to hand to someone else (unit tested in tests/test_report.c).
 * Replaced: IPv4 addresses -> [ip], join codes (v1.0.3 and older formats) -> [join code], long hex strings (secrets,
 * hashes) -> [hex], the game folder -> [game folder], the Windows user name in any \Users\<name>\ path -> [user]. */
#ifndef REPORT_CORE_H
#define REPORT_CORE_H
static int rc_dig(char c) { return c >= '0' && c <= '9'; }
static int rc_hex(char c) { return rc_dig(c) || ((c | 32) >= 'a' && (c | 32) <= 'f'); }
static int rc_b32(char c) { if (c >= 'a' && c <= 'z') c -= 32; return rc_dig(c) || (c >= 'A' && c <= 'Z'); }
static int rc_word(char c) { return rc_b32(c) || c == '_'; }
static char rc_low(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
/* length of an IPv4 address starting at s (0 if none); an optional :port is swallowed too */
static int rc_ip(const char *s, int n) {
    int p = 0;
    for (int part = 0; part < 4; part++) { int d = 0, v = 0; while (p < n && rc_dig(s[p]) && d < 3) { v = v * 10 + (s[p] - '0'); p++; d++; } if (!d || v > 255) return 0; if (part < 3) { if (p >= n || s[p] != '.') return 0; p++; } }
    if (p < n && (rc_dig(s[p]) || s[p] == '.')) return 0;
    if (p + 1 < n && s[p] == ':' && rc_dig(s[p + 1])) { p++; while (p < n && rc_dig(s[p])) p++; }
    return p;
}
/* length of a join code starting at s: 3 to 10 groups of four letters/digits joined by '-' (covers every version's format) */
static int rc_code(const char *s, int n) {
    int p = 0, groups = 0;
    for (;;) { int k = 0; while (p + k < n && rc_b32(s[p + k])) k++; if (k != 4) break; p += 4; groups++; if (p < n && s[p] == '-' && groups < 10) p++; else break; }
    if (p && s[p - 1] == '-') p--;
    return groups >= 3 ? p : 0;
}
static int rc_put(char *out, int o, int cap, const char *t) { while (*t && o < cap - 1) out[o++] = *t++; return o; }
/* in[0..n) -> out (NUL terminated, at most cap bytes). gdir may be 0. Returns the output length. */
static int report_scrub(const char *in, int n, const char *gdir, char *out, int cap) {
    int o = 0, gl = 0; if (gdir) while (gdir[gl]) gl++; while (gl && (gdir[gl - 1] == '\\' || gdir[gl - 1] == '/')) gl--;
    for (int i = 0; i < n && o < cap - 1;) {
        int start = i == 0 || !rc_word(in[i - 1]), k;
        if (in[i] == 0) { i++; continue; }
        if (gl > 3 && i + gl <= n) { int m = 1; for (int q = 0; q < gl; q++) if (rc_low(in[i + q]) != rc_low(gdir[q])) { m = 0; break; } if (m) { o = rc_put(out, o, cap, "[game folder]"); i += gl; continue; } }
        if (i + 7 < n && (in[i] == '\\' || in[i] == '/') && rc_low(in[i + 1]) == 'u' && rc_low(in[i + 2]) == 's' && rc_low(in[i + 3]) == 'e' && rc_low(in[i + 4]) == 'r' && rc_low(in[i + 5]) == 's' && (in[i + 6] == '\\' || in[i + 6] == '/')) {
            int q = i + 7; while (q < n && in[q] != '\\' && in[q] != '/' && in[q] != '\r' && in[q] != '\n' && in[q] != '"') q++;
            if (q > i + 7) { for (int z = i; z < i + 7 && o < cap - 1; z++) out[o++] = in[z]; o = rc_put(out, o, cap, "[user]"); i = q; continue; } }
        if (start && (i == 0 || in[i - 1] != '.') && rc_dig(in[i]) && (k = rc_ip(in + i, n - i)) > 0) { o = rc_put(out, o, cap, "[ip]"); i += k; continue; }
        if (start && (k = rc_code(in + i, n - i)) > 0 && (i + k >= n || !rc_word(in[i + k]))) { o = rc_put(out, o, cap, "[join code]"); i += k; continue; }
        if (start && rc_hex(in[i])) { k = 0; while (i + k < n && rc_hex(in[i + k])) k++; if (k >= 24 && (i + k >= n || !rc_word(in[i + k]))) { o = rc_put(out, o, cap, "[hex]"); i += k; continue; } }
        out[o++] = in[i++];
    }
    out[o] = 0; return o;
}
#endif
