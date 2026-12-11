/* ---------------- updater: looks at the newest GitHub release of the project and installs it on request ----------------
 * A release carries three extra files: update.txt, spicekof2x_d3d9.dll, spicekof2x_launcher.exe.
 * update.txt lines:  version=1.1   netplay=1 (both players must update)   notes=...   d3d9=<sha256>   launcher=<sha256>
 * Nothing is installed unless the person presses Update. Downloads are only taken from UPD_HOST over HTTPS and must
 * match the SHA-256 in update.txt. The replaced files are kept as d3d9_backup_before_update.dll and "KOF XIII Launcher_old.exe". */
#define SPK_VER "1.0.2"
#define UPD_HOST "github.com"
#define UPD_PATH "/PERFECTCOMBO/spicekof2x/releases/latest/download/"
enum { UPD_IDLE, UPD_CHECKING, UPD_NONE, UPD_AVAIL, UPD_LOADING, UPD_DONE, UPD_ERR };
static volatile int updState; static int updAuto = 1, updNetplay;
static char updVer[24], updNotes[120], updErr[120], updShaD[72], updShaL[72];

static int http_get(const char *host, const char *path, char *buf, int cap) {
    void *(WINAPI *wo)(const WORD *, DWORD, const WORD *, const WORD *, DWORD) = dyn("winhttp.dll", "WinHttpOpen");
    void *(WINAPI *wc)(void *, const WORD *, WORD, DWORD) = dyn("winhttp.dll", "WinHttpConnect");
    void *(WINAPI *wr)(void *, const WORD *, const WORD *, const WORD *, const WORD *, const WORD **, DWORD) = dyn("winhttp.dll", "WinHttpOpenRequest");
    BOOL (WINAPI *ws)(void *, const WORD *, DWORD, void *, DWORD, DWORD, DWORD) = dyn("winhttp.dll", "WinHttpSendRequest");
    BOOL (WINAPI *wv)(void *, void *) = dyn("winhttp.dll", "WinHttpReceiveResponse");
    BOOL (WINAPI *wq)(void *, DWORD, const WORD *, void *, DWORD *, DWORD *) = dyn("winhttp.dll", "WinHttpQueryHeaders");
    BOOL (WINAPI *wd)(void *, void *, DWORD, DWORD *) = dyn("winhttp.dll", "WinHttpReadData");
    BOOL (WINAPI *wt)(void *, int, int, int, int) = dyn("winhttp.dll", "WinHttpSetTimeouts");
    BOOL (WINAPI *wx)(void *) = dyn("winhttp.dll", "WinHttpCloseHandle");
    static const WORD agent[] = {'s','p','i','c','e','k','o','f','2','x',0}, get[] = {'G','E','T',0};
    WORD wh[80], wp[300]; int i, n = -1; DWORD code = 0, sz = 4, got;
    if (!wo || !wc || !wr || !ws || !wv || !wq || !wd || !wx) return -1;
    for (i = 0; host[i] && i < 79; i++) wh[i] = (WORD)(unsigned char)host[i]; wh[i] = 0;
    for (i = 0; path[i] && i < 299; i++) wp[i] = (WORD)(unsigned char)path[i]; wp[i] = 0;
    void *se = wo(agent, 0, 0, 0, 0); if (se && wt) wt(se, 8000, 8000, 15000, 30000);
    void *co = se ? wc(se, wh, 443, 0) : 0, *rq = co ? wr(co, get, wp, 0, 0, 0, 0x00800000) : 0;
    if (rq && ws(rq, 0, 0, 0, 0, 0, 0) && wv(rq, 0) && wq(rq, 19 | 0x20000000, 0, &code, &sz, 0) && code == 200) {
        n = 0;
        for (;;) { got = 0; if (!wd(rq, buf + n, (DWORD)(cap - n), &got)) { n = -1; break; } if (!got) break; n += (int)got; if (n >= cap) { n = -1; break; } }
    } else if (code == 404) n = -2;
    if (rq) wx(rq); if (co) wx(co); if (se) wx(se);
    return n;
}
static int sha256_hex(const void *data, int len, char *out) {
    BOOL (WINAPI *ca)(void **, const char *, const char *, DWORD, DWORD) = dyn("advapi32.dll", "CryptAcquireContextA");
    BOOL (WINAPI *ch)(void *, DWORD, void *, DWORD, void **) = dyn("advapi32.dll", "CryptCreateHash");
    BOOL (WINAPI *hd)(void *, const void *, DWORD, DWORD) = dyn("advapi32.dll", "CryptHashData");
    BOOL (WINAPI *gp)(void *, DWORD, void *, DWORD *, DWORD) = dyn("advapi32.dll", "CryptGetHashParam");
    BOOL (WINAPI *dh)(void *) = dyn("advapi32.dll", "CryptDestroyHash");
    BOOL (WINAPI *rc)(void *, DWORD) = dyn("advapi32.dll", "CryptReleaseContext");
    void *pr = 0, *hh = 0; unsigned char dg[32]; DWORD dl = 32; int ok = 0; static const char hx[] = "0123456789abcdef";
    if (!ca || !ch || !hd || !gp || !dh || !rc) return 0;
    if (ca(&pr, 0, 0, 24, 0xF0000000u)) {
        if (ch(pr, 0x800c, 0, 0, &hh)) { if (hd(hh, data, (DWORD)len, 0) && gp(hh, 2, dg, &dl, 0) && dl == 32) ok = 1; dh(hh); }
        rc(pr, 0); }
    if (ok) { for (int i = 0; i < 32; i++) { out[2 * i] = hx[dg[i] >> 4]; out[2 * i + 1] = hx[dg[i] & 15]; } out[64] = 0; }
    return ok;
}
/* value of "key=" in a small text file; printable ASCII only, trimmed */
static int man_get(const char *txt, const char *key, char *out, int cap) {
    int kl = 0; while (key[kl]) kl++; out[0] = 0;
    for (const char *p = txt; *p;) {
        int m = 1; for (int i = 0; i < kl; i++) if (p[i] != key[i]) { m = 0; break; }
        if (m && p[kl] == '=') { p += kl + 1; int n = 0; while (*p && *p != '\r' && *p != '\n' && n < cap - 1) { unsigned char c = (unsigned char)*p++; out[n++] = (c < 32 || c > 126) ? ' ' : (char)c; }
            while (n && out[n - 1] == ' ') n--; out[n] = 0; return n; }
        while (*p && *p != '\n') p++; if (*p) p++;
    }
    return 0;
}
static int ver_cmp(const char *a, const char *b) {   /* "1.2.3" style; >0 when a is newer */
    for (int k = 0; k < 4; k++) { int x = 0, y = 0;
        while (*a >= '0' && *a <= '9') x = x * 10 + (*a++ - '0'); while (*b >= '0' && *b <= '9') y = y * 10 + (*b++ - '0');
        if (x != y) return x - y; if (*a == '.') a++; if (*b == '.') b++; }
    return 0;
}
static int hex_ok(char *s) { int n = 0; for (; s[n]; n++) { char c = s[n]; if (c >= 'A' && c <= 'F') s[n] = c = (char)(c + 32); if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0; } return n == 64; }
static int seq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int upd_write(const char *path, const void *data, int len) {
    HANDLE (WINAPI *cf)(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE) = dyn("kernel32.dll", "CreateFileA");
    BOOL (WINAPI *wf)(HANDLE, const void *, DWORD, DWORD *, void *) = dyn("kernel32.dll", "WriteFile");
    if (!cf || !wf) return 0;
    HANDLE f = cf(path, 0x40000000u, 0, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return 0;
    DWORD w = 0; int ok = wf(f, data, (DWORD)len, &w, 0) && w == (DWORD)len; CloseHandle(f); return ok;
}
static void upd_fail(const char *why) { scpy(updErr, why, sizeof updErr); updState = UPD_ERR; }
static DWORD WINAPI upd_check_thread(void *arg) {
    char txt[2048], v[24]; (void)arg;
    int n = http_get(UPD_HOST, UPD_PATH "update.txt", txt, sizeof txt - 1);
    if (n == -2) { updState = UPD_NONE; InvalidateRect(hwnd, 0, 0); return 0; }      /* no release with update files yet */
    if (n <= 0) { upd_fail("Couldn't reach the update page. Check your internet connection."); InvalidateRect(hwnd, 0, 0); return 0; }
    txt[n] = 0;
    if (!man_get(txt, "version", v, sizeof v) || v[0] < '0' || v[0] > '9') { upd_fail("The update information could not be read."); InvalidateRect(hwnd, 0, 0); return 0; }
    if (ver_cmp(v, SPK_VER) <= 0) { updState = UPD_NONE; InvalidateRect(hwnd, 0, 0); return 0; }
    man_get(txt, "d3d9", updShaD, sizeof updShaD); man_get(txt, "launcher", updShaL, sizeof updShaL); man_get(txt, "notes", updNotes, sizeof updNotes);
    { char t[8]; man_get(txt, "netplay", t, sizeof t); updNetplay = t[0] == '1'; }
    if (!hex_ok(updShaD) || !hex_ok(updShaL)) { upd_fail("The update information could not be read."); InvalidateRect(hwnd, 0, 0); return 0; }
    scpy(updVer, v, sizeof updVer); updState = UPD_AVAIL; InvalidateRect(hwnd, 0, 0); return 0;
}
static DWORD WINAPI upd_install_thread(void *arg) {
    BOOL (WINAPI *mv)(const char *, const char *, DWORD) = dyn("kernel32.dll", "MoveFileExA");
    BOOL (WINAPI *cp)(const char *, const char *, BOOL) = dyn("kernel32.dll", "CopyFileA");
    BOOL (WINAPI *df)(const char *) = dyn("kernel32.dll", "DeleteFileA");
    char *bd = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, 4 << 20) : 0, *bl = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, 4 << 20) : 0;
    char sha[72], me[300], dll[360], dllNew[360], dllBak[360], exeNew[360], exeOld[360]; (void)arg;
    if (!mv || !cp || !df || !bd || !bl) { upd_fail("Update could not start."); goto out; }
    int nd = http_get(UPD_HOST, UPD_PATH "spicekof2x_d3d9.dll", bd, 4 << 20), nl = nd > 0 ? http_get(UPD_HOST, UPD_PATH "spicekof2x_launcher.exe", bl, 4 << 20) : -1;
    if (nd <= 0 || nl <= 0) { upd_fail("The download failed. Nothing was changed. Try again later."); goto out; }
    if (!sha256_hex(bd, nd, sha) || !seq(sha, updShaD) || !sha256_hex(bl, nl, sha) || !seq(sha, updShaL) || bd[0] != 'M' || bd[1] != 'Z' || bl[0] != 'M' || bl[1] != 'Z') {
        upd_fail("The downloaded files did not match the release. Nothing was changed."); goto out; }
    if (FindWindowA(0, "spicekof2x - KOF XIII Climax")) { upd_fail("Close the game first, then press Update again."); goto out; }
    { DWORD n = GetModuleFileNameA(0, me, 299); me[n] = 0; }
    wsprintfA(dll, "%sd3d9.dll", gdir); wsprintfA(dllNew, "%sd3d9_update.tmp", gdir); wsprintfA(dllBak, "%sd3d9_backup_before_update.dll", gdir);
    wsprintfA(exeNew, "%slauncher_update.tmp", gdir); wsprintfA(exeOld, "%sKOF XIII Launcher_old.exe", gdir);
    if (!upd_write(dllNew, bd, nd) || !upd_write(exeNew, bl, nl)) { df(dllNew); df(exeNew); upd_fail("Couldn't write to the game folder. Nothing was changed."); goto out; }
    cp(dll, dllBak, 0);
    if (!mv(me, exeOld, 1)) { df(dllNew); df(exeNew); upd_fail("Couldn't replace the launcher. Nothing was changed."); goto out; }
    if (!mv(exeNew, me, 1)) { mv(exeOld, me, 1); df(dllNew); df(exeNew); upd_fail("Couldn't replace the launcher. Nothing was changed."); goto out; }
    if (!mv(dllNew, dll, 1)) { mv(me, exeNew, 1); mv(exeOld, me, 1); df(dllNew); df(exeNew); upd_fail("Couldn't replace d3d9.dll (is the game open?). Nothing was changed."); goto out; }
    updState = UPD_DONE;
out:
    InvalidateRect(hwnd, 0, 0); return 0;
}
static void upd_spawn(DWORD (WINAPI *fn)(void *)) {
    HANDLE (WINAPI *ct)(void *, DWORD, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *) = dyn("kernel32.dll", "CreateThread");
    HANDLE h = ct ? ct(0, 0, fn, 0, 0, 0) : 0; if (h) CloseHandle(h); else upd_fail("Update could not start.");
}
static void upd_check(void) { if (updState == UPD_CHECKING || updState == UPD_LOADING || updState == UPD_DONE) return; updState = UPD_CHECKING; upd_spawn(upd_check_thread); }
static void upd_install(void) {
    char m[420];
    if (updState != UPD_AVAIL) return;
    if (gameRunning) { MessageBoxA(hwnd, "Close the game first, then press Update again.", "Update", 0x30); return; }
    wsprintfA(m, "Install version %s?\n\n%s%s%sThis downloads the new d3d9.dll and launcher from the project's GitHub page and replaces the ones in this folder. "
                 "The current files are kept as d3d9_backup_before_update.dll and \"KOF XIII Launcher_old.exe\".",
              updVer, updNotes, updNotes[0] ? "\n\n" : "", updNetplay ? "For online play the other player needs this update too.\n\n" : "");
    if (MessageBoxA(hwnd, m, "Update", 0x24) != 6) return;
    updState = UPD_LOADING; upd_spawn(upd_install_thread);
}
static void upd_restart(void) {
    char me[300], cmd[320]; SI_ si; PI_ pi; DWORD n = GetModuleFileNameA(0, me, 299); me[n] = 0;
    for (unsigned i = 0; i < sizeof si; i++) ((char *)&si)[i] = 0; si.cb = sizeof si;
    wsprintfA(cmd, "\"%s\"", me);
    if (CreateProcessA(0, cmd, 0, 0, 0, 0, 0, gdir, &si, &pi)) { CloseHandle(pi.hp); CloseHandle(pi.ht); ExitProcess(0); }
}
static int upd_rows(int x, int y, int w) {
    int rx = x + w - SC(16); char t[200]; const char *d; int s = updState;
    if (s == UPD_AVAIL) { wsprintfA(t, "Version %s is available. You have %s.", updVer, SPK_VER); d = t; }
    else if (s == UPD_CHECKING) d = "Checking...";
    else if (s == UPD_LOADING) d = "Downloading and installing...";
    else if (s == UPD_DONE) { wsprintfA(t, "Version %s is installed. Restart the launcher to use it.", updVer); d = t; }
    else if (s == UPD_ERR) d = updErr;
    else if (s == UPD_NONE) d = "You have the newest version (" SPK_VER ").";
    else d = "Version " SPK_VER ". Looks at the project's GitHub page for a newer one.";
    row(x, y, w, I_GLOBE, "Updates", d, SC(150));
    if (s == UPD_AVAIL) { if (button(rx - SC(140), y + (ROWH - SC(34)) / 2, SC(140), SC(34), "Update", 1, 0, 0)) upd_install(); }
    else if (s == UPD_DONE) { if (button(rx - SC(140), y + (ROWH - SC(34)) / 2, SC(140), SC(34), "Restart", 1, 0, 0)) upd_restart(); }
    else if (button(rx - SC(140), y + (ROWH - SC(34)) / 2, SC(140), SC(34), "Check now", 0, s == UPD_CHECKING || s == UPD_LOADING, 0)) upd_check();
    y += ROWH + SC(4);
    row(x, y, w, I_CLOCK, "Check when the launcher starts", "Only looks. Nothing is installed unless you press Update.", SC(110));
    if (toggle(rx, y, ROWH, &updAuto)) { WritePrivateProfileStringA("Update", "Check", updAuto ? "1" : "0", ini); WritePrivateProfileStringA(0, 0, 0, ini); }
    return y + ROWH;
}
