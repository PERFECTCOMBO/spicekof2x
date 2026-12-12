/* ---------------- updater (v1.0.3): signed releases ----------------
 * What it downloads   update2.txt + update2.sig, then the two files the manifest names (the new d3d9.dll and launcher).
 *                     Plain files over HTTPS from the project's GitHub releases. There is no archive and nothing is extracted.
 * What it trusts      only a manifest whose ECDSA P-256 signature verifies against updPub, the developer's public key
 *                     compiled into this launcher (upd_pubkey.h). The private key is not in the repository or in any build.
 * What it replaces    d3d9.dll and this launcher, after each downloaded file matched the size and SHA-256 in the signed
 *                     manifest twice: in memory, and again re-read from the staging folder (update_staging) on disk.
 * What it starts      this launcher's own path, on Restart, after checking that file against the signed manifest once more.
 * Older or equal versions are never installed. An interrupted update is finished or undone at the next start (upd_recover).
 * The decisions live in upd_core.h (unit tested); this file is the Windows I/O around them. */
#ifndef SPK_VER
#define SPK_VER "1.0.5"
#endif
#define UPD_HOST "github.com"
#define UPD_PATH "/PERFECTCOMBO/spicekof2x/releases/latest/download/"
#define UPD_PAGE "https://github.com/PERFECTCOMBO/spicekof2x/releases/latest"
#include "upd_pubkey.h"
static int updb_sha256(const unsigned char *msg, int len, unsigned char out[32]) { return cng_sha256(msg, len, out); }
static int updb_ecdsa_verify(const unsigned char pub[64], const unsigned char digest[32], const unsigned char sig[64]) { return cng_ecdsa_verify(pub, digest, sig); }
#include "upd_core.h"

enum { UPD_IDLE, UPD_CHECKING, UPD_NONE, UPD_AVAIL, UPD_LOADING, UPD_DONE, UPD_ERR, UPD_REPAIR };
static volatile int updState; static int updAuto = 1;
static char updErr[160]; static UpdManifest updM; static int updRecovered;

typedef struct { char dir[300], exe[320], src[320]; int abortAt; } UpdCtx;   /* src and abortAt are only ever set by the test build */
static UpdCtx updCtx;

static int http_get(const char *host, const char *path, char *buf, int cap) {
    void *(WINAPI *wo)(const WORD *, DWORD, const WORD *, const WORD *, DWORD) = SIMP(WinHttpOpen);
    void *(WINAPI *wc)(void *, const WORD *, WORD, DWORD) = SIMP(WinHttpConnect);
    void *(WINAPI *wr)(void *, const WORD *, const WORD *, const WORD *, const WORD *, const WORD **, DWORD) = SIMP(WinHttpOpenRequest);
    BOOL (WINAPI *ws)(void *, const WORD *, DWORD, void *, DWORD, DWORD, DWORD) = SIMP(WinHttpSendRequest);
    BOOL (WINAPI *wv)(void *, void *) = SIMP(WinHttpReceiveResponse);
    BOOL (WINAPI *wq)(void *, DWORD, const WORD *, void *, DWORD *, DWORD *) = SIMP(WinHttpQueryHeaders);
    BOOL (WINAPI *wd)(void *, void *, DWORD, DWORD *) = SIMP(WinHttpReadData);
    BOOL (WINAPI *wt)(void *, int, int, int, int) = SIMP(WinHttpSetTimeouts);
    BOOL (WINAPI *wx)(void *) = SIMP(WinHttpCloseHandle);
    static const WORD agent[] = {'s','p','i','c','e','k','o','f','2','x',0}, get[] = {'G','E','T',0};
    WORD wh[80], wp[300]; int i, n = -1; DWORD code = 0, sz = 4, got;
    if (!wo || !wc || !wr || !ws || !wv || !wq || !wd || !wx) return -1;
    for (i = 0; host[i] && i < 79; i++) wh[i] = (WORD)(unsigned char)host[i]; wh[i] = 0;
    for (i = 0; path[i] && i < 299; i++) wp[i] = (WORD)(unsigned char)path[i]; wp[i] = 0;
    void *se = wo(agent, 0, 0, 0, 0); if (se && wt) wt(se, 8000, 8000, 15000, 30000);
    void *co = se ? wc(se, wh, 443, 0) : 0, *rq = co ? wr(co, get, wp, 0, 0, 0, 0x00800000 /* WINHTTP_FLAG_SECURE: HTTPS with certificate validation */) : 0;
    if (rq && ws(rq, 0, 0, 0, 0, 0, 0) && wv(rq, 0) && wq(rq, 19 | 0x20000000, 0, &code, &sz, 0) && code == 200) {
        n = 0;
        for (;;) { got = 0; if (!wd(rq, buf + n, (DWORD)(cap - n), &got)) { n = -1; break; } if (!got) break; n += (int)got; if (n >= cap) { n = -3; break; } }   /* -3: longer than allowed */
    } else if (code == 404) n = -2;
    if (rq) wx(rq); if (co) wx(co); if (se) wx(se);
    return n;
}
/* ---- small file helpers ---- */
static int upd_exists(const char *p) { return GetFileAttributesA(p) != 0xFFFFFFFFu; }
static int upd_read(const char *path, char *buf, int cap) {   /* bytes read, -2 missing, -1 error, -3 longer than cap-1 */
    HANDLE (WINAPI *cf)(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE) = SIMP(CreateFileA);
    BOOL (WINAPI *rf)(HANDLE, void *, DWORD, DWORD *, void *) = SIMP(ReadFile);
    if (!cf || !rf) return -1;
    HANDLE f = cf(path, 0x80000000u, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return upd_exists(path) ? -1 : -2;
    int n = 0; DWORD got = 0;
    for (;;) { got = 0; if (!rf(f, buf + n, (DWORD)(cap - n), &got, 0)) { n = -1; break; } if (!got) break; n += (int)got; if (n >= cap) { n = -3; break; } }
    CloseHandle(f); return n;
}
static int upd_write(const char *path, const void *data, int len) {   /* written through to the disk before it counts */
    HANDLE (WINAPI *cf)(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE) = SIMP(CreateFileA);
    BOOL (WINAPI *wf)(HANDLE, const void *, DWORD, DWORD *, void *) = SIMP(WriteFile);
    BOOL (WINAPI *fl)(HANDLE) = SIMP(FlushFileBuffers);
    if (!cf || !wf) return 0;
    HANDLE f = cf(path, 0x40000000u, 0, 0, 2, 0x80 | 0x80000000u /* FILE_FLAG_WRITE_THROUGH */, 0); if (f == (HANDLE)-1) return 0;
    DWORD w = 0; int ok = wf(f, data, (DWORD)len, &w, 0) && w == (DWORD)len; if (ok && fl) fl(f); CloseHandle(f); return ok;
}
static int upd_move(const char *from, const char *to) { BOOL (WINAPI *mv)(const char *, const char *, DWORD) = SIMP(MoveFileExA); return mv && mv(from, to, 1 | 8 /* REPLACE_EXISTING | WRITE_THROUGH */); }
static void upd_del(const char *p) { BOOL (WINAPI *df)(const char *) = SIMP(DeleteFileA); if (df) df(p); }
static void upd_hex32(const unsigned char *b, char *out) { static const char hx[] = "0123456789abcdef"; for (int i = 0; i < 32; i++) { out[2 * i] = hx[b[i] >> 4]; out[2 * i + 1] = hx[b[i] & 15]; } out[64] = 0; }
/* is the file at path exactly the one the manifest describes? */
static int upd_file_is(const char *path, unsigned size, const unsigned char sha[32], char *buf, int cap) {
    int n = upd_read(path, buf, cap); return n > 0 && upd_file_check((const unsigned char *)buf, (unsigned)n, size, sha) == UPD_OK;
}
static int upd_fetch(const UpdCtx *c, const char *name, char *buf, int cap) {
#ifdef SPK_TEST
    if (c->src[0]) { char p[400]; wsprintfA(p, "%s%s", c->src, name); return upd_read(p, buf, cap); }
#endif
    { char p[200]; wsprintfA(p, "%s%s", UPD_PATH, name); return http_get(UPD_HOST, p, buf, cap); }
}
static void upd_paths(const UpdCtx *c, char *stg, char *dll, char *dllNew, char *dllBak, char *exeNew, char *exeOld, char *jrn) {
    wsprintfA(stg, "%supdate_staging", c->dir); wsprintfA(dll, "%sd3d9.dll", c->dir); wsprintfA(dllNew, "%supdate_staging\\d3d9.dll.new", c->dir);
    wsprintfA(dllBak, "%sd3d9_backup_before_update.dll", c->dir); wsprintfA(exeNew, "%supdate_staging\\launcher.exe.new", c->dir);
    wsprintfA(exeOld, "%sKOF XIII Launcher_old.exe", c->dir); wsprintfA(jrn, "%supdate_staging\\journal.txt", c->dir);
}
static void upd_cleanup(const UpdCtx *c) {
    char stg[340], dll[340], dllNew[360], dllBak[360], exeNew[360], exeOld[360], jrn[360]; BOOL (WINAPI *rd)(const char *) = SIMP(RemoveDirectoryA);
    upd_paths(c, stg, dll, dllNew, dllBak, exeNew, exeOld, jrn);
    upd_del(jrn); upd_del(dllNew); upd_del(exeNew); if (rd) rd(stg);
}
/* signed manifest -> *m. Returns an UPD_ code, or -2 when the release has no signed manifest at all, -1 when unreachable */
static int upd_check_core(const UpdCtx *c, UpdManifest *m) {
    static char txt[UPD_MANIFEST_MAX + 1]; char sig[200];   /* static: only one check runs at a time, and it keeps the stack small */
    int n = upd_fetch(c, "update2.txt", txt, sizeof txt); if (n == -2) return -2; if (n <= 0) return n == -3 ? UPD_E_MANIFEST : -1;
    int sn = upd_fetch(c, "update2.sig", sig, sizeof sig); if (sn == -2 || sn == -3) return UPD_E_SIG_FORMAT; if (sn <= 0) return -1;
    return upd_manifest_check(updPub, txt, n, sig, sn, SPK_VER, m);
}
/* download, verify, stage, verify again, swap. 0 = done; otherwise the reason (and nothing, or nothing lasting, was changed).
 * repair: only d3d9.dll is replaced (the launcher already is the manifest's version). */
static const char *upd_install_core(const UpdCtx *c, const UpdManifest *m, int repair) {
    BOOL (WINAPI *cp)(const char *, const char *, BOOL) = SIMP(CopyFileA);
    BOOL (WINAPI *md)(const char *, void *) = SIMP(CreateDirectoryA);
    static char stg[340], dll[340], dllNew[360], dllBak[360], exeNew[360], exeOld[360], jrn[360], j[900]; char h1[65], h2[65];
    const char *err = 0; int n, e, cap = (int)(m->d3d9Size > m->launcherSize ? m->d3d9Size : m->launcherSize) + 2;
    char *bd = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, (DWORD)cap) : 0, *bl = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, (DWORD)cap) : 0;
    HANDLE (WINAPI *gf)(HANDLE) = SIMP(GlobalFree);
    if (!cp || !md || !bd || !bl) { err = "Update could not start. Nothing was changed."; goto out; }
    upd_paths(c, stg, dll, dllNew, dllBak, exeNew, exeOld, jrn);
    /* 1. download; each file must be exactly the size and SHA-256 the signed manifest gives, and a Windows program */
    n = upd_fetch(c, "spicekof2x_d3d9.dll", bd, (int)m->d3d9Size + 1);
    if (n <= 0 && n != -3) { err = "The download failed. Nothing was changed. Try again later."; goto out; }
    if (n == -3 || (e = upd_file_check((const unsigned char *)bd, (unsigned)n, m->d3d9Size, m->d3d9Sha)) != UPD_OK) { err = upd_err_text(UPD_E_HASH); goto out; }
    if (!repair) {
        n = upd_fetch(c, "spicekof2x_launcher.exe", bl, (int)m->launcherSize + 1);
        if (n <= 0 && n != -3) { err = "The download failed. Nothing was changed. Try again later."; goto out; }
        if (n == -3 || (e = upd_file_check((const unsigned char *)bl, (unsigned)n, m->launcherSize, m->launcherSha)) != UPD_OK) { err = upd_err_text(UPD_E_HASH); goto out; }
    }
    if (!c->src[0] && FindWindowA(0, "spicekof2x - KOF XIII Climax")) { err = "Close the game first, then press Update again."; goto out; }
    /* 2. stage on disk, then read back and verify what is really there */
    md(stg, 0);
    if (!upd_write(dllNew, bd, (int)m->d3d9Size) || (!repair && !upd_write(exeNew, bl, (int)m->launcherSize))) { upd_cleanup(c); err = "Couldn't write to the game folder. Nothing was changed."; goto out; }
    if (!upd_file_is(dllNew, m->d3d9Size, m->d3d9Sha, bd, cap) || (!repair && !upd_file_is(exeNew, m->launcherSize, m->launcherSha, bl, cap))) { upd_cleanup(c); err = upd_err_text(UPD_E_HASH); goto out; }
    /* 3. journal: enough for the next start to finish or undo this, whichever launcher file gets started */
    upd_hex32(m->d3d9Sha, h1); upd_hex32(m->launcherSha, h2);
    n = wsprintfA(j, "exe=%s\r\nold=%s\r\nd3d9.size=%u\r\nd3d9.sha256=%s\r\nlauncher.size=%u\r\nlauncher.sha256=%s\r\nrepair=%d\r\n", c->exe, exeOld, m->d3d9Size, h1, m->launcherSize, h2, repair);
    if (!upd_write(jrn, j, n)) { upd_cleanup(c); err = "Couldn't write to the game folder. Nothing was changed."; goto out; }
    if (c->abortAt == 1) { err = "(test) stopped after staging"; goto out; }
    /* 4. swap. The running launcher cannot be overwritten, only renamed, so it becomes "..._old.exe" first */
    if (upd_exists(dll)) cp(dll, dllBak, 0);
    if (!repair) {
        if (!upd_move(c->exe, exeOld)) { upd_cleanup(c); err = "Couldn't replace the launcher. Nothing was changed."; goto out; }
        if (c->abortAt == 2) { err = "(test) stopped after moving the old launcher away"; goto out; }
        if (!upd_move(exeNew, c->exe)) { upd_move(exeOld, c->exe); upd_cleanup(c); err = "Couldn't replace the launcher. Nothing was changed."; goto out; }
        if (c->abortAt == 3) { err = "(test) stopped after replacing the launcher"; goto out; }
    }
    if (!upd_move(dllNew, dll)) {
        if (!repair) { upd_move(c->exe, exeNew); upd_move(exeOld, c->exe); }
        upd_cleanup(c); err = "Couldn't replace d3d9.dll (is the game open?). Nothing was changed."; goto out; }
    upd_cleanup(c);
out:
    if (gf) { if (bd) gf(bd); if (bl) gf(bl); }
    return err;
}
static int upd_path_eq(const char *p, const char *q) { for (;; p++, q++) { char a = *p, b = *q; if (a >= 'A' && a <= 'Z') a += 32; if (b >= 'A' && b <= 'Z') b += 32; if (a != b) return 0; if (!a) return 1; } }
/* At start: an update that was cut off (power loss, crash) is finished or undone.
 * 0 nothing to do, 1 undone (old version intact), 2 finished, 3 still pending (the game is open) */
static int upd_recover_core(const UpdCtx *c) {
    static char stg[340], dll[340], dllNew[360], dllBak[360], exeNew[360], exeOld[360], jrn[360], j[1000], exe[320], old[360]; char v[80];
    unsigned char shaD[32], shaL[32]; unsigned szD = 0, szL = 0; int n, repair = 0, cap = UPD_FILE_MAX + 2, r = 0; char *buf;
    HANDLE (WINAPI *gf)(HANDLE) = SIMP(GlobalFree);
    upd_paths(c, stg, dll, dllNew, dllBak, exeNew, exeOld, jrn);
    n = upd_read(jrn, j, sizeof j);
    if (n == -2) { if (upd_exists(stg)) upd_cleanup(c); return 0; }                      /* no journal: stray staged files are just removed */
    if (n <= 0 || upd_get(j, n, "exe", exe, sizeof exe) <= 0 || upd_get(j, n, "old", old, sizeof old) <= 0
        || upd_get(j, n, "d3d9.sha256", v, sizeof v) != 64 || !upd_hex(v, 64, shaD, 32) || upd_get(j, n, "launcher.sha256", v, sizeof v) != 64 || !upd_hex(v, 64, shaL, 32)
        || upd_get(j, n, "d3d9.size", v, sizeof v) <= 0 || !upd_uint(v, &szD) || upd_get(j, n, "launcher.size", v, sizeof v) <= 0 || !upd_uint(v, &szL)
        || szD > UPD_FILE_MAX || szL > UPD_FILE_MAX) {
        if (!upd_exists(c->exe) && upd_exists(exeOld)) upd_move(exeOld, c->exe);          /* unreadable journal: keep the old version */
        upd_cleanup(c); return 1; }
    if (upd_get(j, n, "repair", v, sizeof v) == 1) repair = v[0] == '1';
    /* the journal is only a note to ourselves. It may name nothing but a launcher file directly inside this folder, and it is
     * only acted on by that launcher or by the "_old" copy next to it. */
    { int dl = 0, ok = 1, same, isOld; while (c->dir[dl]) dl++;
      for (int i = 0; i < dl && ok; i++) { char a = exe[i], b = c->dir[i]; if (a >= 'A' && a <= 'Z') a += 32; if (b >= 'A' && b <= 'Z') b += 32; if (a != b) ok = 0; }
      for (int i = dl; ok && exe[i]; i++) if (exe[i] == '\\' || exe[i] == '/' || exe[i] == ':') ok = 0;
      same = upd_path_eq(exe, c->exe); isOld = upd_path_eq(c->exe, exeOld);
      if (!ok || (!same && !isOld)) { upd_cleanup(c); return 1; } }
    scpy(old, exeOld, sizeof old);
    buf = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, (DWORD)cap) : 0; if (!buf) return 0;
    if (!upd_exists(exe)) {                                                              /* cut off between the two launcher renames */
        if (upd_exists(old)) upd_move(old, exe);
        upd_cleanup(c); r = 1; }
    else if (repair || upd_file_is(exe, szL, shaL, buf, cap)) {                          /* the launcher is the new one: the dll must follow */
        if (upd_file_is(dll, szD, shaD, buf, cap)) { upd_cleanup(c); r = 2; }
        else if (upd_file_is(dllNew, szD, shaD, buf, cap)) {
            if (!c->src[0] && FindWindowA(0, "spicekof2x - KOF XIII Climax")) r = 3;
            else if (upd_move(dllNew, dll)) { upd_cleanup(c); r = 2; }
            else r = 3; }
        else { upd_cleanup(c); r = 1; }                                                  /* staged dll gone or damaged: "Check now" offers a repair */
    } else { upd_cleanup(c); r = 1; }                                                    /* nothing had been swapped yet */
    if (gf) gf(buf);
    return r;
}

/* ---------------- threads and UI ---------------- */
static void upd_fail(const char *why) { scpy(updErr, why, sizeof updErr); updState = UPD_ERR; }
static DWORD WINAPI upd_check_thread(void *arg) {
    int r; (void)arg;
    r = upd_check_core(&updCtx, &updM);
    if (r == UPD_OK) updState = UPD_AVAIL;
    else if (r == UPD_SAME) {   /* this version: make sure the dll next to us is the one that belongs to it */
        char dll[340]; wsprintfA(dll, "%sd3d9.dll", updCtx.dir); char *b = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, UPD_FILE_MAX + 2) : 0; HANDLE (WINAPI *gf)(HANDLE) = SIMP(GlobalFree);
        updState = (b && upd_exists(dll) && !upd_file_is(dll, updM.d3d9Size, updM.d3d9Sha, b, UPD_FILE_MAX + 2)) ? UPD_REPAIR : UPD_NONE; if (b && gf) gf(b); }
    else if (r == -2 || r == UPD_E_NOT_NEWER) updState = UPD_NONE;
    else if (r == -1) upd_fail("Couldn't reach the update page. Check your internet connection.");
    else upd_fail(upd_err_text(r));
    InvalidateRect(hwnd, 0, 0); return 0;
}
static DWORD WINAPI upd_install_thread(void *arg) {
    const char *e = upd_install_core(&updCtx, &updM, (int)(unsigned)arg);
    if (e) upd_fail(e); else updState = UPD_DONE;
    InvalidateRect(hwnd, 0, 0); return 0;
}
static void upd_spawn(DWORD (WINAPI *fn)(void *), void *arg) {
    HANDLE (WINAPI *ct)(void *, DWORD, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *) = SIMP(CreateThread);
    HANDLE h = ct ? ct(0, 0, fn, arg, 0, 0) : 0; if (h) CloseHandle(h); else upd_fail("Update could not start.");
}
static void upd_check(void) { if (updState == UPD_CHECKING || updState == UPD_LOADING || updState == UPD_DONE) return; updState = UPD_CHECKING; upd_spawn(upd_check_thread, 0); }
static void upd_install(void) {
    char m[2400]; int repair = updState == UPD_REPAIR;
    if (updState != UPD_AVAIL && !repair) return;
    if (gameRunning) { msgbox("Close the game first, then press Update again.", "Update", 0x30); return; }
    if (repair) sfmt(m, sizeof m, TR("The d3d9.dll in this folder is not the one that belongs to version %s.\n\nDownload the right one from the project's GitHub page and replace it? The current file is kept as d3d9_backup_before_update.dll."), updM.version);
    else { char hd[160]; sfmt(hd, sizeof hd, TR("Install version %s?"), updM.version);
        sfmt(m, sizeof m, "%s\n\n%s%s%s%s%s", hd, updM.notes, updM.notes[0] ? "\n\n" : "", updM.netplay ? TR("For online play the other player needs this update too.") : "", updM.netplay ? "\n\n" : "",
             TR("This release is signed by the mod's developer. It downloads the new d3d9.dll and launcher from the project's GitHub page and replaces the ones in this folder. The current files are kept as d3d9_backup_before_update.dll and \"KOF XIII Launcher_old.exe\".")); }
    if (msgbox(m, "Update", 0x24) != 6) return;
    updState = UPD_LOADING; upd_spawn(upd_install_thread, (void *)(unsigned)repair);
}
static void upd_restart(void) {
    char cmd[340]; SI_ si; PI_ pi;
    { char *b = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, UPD_FILE_MAX + 2) : 0;   /* start only the file the signed manifest describes */
      if (!b || !upd_file_is(updCtx.exe, updM.launcherSize, updM.launcherSha, b, UPD_FILE_MAX + 2)) { upd_fail("The launcher file changed after the update. Start it yourself from the game folder."); return; } }
    for (unsigned i = 0; i < sizeof si; i++) ((char *)&si)[i] = 0; si.cb = sizeof si;
    wsprintfA(cmd, "\"%s\"", updCtx.exe);
    if (CreateProcessA(updCtx.exe, cmd, 0, 0, 0, 0, 0, updCtx.dir, &si, &pi)) { CloseHandle(pi.hp); CloseHandle(pi.ht); ExitProcess(0); }
    upd_fail("Couldn't start the new launcher. Start it yourself from the game folder.");
}
static void upd_startup(void) {   /* called once the window exists */
    DWORD n = GetModuleFileNameA(0, updCtx.exe, 299); updCtx.exe[n] = 0; scpy(updCtx.dir, gdir, sizeof updCtx.dir);
#ifdef SPK_TEST
    GetPrivateProfileStringA("Update", "TestSource", "", updCtx.src, sizeof updCtx.src, ini);   /* test build: a local folder stands in for the release page */
#endif
    updRecovered = upd_recover_core(&updCtx);
    if (updRecovered == 1) set_status("An update was interrupted earlier. The previous version was kept.");
    else if (updRecovered == 2) set_status("An interrupted update was finished.");
    else if (updRecovered == 3) set_status("An update is waiting: close the game, then start the launcher again.");
    updAuto = GetPrivateProfileIntA("Update", "Check", 1, ini) != 0; if (updAuto) upd_check();
#ifdef SPK_TEST
    if (GetPrivateProfileIntA("Update", "TestShowAvail", 0, ini)) { updState = UPD_AVAIL; scpy(updM.version, "9.9.9", sizeof updM.version); }   /* test build: show the "update available" note without a release */
#endif
}
static int upd_rows(int x, int y, int w) {
    int rx = x + w - SC(16); char t[600]; const char *d; int s = updState;
    if (s == UPD_AVAIL) { sfmt(t, sizeof t, TR("Version %s is available (signed release). You have %s."), updM.version, SPK_VER); d = t; }
    else if (s == UPD_REPAIR) d = "The d3d9.dll in this folder does not belong to this version. Repair downloads the right one.";
    else if (s == UPD_CHECKING) d = "Checking...";
    else if (s == UPD_LOADING) d = "Downloading, verifying and installing...";
    else if (s == UPD_DONE) { sfmt(t, sizeof t, TR("Version %s is installed. Restart the launcher to use it."), updM.version); d = t; }
    else if (s == UPD_ERR) d = updErr;
    else if (s == UPD_NONE) { sfmt(t, sizeof t, TR("You have the newest version (%s)."), SPK_VER); d = t; }
    else { sfmt(t, sizeof t, TR("Version %s. Looks at the project's GitHub page for a newer signed release."), SPK_VER); d = t; }
    row(x, y, w, I_GLOBE, "Updates", d, SC(150));
    if (s == UPD_AVAIL || s == UPD_REPAIR) { if (button(rx - SC(140), y + (ROWH - SC(34)) / 2, SC(140), SC(34), s == UPD_REPAIR ? "Repair" : "Update", 1, 0, 0)) upd_install(); }
    else if (s == UPD_DONE) { if (button(rx - SC(140), y + (ROWH - SC(34)) / 2, SC(140), SC(34), "Restart", 1, 0, 0)) upd_restart(); }
    else if (button(rx - SC(140), y + (ROWH - SC(34)) / 2, SC(140), SC(34), "Check now", 0, s == UPD_CHECKING || s == UPD_LOADING, 0)) upd_check();
    y += ROWH + SC(4);
    row(x, y, w, I_CLOCK, "Check when the launcher starts", "Only looks. Nothing is installed unless you press Update.", SC(110));
    if (toggle(rx, y, ROWH, &updAuto)) { WritePrivateProfileStringA("Update", "Check", updAuto ? "1" : "0", ini); WritePrivateProfileStringA(0, 0, 0, ini); }
    y += ROWH + SC(4);
    row(x, y, w, I_DOC, "Release page", "Opens the official download page in your browser, to update by hand", SC(130));
    if (button(rx - SC(120), y + (ROWH - SC(32)) / 2, SC(120), SC(32), "Open", 0, 0, 0)) ShellExecuteA(hwnd, "open", UPD_PAGE, 0, 0, 1);
    return y + ROWH;
}
