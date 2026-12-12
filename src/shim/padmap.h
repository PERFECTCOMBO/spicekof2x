/* Shared gamepad mapping code for kof13_pad_mapper.exe and d3d9.dll.
 * Mapping file: kof13_pad.ini next to game.exe
 *   [P1] / [P2]
 *   Up=0 P U      pad 0, D-pad up        (P = POV hat: U R D L)
 *   A=0 B 0       pad 0, button index 0  (B = button 0..31)
 *   Left=1 A X-   pad 1, axis X negative (A = axis X Y Z R U V, + or -)
 *   Stick=0       pad whose left stick also moves this player (-1 = off)
 */
#ifndef PADMAP_H
#define PADMAP_H

typedef struct {
    DWORD dwSize, dwFlags, dwXpos, dwYpos, dwZpos, dwRpos, dwUpos, dwVpos;
    DWORD dwButtons, dwButtonNumber, dwPOV, dwReserved1, dwReserved2;
} JOYINFOEX_;
#ifndef PADMAP_NO_IMPORTS   /* the launcher loads these from the system folder itself (see dll_lockdown) */
IMPORT UINT WINAPI joyGetPosEx(UINT, JOYINFOEX_ *);
IMPORT UINT WINAPI joyGetNumDevs(void);
#endif

#define NACT 16
#define NBASE 10   /* the arcade inputs; 10..15 are shortcut buttons that press several of A B C D together */
#define MAXPAD 16
static const char *act_key[NACT] = {"Up", "Down", "Left", "Right", "A", "B", "C", "D", "Start", "Coin", "AB", "CD", "BC", "AC", "BD", "ABCD"};
static const unsigned char act_combo[NACT] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x3, 0xC, 0x6, 0x5, 0xA, 0xF};   /* bit 0 A, 1 B, 2 C, 3 D */

typedef struct { int pad; char kind; int idx; int dir; } Bind;  /* pad<0 = unbound */

typedef struct { int ok; DWORD ax[6]; DWORD buttons; DWORD pov; } PadState;

static void pad_poll(int i, PadState *s) {
    JOYINFOEX_ j; j.dwSize = sizeof j; j.dwFlags = 0xFF; /* JOY_RETURNALL */
    s->ok = joyGetPosEx((UINT)i, &j) == 0;
    if (!s->ok) { s->buttons = 0; s->pov = 0xFFFF; for (int k = 0; k < 6; k++) s->ax[k] = 32767; return; }
    s->ax[0] = j.dwXpos; s->ax[1] = j.dwYpos; s->ax[2] = j.dwZpos;
    s->ax[3] = j.dwRpos; s->ax[4] = j.dwUpos; s->ax[5] = j.dwVpos;
    s->buttons = j.dwButtons; s->pov = j.dwPOV;
}

static int pov_dir(DWORD pov, int d) { /* d: 0 up 1 right 2 down 3 left */
    if (pov > 36000) return 0;
    switch (d) {
    case 0: return pov >= 31500 || pov <= 4500;
    case 1: return pov >= 4500 && pov <= 13500;
    case 2: return pov >= 13500 && pov <= 22500;
    default: return pov >= 22500 && pov <= 31500;
    }
}
static int axis_dir(DWORD v, int dir) { return dir < 0 ? v < 16384 : v > 49151; }

static int bind_active(const Bind *b, const PadState *st) {
    if (b->pad < 0 || b->pad >= MAXPAD) return 0;
    const PadState *s = &st[b->pad];
    if (!s->ok) return 0;
    if (b->kind == 'B') return (s->buttons >> b->idx) & 1;
    if (b->kind == 'P') return pov_dir(s->pov, b->idx);
    if (b->kind == 'A') return axis_dir(s->ax[b->idx], b->dir);
    return 0;
}

static const char POVC[4] = {'U', 'R', 'D', 'L'};
static const char AXC[6] = {'X', 'Y', 'Z', 'R', 'U', 'V'};

static void bind_to_str(const Bind *b, char *out) {
    if (b->pad < 0) { out[0] = 0; return; }
    if (b->kind == 'B') wsprintfA(out, "%d B %d", b->pad, b->idx);
    else if (b->kind == 'P') wsprintfA(out, "%d P %c", b->pad, POVC[b->idx & 3]);
    else wsprintfA(out, "%d A %c%c", b->pad, AXC[b->idx % 6], b->dir < 0 ? '-' : '+');
}

static void bind_from_str(const char *s, Bind *b) {
    b->pad = -1; b->kind = 0; b->idx = 0; b->dir = 0;
    while (*s == ' ') s++;
    if (*s < '0' || *s > '9') return;
    int pad = 0; while (*s >= '0' && *s <= '9') pad = pad * 10 + (*s++ - '0');
    while (*s == ' ') s++;
    char k = *s++; while (*s == ' ') s++;
    if (k == 'B') {
        int n = 0; if (*s < '0' || *s > '9') return;
        while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
        if (n > 31) return;
        b->idx = n;
    } else if (k == 'P') {
        int d = -1; for (int i = 0; i < 4; i++) if (*s == POVC[i]) d = i;
        if (d < 0) return; b->idx = d;
    } else if (k == 'A') {
        int a = -1; for (int i = 0; i < 6; i++) if (*s == AXC[i]) a = i;
        if (a < 0) return; b->idx = a; b->dir = s[1] == '-' ? -1 : 1;
    } else return;
    if (pad >= MAXPAD) return;
    b->pad = pad; b->kind = k;
}

/* ini path next to the running exe */
static void pad_ini_path(char *out) {
    char p[300]; int i, slash = 0;
    DWORD n = GetModuleFileNameA(0, p, 260);
    for (i = 0; i < (int)n; i++) if (p[i] == '\\') slash = i;
    p[slash + 1] = 0;
    wsprintfA(out, "%sspicekof2x.ini", p);
}

static void pad_load(const char *ini, Bind map[2][NACT], int stick[2]) {
    char buf[64];
    for (int p = 0; p < 2; p++) {
        const char *sec = p ? "P2" : "P1";
        for (int i = 0; i < NACT; i++) {
            GetPrivateProfileStringA(sec, act_key[i], "", buf, sizeof buf, ini);
            bind_from_str(buf, &map[p][i]);
        }
        stick[p] = (int)GetPrivateProfileIntA(sec, "Stick", -1, ini);
        if (stick[p] >= MAXPAD) stick[p] = -1;
    }
}
#endif
