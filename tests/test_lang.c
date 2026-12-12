/* test_lang.c: the launcher's language table and its two helpers, on Linux with ASan/UBSan */
#include <stdio.h>
#include <string.h>
typedef unsigned short WORD;
#include "../src/launcher/lang.h"
static int fails, checks;
#define CK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL: %s\n", what); } } while (0)
int main(void) {
    char b[64]; WORD w[64]; int n;
    sfmt(b, sizeof b, "%s (Pad %d) %u%% %c|%x", "A", -12, 4000000000u, 'z'); CK(!strcmp(b, "A (Pad -12) 4000000000% z|%x"), "sfmt fields");
    sfmt(b, sizeof b, "%d", (int)0x80000000); CK(!strcmp(b, "-2147483648"), "sfmt INT_MIN");
    n = sfmt(b, 8, "%s", "0123456789abcdef"); CK(n == 7 && strlen(b) == 7, "sfmt stops at the buffer end");
    sfmt(b, sizeof b, "x%", 1); CK(!strcmp(b, "x"), "sfmt lone percent at the end");
    n = u8w("a\xC3\xB1\xED\x95\x9C\xF0\x9F\x98\x80", w, 64); CK(n == 5 && w[0] == 'a' && w[1] == 0xF1 && w[2] == 0xD55C && w[3] == 0xD83D && w[4] == 0xDE00, "u8w decodes 1-4 byte forms");
    n = u8w("\xE9t\xC3", w, 64); CK(n == 3 && w[0] == 0xE9 && w[1] == 't' && w[2] == 0xC3, "u8w takes bad bytes as Latin-1");
    n = u8w("abcdef", w, 4); CK(n == 2 && w[2] == 0, "u8w stops at the buffer end");
    for (uiLang = 0; uiLang < NLANG; uiLang++) {
        CK(TR("no such text") && !strcmp(TR("no such text"), "no such text"), "unknown text comes back unchanged");
        for (unsigned i = 0; i < sizeof trTab / sizeof trTab[0]; i++) { const char *t = TR(trTab[i][0]); static WORD big[4000]; static char out[4000];
            CK(t && t[0], "every text has a translation");
            if (uiLang == 0) CK(t == trTab[i][0], "English returns the key itself");
            /* well-formed UTF-8: decoding and counting bytes agree */
            { int bad = 0; const unsigned char *p = (const unsigned char *)t; while (*p) { int k = *p < 0x80 ? 1 : (*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : (*p & 0xF8) == 0xF0 ? 4 : 0; if (!k) { bad = 1; break; } for (int j = 1; j < k; j++) if ((p[j] & 0xC0) != 0x80) bad = 1; if (bad) break; p += k; } CK(!bad, "translation is valid UTF-8"); }
            n = u8w(t, big, 4000); CK(n > 0 && n < 1190, "translation fits the launcher's drawing buffer");
            /* formatted with the widest values the launcher passes */
            n = sfmt(out, sizeof out, t, "typex_loader.exe", "255.255.255.255", "x", "y", "z"); (void)n; }
    }
    printf("language checks: %d, failed: %d (%u texts x %d languages)\n", checks, fails, (unsigned)(sizeof trTab / sizeof trTab[0]), NLANG);
    return fails != 0;
}
