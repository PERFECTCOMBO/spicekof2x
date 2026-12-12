/* ---------------- settings state ---------------- */
static Bind map[2][NACT]; static int stick[2]; static char ini[300], gdir[300];
static int optFps, optDelay; static const char *delayNames[3] = {"Leave as the game has it", "Off (most direct)", "On (cabinet setting)"};
static int optMode, optSize = 2, optMon, optAspect = 1, optVerbose, optScale, optStart, optHiRes, optEnglish, optSharp, optVol = 100;
static const char *startNames[2] = {"Arcade", "Training (practice)"};
static int optHud = 1; static const char *hudNames[3] = {"Off", "HUD", "HUD and stage"};
static const char *sharpNames[4] = {"Off", "Low", "Medium", "High"}; static const char *sharpVals[4] = {"0", "35", "65", "100"};
static const char *scaleNames[3] = {"Sharp (recommended)", "Smooth", "Off (Windows stretch)"}; static const char *scaleKeys[3] = {"sharp", "smooth", "off"};
static const char *modeNames[2] = {"Window", "Borderless fullscreen"};
static const int sizes[][2] = {{1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
#define NSIZES 5
static char sizeName[NSIZES][64]; static int nMon; static RECT monR[8]; static char monName[8][80];
static char status[400]; static DWORD statusTime;
static const char *act_label[NACT] = {"Up", "Down", "Left", "Right", "A  (light punch)", "B  (light kick)", "C  (heavy punch)", "D  (heavy kick)", "Start", "Coin", "A+B  (roll)", "C+D  (blowback)", "B+C  (MAX / HD)", "A+C", "B+D", "A+B+C+D"};
/* online */
static int netMode, netDelay = 3, netRb, netStats = 1, netAuto, netAdapt, netPort = 7000; static char joinCode[64], pubIp[40], netName[20]; static unsigned char localIp[4]; static int haveLocal;
static int gameRunning; static char missing[32]; static char netStatus[24];

static PadState base[MAXPAD], cur[MAXPAD]; static char padName[MAXPAD][40]; static int padIsDS[MAXPAD];
static int listenP = -1, listenI = -1; static DWORD listenStart;
static void scan_pads(void) {
    char caps[1024];
    for (int i = 0; i < MAXPAD; i++) { padName[i][0] = 0; padIsDS[i] = 0; if (!cur[i].ok) continue;
        if (joyGetDevCapsA(i, caps, 404) == 0) { WORD vid = *(WORD *)caps, pid = *(WORD *)(caps + 2);
            if (vid == 0x054C) { padIsDS[i] = 1; wsprintfA(padName[i], pid == 0x0CE6 || pid == 0x0DF2 ? "DualSense" : "PlayStation controller"); }
            else if (vid == 0x045E) wsprintfA(padName[i], "Xbox controller"); else wsprintfA(padName[i], "Controller");
        } else wsprintfA(padName[i], "Controller"); }
}
static const char *ds_btn[14] = {"Square", "Cross", "Circle", "Triangle", "L1", "R1", "L2", "R2", "Create", "Options", "L3", "R3", "PS", "Touchpad"};
static const char *pov_name[4] = {"D-pad Up", "D-pad Right", "D-pad Down", "D-pad Left"};
static void bind_text(const Bind *b, char *out) {
    if (b->pad < 0) { out[0] = 0; return; }
    char what[96];
    if (b->kind == 'B') { if (padIsDS[b->pad] && b->idx < 14) scpy(what, TR(ds_btn[b->idx]), sizeof what); else sfmt(what, sizeof what, TR("Button %d"), b->idx + 1); }
    else if (b->kind == 'P') scpy(what, TR(pov_name[b->idx & 3]), sizeof what);
    else { static const char *an[6][2] = {{"Left stick Left", "Left stick Right"}, {"Left stick Up", "Left stick Down"}, {"Right stick Left", "Right stick Right"}, {"Right stick Up", "Right stick Down"}, {"Axis U-", "Axis U+"}, {"Axis V-", "Axis V+"}};
        scpy(what, TR(an[b->idx % 6][b->dir > 0]), sizeof what); }
    sfmt(out, 128, TR("%s (Pad %d)"), what, b->pad + 1);
}
static int first_pad(int skip) { int seen = 0; for (int i = 0; i < MAXPAD; i++) if (cur[i].ok) { if (seen == skip) return i; seen++; } return -1; }
static void set_status(const char *s) { scpy(status, s, sizeof status); statusTime = GetTickCount(); }
static void save(void) {
    char v[64];
    for (int p = 0; p < 2; p++) { const char *sec = p ? "P2" : "P1";
        for (int i = 0; i < NACT; i++) { bind_to_str(&map[p][i], v); WritePrivateProfileStringA(sec, act_key[i], v, ini); }
        wsprintfA(v, "%d", stick[p]); WritePrivateProfileStringA(sec, "Stick", v, ini); }
    WritePrivateProfileStringA("Display", "Mode", optMode ? "borderless" : "window", ini);
    wsprintfA(v, "%d", sizes[optSize][0]); WritePrivateProfileStringA("Display", "Width", v, ini);
    wsprintfA(v, "%d", sizes[optSize][1]); WritePrivateProfileStringA("Display", "Height", v, ini);
    wsprintfA(v, "%d", optMon + 1); WritePrivateProfileStringA("Display", "Monitor", v, ini);
    WritePrivateProfileStringA("Display", "KeepAspect", optAspect ? "1" : "0", ini);
    WritePrivateProfileStringA("Render", "Width", optHiRes ? "1920" : "1280", ini);
    WritePrivateProfileStringA("Render", "Height", optHiRes ? "1080" : "720", ini);
    WritePrivateProfileStringA("Render", "HiRes", optHiRes ? "2" : "0", ini);
    WritePrivateProfileStringA("Game", "Language", optEnglish ? "1" : "0", ini);
    WritePrivateProfileStringA("Display", "Scaling", scaleKeys[optScale], ini);
    WritePrivateProfileStringA("Display", "Sharpen", sharpVals[optSharp], ini);
    WritePrivateProfileStringA("Display", "ShowFPS", optFps ? "1" : "0", ini);
    wsprintfA(v, "%d", optHud); WritePrivateProfileStringA("Render", "HudFilter", v, ini);
    wsprintfA(v, "%d", optVol); WritePrivateProfileStringA("Sound", "Volume", v, ini);
    WritePrivateProfileStringA("Game", "StartMode", optStart ? "training" : "arcade", ini);
    WritePrivateProfileStringA("Game", "InputDelay", optDelay == 1 ? "0" : optDelay == 2 ? "1" : "-1", ini);
    WritePrivateProfileStringA("Debug", "Verbose", optVerbose ? "1" : "0", ini);
    WritePrivateProfileStringA(0, 0, 0, ini);
}
static void changed(const char *what) { save(); set_status(what); }
#define NEXT "Saved. Applies the next time the game starts."

/* ---- join code (v1.0.3): the host's address, port and a 128-bit random secret as 40 letters/digits, ten groups of four.
 * The secret keys the encrypted channel between the two games and is never sent over the network.
 * 25 bytes: ip[4] port[2] secret[16] version[1] checksum[2]. Codes of other versions are recognised and refused with a reason. ---- */
#define CODE_VER 3
static const char B32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static void code_sum(const unsigned char *b, int n, unsigned char out[2]) {   /* typing-error check only (Fletcher-16); the secret is what keeps strangers out */
    unsigned s1 = 0x5A, s2 = 0xA5; for (int i = 0; i < n; i++) { s1 = (s1 + b[i]) % 255; s2 = (s2 + s1) % 255; } out[0] = (unsigned char)s1; out[1] = (unsigned char)s2; }
static unsigned char hostSecret[16]; static int hostSecretOk;
static void secret_new(void) { hostSecretOk = secb_rand(hostSecret, 16); if (!hostSecretOk) for (int i = 0; i < 16; i++) hostSecret[i] = 0; }   /* system RNG only; no fallback */
static void code_make(const unsigned char ip[4], unsigned port, char *out) {
    unsigned char b[25] = {ip[0], ip[1], ip[2], ip[3], (unsigned char)(port & 255), (unsigned char)(port >> 8)};
    for (int i = 0; i < 16; i++) b[6 + i] = hostSecret[i];
    b[22] = CODE_VER; code_sum(b, 23, b + 23);
    unsigned acc = 0; int nb = 0, o = 0, k = 0;
    for (int i = 0; i < 40; i++) { while (nb < 5) { acc = (acc << 8) | (k < 25 ? b[k] : 0); k++; nb += 8; }
        out[o++] = B32[(acc >> (nb - 5)) & 31]; nb -= 5; acc &= (1u << nb) - 1; if (i % 4 == 3 && i != 39) out[o++] = '-'; }
    out[o] = 0;
}
static int ip_parse(const char *s, unsigned char ip[4], unsigned *port) {   /* a.b.c.d or a.b.c.d:port */
    unsigned v = 0; int part = 0, dig = 0;
    for (;; s++) { if (*s >= '0' && *s <= '9') { v = v * 10 + (unsigned)(*s - '0'); dig++; if (v > 65535) return 0; }
        else if (*s == '.' && part < 3) { if (!dig || v > 255) return 0; ip[part++] = (unsigned char)v; v = 0; dig = 0; }
        else if ((*s == 0 || *s == ':') && part == 3) { if (!dig || v > 255) return 0; ip[3] = (unsigned char)v; break; }
        else if (*s == ' ') continue; else return 0; }
    if (*s == ':') { v = 0; dig = 0; for (s++; *s; s++) { if (*s < '0' || *s > '9') return 0; v = v * 10 + (unsigned)(*s - '0'); dig++; if (v > 65535) return 0; } if (!dig || !v) return 0; if (port) *port = v; }
    return 1;
}
static unsigned char codeSecret[16]; static int codeWhy;   /* codeWhy after a refused code: 1 = from another version of the mod, 0 = simply not valid */
static int code_read(const char *s, unsigned char ip[4], unsigned *port) {   /* 0 refused, 1 ok */
    unsigned char b[26] = {0}, cs[2]; unsigned acc = 0; int nb = 0, k = 0, n = 0;
    for (int i = 0; i < 16; i++) codeSecret[i] = 0; codeWhy = 0;
    for (; *s; s++) { char c = *s; if (c == ' ' || c == '-' || c == '\r' || c == '\n' || c == '\t') continue; if (c >= 'a' && c <= 'z') c -= 32; if (c == 'O') c = '0'; if (c == 'I' || c == 'L') c = '1';
        int v = -1; for (int i = 0; i < 32; i++) if (B32[i] == c) v = i; if (v < 0) return 0;
        acc = (acc << 5) | (unsigned)v; nb += 5; n++; if (n > 40) return 0; if (nb >= 8) { if (k < 25) b[k++] = (unsigned char)((acc >> (nb - 8)) & 255); nb -= 8; acc &= (1u << nb) - 1; } }
    if (n == 12 || n == 16 || n == 24) { codeWhy = 1; return 0; }          /* the shorter codes of v1.0 - v1.0.2 and of the unreleased 64-bit draft */
    if (n != 40) return 0;
    code_sum(b, 23, cs); if (cs[0] != b[23] || cs[1] != b[24]) return 0;
    if (b[22] != CODE_VER) { codeWhy = 1; return 0; }
    for (int i = 0; i < 16; i++) codeSecret[i] = b[6 + i];
    for (int i = 0; i < 4; i++) ip[i] = b[i]; *port = b[4] | ((unsigned)b[5] << 8);
    return *port != 0;
}
static int blank(const char *s) { for (; *s; s++) if (*s != ' ') return 0; return 1; }
static void get_local_ip(void) {
    static int wsa; typedef int (WINAPI *WS_t)(WORD, void *); typedef int (WINAPI *GHN_t)(char *, int); typedef void *(WINAPI *GHB_t)(const char *);
    if (!wsa) { wsa = 1; WS_t f = (WS_t)SIMP(WSAStartup); static unsigned char wd[512]; if (f) f(0x202, wd); }
    GHN_t ghn = (GHN_t)SIMP(gethostname); GHB_t ghb = (GHB_t)SIMP(gethostbyname);
    char name[256]; haveLocal = 0;
    if (!ghn || !ghb || ghn(name, sizeof name) != 0) return;
    unsigned char *he = (unsigned char *)ghb(name); if (!he) return;
    unsigned char **list = *(unsigned char ***)(he + 12); int best = -1;
    for (int i = 0; list && list[i] && i < 16; i++) { unsigned char *a = list[i]; int priv = a[0] == 192 && a[1] == 168 ? 3 : a[0] == 10 ? 2 : (a[0] == 172 && a[1] >= 16 && a[1] < 32) ? 2 : a[0] == 127 || a[0] == 169 ? 0 : 1;
        if (priv > best) { best = priv; for (int k = 0; k < 4; k++) localIp[k] = a[k]; haveLocal = priv > 0; } }
}
static void save_net(void) {
    char v[48]; unsigned char ip[4]; unsigned port = (unsigned)netPort;
    WritePrivateProfileStringA("Netplay", "Mode", netMode == 1 ? "host" : netMode == 2 ? "join" : "off", ini);
    v[0] = 0; if (netMode == 2 && !blank(joinCode) && code_read(joinCode, ip, &port)) { wsprintfA(v, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]); netPort = (int)port; }
    WritePrivateProfileStringA("Netplay", "Peer", v, ini);
    wsprintfA(v, "%d", netPort); WritePrivateProfileStringA("Netplay", "Port", v, ini);
    wsprintfA(v, "%d", netDelay); WritePrivateProfileStringA("Netplay", "Delay", v, ini);
    WritePrivateProfileStringA("Netplay", "Rollback", netRb ? "1" : "0", ini);
    WritePrivateProfileStringA("Netplay", "ShowStats", netStats ? "1" : "0", ini);
    WritePrivateProfileStringA("Netplay", "AutoDelay", netAuto ? "1" : "0", ini);
    WritePrivateProfileStringA("Netplay", "AutoDelayAdapt", netAdapt ? "1" : "0", ini);
    { static const char hx[] = "0123456789abcdef"; const unsigned char *sec = 0; char h[36];
      if (netMode == 1 && hostSecretOk) sec = hostSecret; else if (netMode == 2 && !blank(joinCode) && code_read(joinCode, ip, &port)) sec = codeSecret;
      for (int i = 0; i < 16; i++) { unsigned char c = sec ? sec[i] : 0; h[2 * i] = hx[c >> 4]; h[2 * i + 1] = hx[c & 15]; } h[32] = 0;
      WritePrivateProfileStringA("Netplay", "Secret", sec ? h : "", ini);
      for (int i = 0; i < 16; i++) { h[2 * i] = hx[hostSecret[i] >> 4]; h[2 * i + 1] = hx[hostSecret[i] & 15]; }
      WritePrivateProfileStringA("Netplay", "HostSecret", hostSecretOk ? h : "", ini); }
    WritePrivateProfileStringA("Netplay", "JoinCode", joinCode, ini);
    WritePrivateProfileStringA("Netplay", "PublicIP", pubIp, ini);
    WritePrivateProfileStringA("Netplay", "Name", netName, ini);
    WritePrivateProfileStringA(0, 0, 0, ini);
}
/* the code player 2 needs: from the public address when one is entered, else this PC's home-network address */
static int host_code(char *out, int *isPublic) {
    unsigned char ip[4]; *isPublic = 0;
    if (!hostSecretOk) secret_new();
    if (!hostSecretOk) return 0;
    if (!blank(pubIp) && ip_parse(pubIp, ip, 0)) { *isPublic = 1; code_make(ip, (unsigned)netPort, out); return 1; }
    if (haveLocal) { code_make(localIp, (unsigned)netPort, out); return 1; }
    out[0] = 0; return 0;
}
static void preset(int p) {
    int pad = first_pad(p);
    if (pad < 0) { msgbox(p ? "The Player 2 preset uses the second connected controller, but there isn't one.\n\nPlug in a second controller, or bind Player 2 by hand." : "No controller found. Plug one in and try again.", "spicekof2x", 0x30); return; }
    Bind *m = map[p]; static const int pv[4] = {0, 2, 3, 1};
    for (int i = 0; i < 4; i++) { m[i].pad = pad; m[i].kind = 'P'; m[i].idx = pv[i]; m[i].dir = 0; }
    static const int btn[6] = {0, 1, 3, 2, 9, 8};
    for (int i = 0; i < 6; i++) { m[4 + i].pad = pad; m[4 + i].kind = 'B'; m[4 + i].idx = btn[i]; m[4 + i].dir = 0; }
    { static const int sc[4][2] = {{10, 4}, {11, 5}, {12, 7}, {13, 6}};   /* L1 = A+B, R1 = C+D, R2 = B+C, L2 = A+C */
      for (int i = 0; i < 4; i++) { Bind *b = &m[sc[i][0]]; b->pad = pad; b->kind = 'B'; b->idx = sc[i][1]; b->dir = 0; } }
    stick[p] = pad; listenP = listenI = -1;
    changed(p ? "Player 2: DualSense preset applied." : "Player 1: DualSense preset applied.");
}
static void start_listen(int p, int i) { listenP = p; listenI = i; listenStart = GetTickCount(); for (int k = 0; k < MAXPAD; k++) pad_poll(k, &base[k]); }
static int detect(Bind *out) {
    for (int k = 0; k < MAXPAD; k++) { PadState *s = &cur[k], *b = &base[k]; if (!s->ok) continue;
        DWORD nb = s->buttons & ~b->buttons;
        if (nb) { int n = 0; while (!(nb & 1)) { nb >>= 1; n++; } out->pad = k; out->kind = 'B'; out->idx = n; out->dir = 0; return 1; }
        for (int d = 0; d < 4; d++) if (pov_dir(s->pov, d) && !pov_dir(b->pov, d)) { out->pad = k; out->kind = 'P'; out->idx = d; out->dir = 0; return 1; }
        for (int a = 0; a < 6; a++) for (int sg = -1; sg <= 1; sg += 2) if (axis_dir(s->ax[a], sg) && !axis_dir(b->ax[a], sg)) { out->pad = k; out->kind = 'A'; out->idx = a; out->dir = sg; return 1; }
        *b = *s; }
    return 0;
}
static int row_active(int p, int i) {
    int a = bind_active(&map[p][i], cur);
    if (i < 4 && !a && stick[p] >= 0 && cur[stick[p]].ok) { const PadState *s = &cur[stick[p]];
        a = i == 0 ? axis_dir(s->ax[1], -1) : i == 1 ? axis_dir(s->ax[1], 1) : i == 2 ? axis_dir(s->ax[0], -1) : axis_dir(s->ax[0], 1); }
    return a;
}
static BOOL WINAPI mon_cb(void *hm, void *dc, RECT *r, LPARAM_ l) {
    (void)dc; (void)r; (void)l; DWORD mi[10]; mi[0] = 40;
    if (nMon >= 8 || !GetMonitorInfoA(hm, mi)) return 1;
    RECT f = {(LONG)mi[1], (LONG)mi[2], (LONG)mi[3], (LONG)mi[4]};
    if (mi[9] & 1) { for (int i = nMon; i > 0; i--) monR[i] = monR[i - 1]; monR[0] = f; } else monR[nMon] = f;
    nMon++; return 1;
}
static void check_files(void) {
    static const char *need[] = {"game.exe", "typex_loader.exe", "typex_io.dll", "d3d9.dll", "media.kof"}; char p[400]; missing[0] = 0;
    for (int i = 0; i < 5; i++) { wsprintfA(p, "%s%s", gdir, need[i]); if (GetFileAttributesA(p) == 0xFFFFFFFFu) { scpy(missing, need[i], sizeof missing); return; } }
}
static void launch_game(void) {
    unsigned char ip[4]; unsigned port; char cmd[700];
    if (gameRunning) return;
    check_files();
    if (missing[0]) { sfmt(cmd, sizeof cmd, TR("%s is missing.\n\nPut this launcher in the KOF XIII Climax folder, next to game.exe."), missing); msgbox(cmd, "spicekof2x", 0x10); return; }
    if (netMode == 2 && blank(joinCode)) { msgbox("Paste the host's join code on the Online page first.", "spicekof2x", 0x30); return; }
    if (netMode == 2 && !code_read(joinCode, ip, &port)) { msgbox(codeWhy ? "That join code is from another version of the mod. Both players need the same version; ask the host for a new code." : "That join code isn't valid. Check it with the host.", "spicekof2x", 0x30); return; }
    save(); save_net(); WritePrivateProfileStringA("Status", "Cancel", "0", ini); WritePrivateProfileStringA("Status", "Net", "starting", ini); WritePrivateProfileStringA(0, 0, 0, ini); netStatus[0] = 0;
    if (pSetCurrentDirectoryA) pSetCurrentDirectoryA(gdir);
    wsprintfA(cmd, "\"%stypex_loader.exe\" game.exe", gdir);
    SI_ si = {0}; si.cb = sizeof si; PI_ pi = {0};
    if (CreateProcessA(0, cmd, 0, 0, 0, 0, 0, gdir, &si, &pi)) { CloseHandle(pi.hp); CloseHandle(pi.ht); set_status("Starting the game..."); }
    else msgbox("Couldn't start typex_loader.exe.", "spicekof2x", 0x10);
}
static void clip_copy(const char *s) {
    if (!pOpenClipboard || !pGlobalAlloc || !pGlobalLock || !pSetClipboardData || !pOpenClipboard(hwnd)) return;
    int n = slen(s) + 1; HANDLE h = pGlobalAlloc(2, (DWORD)n); char *p = h ? (char *)pGlobalLock(h) : 0;
    if (p) { for (int i = 0; i < n; i++) p[i] = s[i]; pGlobalUnlock(h); pEmptyClipboard(); pSetClipboardData(1, h); }
    pCloseClipboard();
}
static void clip_paste(char *buf, int cap, int append) {
    if (!pOpenClipboard || !pGetClipboardData || !pGlobalLock || !pOpenClipboard(hwnd)) return;
    HANDLE h = pGetClipboardData(1); const char *p = h ? (const char *)pGlobalLock(h) : 0;
    if (p) { int o = append ? slen(buf) : 0; for (int i = 0; p[i] && o < cap - 1; i++) if (p[i] >= 32 && p[i] < 127) buf[o++] = p[i]; buf[o] = 0; pGlobalUnlock(h); }
    pCloseClipboard();
}

/* ---------------- immediate-mode widgets ---------------- */
static int mx = -1, my = -1, clicked, cx, cy, blocked, mdown, dragId;
static int page, ctlPlayer, scrollY, wheel;
enum { POP_NONE, POP_MODE, POP_SIZE, POP_MON, POP_SCALE, POP_START, POP_SHARP, POP_DELAY, POP_HUD, POP_LANG };
static int popup, popX, popY, popW, popSel;
static int focusId, focusHit, editDirty; static char *focusBuf; static int focusCap;
static int hover(int x, int y, int w, int h) { return !blocked && mx >= x && mx < x + w && my >= y && my < y + h; }
static int click_in(int x, int y, int w, int h) { if (clicked && !blocked && cx >= x && cx < x + w && cy >= y && cy < y + h) { clicked = 0; return 1; } return 0; }
static int button(int x, int y, int w, int h, const char *label, int accent, int dis, WORD ic) {
    int hv = !dis && hover(x, y, w, h), dn = hv && mdown; DWORD tc;
    if (dis) { rrect(x, y, w, h, SC(4), T.ctl, T.ctlB); tc = T.text3; }
    else if (accent) { rrect(x, y, w, h, SC(4), dn ? mixc(T.accent, T.bg, 25) : hv ? T.accentH : T.accent, NOC); tc = T.onAccent; }
    else { rrect(x, y, w, h, SC(4), dn ? T.card : hv ? T.ctlH : T.ctl, T.ctlB); tc = T.text; }
    HFONT f = accent ? fBold : fBody; int tw = textw(label, f), iw = ic ? SC(24) : 0, sx;
    if (tw + iw > w - SC(8)) { f = fCap; tw = textw(label, f); }   /* a longer word in another language: smaller type before it is cut */
    sx = x + (w - tw - iw) / 2; if (sx < x + SC(4)) sx = x + SC(4);
    if (ic) icon(sx, y, SC(16), h, ic, tc, fIcon);
    if (tw + iw > w - SC(8)) textclip(sx + iw, y + (h - texth(f)) / 2, w - SC(8) - iw, label, tc, f); else textv(sx + iw, y, h, label, tc, f);
    return !dis && click_in(x, y, w, h);
}
/* toggle switch, right-aligned at rx, with On/Off text to its left */
static int toggle(int rx, int y, int h, int *v) {
    int w = SC(40), th = SC(20), x = rx - w, ty = y + (h - th) / 2; const char *lab = *v ? "On" : "Off"; int lw = textw(lab, fBody) + SC(12);
    int hv = hover(x - lw, ty, w + lw, th);
    textv(x - lw, y, h, lab, T.text, fBody);
    if (*v) { rrect(x, ty, w, th, th / 2, hv ? T.accentH : T.accent, NOC); circle(x + w - SC(16), ty + SC(4), SC(12), T.onAccent); }
    else { rrect(x, ty, w, th, th / 2, hv ? T.ctlH : T.card, T.text2); circle(x + SC(4), ty + SC(4), SC(12), T.text2); }
    if (click_in(x - lw, ty, w + lw, th)) { *v = !*v; return 1; }
    return 0;
}
static int combo(int rx, int y, int h, int w, const char *value, int pop, int sel, int dis) {
    int ch = SC(32), x = rx - w, cyy = y + (h - ch) / 2, hv = !dis && hover(x, cyy, w, ch);
    rrect(x, cyy, w, ch, SC(4), hv ? T.ctlH : T.ctl, T.ctlB);
    textclip(x + SC(12), cyy + (ch - texth(fBody)) / 2, w - SC(44), value, dis ? T.text3 : T.text, fBody);
    icon(x + w - SC(32), cyy, SC(24), ch, I_CHEV, dis ? T.text3 : T.text2, fIconSm);
    if (!dis && click_in(x, cyy, w, ch)) { popup = popup == pop ? POP_NONE : pop; popX = x; popY = cyy + ch + SC(4); popW = w; popSel = sel; return 1; }
    return 0;
}
static int slider(int x, int y, int w, int h, int *v, int lo, int hi, int id) {
    int th = SC(4), ty = y + (h - th) / 2, span = hi - lo, fw = span > 0 ? w * (*v - lo) / span : 0, ch = 0, d = SC(20);
    rrect(x, ty, w, th, th / 2, T.text3, NOC); rrect(x, ty, fw, th, th / 2, T.accent, NOC);
    int hv = hover(x - d, y, w + 2 * d, h);
    circle(x + fw - d / 2, y + (h - d) / 2, d, T.dark ? 0x454545 : 0xFFFFFF);
    { int in = hv || dragId == id ? SC(14) : SC(10); circle(x + fw - in / 2, y + (h - in) / 2, in, T.accent); }
    if (click_in(x - d, y, w + 2 * d, h)) dragId = id;
    if (dragId == id) { if (!mdown) dragId = 0; else { int nv = lo + ((mx - x) * span + w / 2) / (w > 0 ? w : 1); if (nv < lo) nv = lo; if (nv > hi) nv = hi; if (nv != *v) { *v = nv; ch = 1; } } }
    return ch;
}
static int seg(int x, int y, int w, int h, const char **labels, int n, int *v) {
    int ch = 0, sw = w / n;
    rrect(x, y, w, h, SC(5), T.dark ? 0x1C1C1C : 0xEBEBEB, T.ctlB);
    for (int i = 0; i < n; i++) { int sx = x + i * sw, hv = hover(sx, y, sw, h);
        if (*v == i) { rrect(sx + SC(3), y + SC(3), sw - SC(6), h - SC(6), SC(4), T.ctl, T.ctlB); rrect(sx + (sw - SC(16)) / 2, y + h - SC(7), SC(16), SC(3), SC(2), T.accent, NOC); }
        else if (hv) rrect(sx + SC(3), y + SC(3), sw - SC(6), h - SC(6), SC(4), T.ctlH, NOC);
        textc(sx, y, sw, h, labels[i], T.text, *v == i ? fBold : fBody);
        if (click_in(sx, y, sw, h) && *v != i) { *v = i; ch = 1; } }
    return ch;
}
static void textbox(int x, int y, int w, int h, char *buf, int cap, int id, const char *hint, HFONT f) {
    int foc = focusId == id, hv = hover(x, y, w, h);
    rrect(x, y, w, h, SC(4), foc ? T.bg : hv ? T.ctlH : T.ctl, T.ctlB);
    fill(x + SC(3), y + h - (foc ? SC(2) : 1), w - SC(6), foc ? SC(2) : 1, foc ? T.accent : T.text3);
    int tx = x + SC(12);
    if (buf[0]) textclip(tx, y + (h - texth(f)) / 2, w - SC(24), buf, T.text, f); else if (!foc) textclip(tx, y + (h - texth(fBody)) / 2, w - SC(24), hint, T.text3, fBody);
    if (foc && (GetTickCount() / 530) % 2 == 0) { int cw = textw(buf, f); if (cw > w - SC(24)) cw = w - SC(24); fill(tx + cw + 1, y + SC(8), 1, h - SC(16), T.text); }
    if (click_in(x, y, w, h)) { focusId = id; focusBuf = buf; focusCap = cap; focusHit = 1; }
}
/* one settings card; the caller puts its control at the right edge (x + w - SC(16)) */
#define ROWH SC(66)
static void row(int x, int y, int w, WORD ic, const char *title, const char *desc, int reserve) {
    rrect(x, y, w, ROWH, SC(5), T.card, T.cardB);
    icon(x + SC(10), y, SC(36), ROWH, ic, T.text, fIcon);
    int tx = x + SC(56), tw = w - SC(56) - reserve - SC(32);
    if (desc) { int two = textw(desc, fCap) > tw;   /* a description that does not fit on one line gets two */
        textclip(tx, y + (two ? SC(7) : SC(13)), tw, title, T.text, fBody);
        if (two) textwrap(tx, y + SC(28), tw, 2, desc, T.text2, fCap); else textclip(tx, y + SC(34), tw, desc, T.text2, fCap); }
    else textclip(tx, y + (ROWH - texth(fBody)) / 2, tw, title, T.text, fBody);
}
static int pageW;
static int header(int x, int y, const char *title, const char *sub) {
    text(x, y, title, T.text, fTitle); y += SC(44);
    if (sub) { int ln = textwrap(x, y, pageW > 0 ? pageW : SC(900), 2, sub, T.text2, fBody); y += SC(26) + (ln - 1) * texth(fBody); }
    return y + SC(12);
}
static void section(int x, int *y, const char *s) { *y += SC(14); text(x, *y, s, T.text, fBold); *y += SC(28); }
