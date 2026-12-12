/* lang.h (v1.0.5): launcher languages. The source keeps every text in English; TR() looks it up in the table made by
 * gen_lang.py and returns the UTF-8 text for the chosen language (or the English text when there is none). */
enum { LANG_EN, LANG_ES, LANG_PT, LANG_KO, LANG_IT, LANG_FR, LANG_ZH, LANG_DE, NLANG };
static int uiLang;
static const char *const langCode[NLANG] = {"en", "es", "pt", "ko", "it", "fr", "zh", "de"};
static const char *langNames[NLANG] = {"English", "Espa\xC3\xB1ol", "Portugu\xC3\xAAs (Brasil)", "\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4", "Italiano", "Fran\xC3\xA7" "ais", "\xE7\xAE\x80\xE4\xBD\x93\xE4\xB8\xAD\xE6\x96\x87", "Deutsch"};
#include "lang_tab.h"
static const char *TR(const char *s) {
    if (uiLang <= 0 || uiLang >= NLANG || !s || !s[0]) return s;
    for (unsigned i = 0; i < sizeof trTab / sizeof trTab[0]; i++) { const char *k = trTab[i][0]; if (k[0] != s[0]) continue;
        int j = 0; while (k[j] && k[j] == s[j]) j++;
        if (!k[j] && !s[j]) return trTab[i][uiLang]; }
    return s;
}
/* UTF-8 -> UTF-16 (a byte that is not valid UTF-8 is taken as Latin-1, so plain Windows names still show); returns the length */
static int u8w(const char *s, WORD *o, int cap) {
    const unsigned char *p = (const unsigned char *)s; int n = 0;
    while (p && *p && n < cap - 2) { unsigned c = *p, u;
        if (c < 0x80) { u = c; p++; }
        else if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { u = ((c & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
        else if ((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) { u = ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3; }
        else if ((c & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) { u = ((c & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F); p += 4; }
        else { u = c; p++; }
        if (u >= 0x10000) { u -= 0x10000; o[n++] = (WORD)(0xD800 | (u >> 10)); o[n++] = (WORD)(0xDC00 | (u & 0x3FF)); } else o[n++] = (WORD)u; }
    o[n] = 0; return n;
}
/* a small bounded formatter for translated text: %s %d %u %c %% only (wsprintfA is not used for text that may hold UTF-8) */
static int sfmt(char *o, int cap, const char *f, ...) {
    __builtin_va_list ap; __builtin_va_start(ap, f); int n = 0;
#define SF_PUT(ch) do { if (n < cap - 1) o[n++] = (char)(ch); } while (0)
    for (; *f; f++) {
        if (*f != '%') { SF_PUT(*f); continue; }
        f++;
        if (*f == 's') { const char *s = __builtin_va_arg(ap, const char *); if (!s) s = ""; while (*s) { SF_PUT(*s); s++; } }
        else if (*f == 'd' || *f == 'u') { unsigned v; char t[12]; int k = 0;
            if (*f == 'd') { int d = __builtin_va_arg(ap, int); if (d < 0) { SF_PUT('-'); v = (unsigned)(-(d + 1)) + 1u; } else v = (unsigned)d; } else v = __builtin_va_arg(ap, unsigned);
            do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v);
            while (k) SF_PUT(t[--k]); }
        else if (*f == 'c') { SF_PUT(__builtin_va_arg(ap, int)); }
        else if (*f == '%') { SF_PUT('%'); }
        else if (!*f) break;
        else { SF_PUT('%'); SF_PUT(*f); }
    }
#undef SF_PUT
    if (cap > 0) o[n] = 0;
    __builtin_va_end(ap); return n;
}
