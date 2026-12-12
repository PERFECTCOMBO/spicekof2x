/* wintest.h - test build only. Started as "KOF XIII UpdTest.exe", the launcher runs these checks on real Windows and writes
 * wintest_results.txt next to itself, then exits (no window):
 *   1. known-answer tests of the Windows CNG backend (secb_cng.h) against published vectors,
 *   2. the secure channel (spk_sec.h) end to end over CNG,
 *   3. the updater's file handling (upd.h) in sandbox folders under update_tests\ - never in the game folder itself:
 *      signature / package / version refusals, a full install, interruptions at each step followed by recovery. */
#include "spk_sec.h"
static char wtOut[60000]; static int wtN, wtFail, wtChecks;
static void wt_line(const char *s) { while (*s && wtN < (int)sizeof wtOut - 3) wtOut[wtN++] = *s++; wtOut[wtN++] = '\r'; wtOut[wtN++] = '\n'; }
static void wt_check(int ok, const char *name) { char b[300]; wtChecks++; if (!ok) wtFail++; wsprintfA(b, "%s  %s", ok ? "pass" : "FAIL", name); wt_line(b); }
static int wt_eq(const void *a, const void *b, int n) { const unsigned char *p = a, *q = b; for (int i = 0; i < n; i++) if (p[i] != q[i]) return 0; return 1; }
static void wt_unhex(const char *h, unsigned char *o) { for (int i = 0; h[2 * i]; i++) o[i] = (unsigned char)(upd_hexval(h[2 * i]) * 16 + upd_hexval(h[2 * i + 1])); }

static void wt_crypto(void) {
    unsigned char k[64], m[128], o[64], t[16], want[64];
    wt_line("== 1. Windows CNG backend, known answers ==");
    wt_check(cng_init(), "bcrypt.dll loaded from the system folder, algorithms opened");
    { unsigned char z[32]; int same = 0; unsigned char a[32], b[32]; for (int i = 0; i < 32; i++) z[i] = 0; secb_rand(a, 32); secb_rand(b, 32); same = wt_eq(a, b, 32) || wt_eq(a, z, 32); wt_check(!same, "system RNG returns different non-zero values"); }
    cng_sha256((const unsigned char *)"abc", 3, o); wt_unhex("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", want); wt_check(wt_eq(o, want, 32), "SHA-256(\"abc\") (FIPS 180-4)");
    for (int i = 0; i < 20; i++) k[i] = 0x0b; secb_hmac(k, 20, (const unsigned char *)"Hi There", 8, o); wt_unhex("b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7", want); wt_check(wt_eq(o, want, 32), "HMAC-SHA256 (RFC 4231 test case 1)");
    secb_hmac((const unsigned char *)"Jefe", 4, (const unsigned char *)"what do ya want for nothing?", 28, o); wt_unhex("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", want); wt_check(wt_eq(o, want, 32), "HMAC-SHA256 (RFC 4231 test case 2)");
    { SecAead a; unsigned char key[32], iv[12], pt[16], ct[16], aad[1];   /* AES-256-GCM, all-zero key/iv/block: the McGrew-Viega test case 14 */
      for (int i = 0; i < 32; i++) key[i] = 0; for (int i = 0; i < 12; i++) iv[i] = 0; for (int i = 0; i < 16; i++) pt[i] = 0;
      wt_check(secb_aead_set(&a, key) && secb_aead(&a, 1, iv, aad, 0, pt, 16, ct, t), "AES-256-GCM encrypt runs");
      wt_unhex("cea7403d4d606b6e074ec5d3baf39d18", want); wt_check(wt_eq(ct, want, 16), "AES-256-GCM ciphertext (GCM spec test case 14)");
      wt_unhex("d0d1c8a799996bf0265b98b5d48ab919", want); wt_check(wt_eq(t, want, 16), "AES-256-GCM tag (GCM spec test case 14)");
      wt_check(secb_aead(&a, 0, iv, aad, 0, ct, 16, m, t) && wt_eq(m, pt, 16), "AES-256-GCM decrypt verifies");
      t[3] ^= 1; wt_check(!secb_aead(&a, 0, iv, aad, 0, ct, 16, m, t), "AES-256-GCM refuses a wrong tag"); t[3] ^= 1;
      ct[5] ^= 1; wt_check(!secb_aead(&a, 0, iv, aad, 0, ct, 16, m, t), "AES-256-GCM refuses changed ciphertext"); ct[5] ^= 1;
      aad[0] = 7; wt_check(!secb_aead(&a, 0, iv, aad, 1, ct, 16, m, t), "AES-256-GCM refuses changed additional data");
      secb_aead_free(&a); }
}
static unsigned char wtA[5000], wtB[5000], wtR[64];
static int wt_hs(Sec *h, Sec *j) { unsigned char hj[64], hh[64], d[200]; int ol, rep, r;
    if (sec_hello_make(j, 0, hj) != SEC_HELLO_LEN) return 0;
    if (sec_recv(h, 1, 0x0200007f, 7010, 1000, hj, SEC_HELLO_LEN, wtA, &ol, &rep, hh) != SEC_HELLO || !rep) return 0;
    if (sec_recv(j, 1, 0x0100007f, 7000, 1000, hh, SEC_HELLO_LEN, wtA, &ol, &rep, wtR) != SEC_HELLO || !j->keyed) return 0;
    r = sec_seal(j, 1, (const unsigned char *)"first", 6, d); if (r != 6 + SEC_OVERHEAD) return 0;
    return sec_recv(h, 1, 0x0200007f, 7010, 1000, d, r, wtA, &ol, &rep, wtR) == SEC_DATA && ol == 6 && h->locked; }
static void wt_channel(void) {
    unsigned char s1[16], s2[16]; Sec h, j, x; int n, ol, rep, bad;
    wt_line(""); wt_line("== 2. secure channel over CNG ==");
    secb_rand(s1, 16); secb_rand(s2, 16); sec_init(&h, s1, 1); sec_init(&j, s1, 2);
    wt_check(wt_hs(&h, &j), "handshake, first data packet verified, host locked");
    n = sec_seal(&h, 1, (const unsigned char *)"to joiner", 10, wtB); wt_check(sec_recv(&j, 1, 0x0100007f, 7000, 1000, wtB, n, wtA, &ol, &rep, wtR) == SEC_DATA && ol == 10 && wt_eq(wtA, "to joiner", 10), "host to joiner");
    n = sec_seal(&j, 2, (const unsigned char *)"rollback", 8, wtB); wt_check(sec_recv(&h, 2, 0x0200007f, 7011, 1000, wtB, n, wtA, &ol, &rep, wtR) == SEC_DATA && ol == 8, "rollback channel");
    wt_check(sec_recv(&h, 2, 0x0200007f, 7011, 1000, wtB, n, wtA, &ol, &rep, wtR) == SEC_DROP, "duplicate dropped");
    n = sec_seal(&j, 1, (const unsigned char *)"payload-payload", 15, wtB); bad = 0;
    for (int i = 0; i < n; i++) { unsigned char c[100]; for (int q = 0; q < n; q++) c[q] = wtB[q]; c[i] ^= 0x20; if (sec_recv(&h, 1, 0x0200007f, 7010, 1000, c, n, wtA, &ol, &rep, wtR) == SEC_DATA) bad++; }
    wt_check(bad == 0, "a flipped bit anywhere in a packet is rejected");
    bad = 0; for (int l = 0; l < n; l++) if (sec_recv(&h, 1, 0x0200007f, 7010, 1000, wtB, l, wtA, &ol, &rep, wtR) == SEC_DATA) bad++; wt_check(bad == 0, "truncated packets rejected");
    wt_check(sec_recv(&h, 1, 0x0200007f, 7010, 1000, wtB, n, wtA, &ol, &rep, wtR) == SEC_DATA, "the untouched packet still verifies");
    sec_init(&x, s2, 2); { unsigned char hx[64], hh[64]; Sec h2; sec_init(&h2, s1, 1); sec_hello_make(&x, 0, hx);
      wt_check(sec_recv(&h2, 1, 0x0200007f, 7010, 1000, hx, SEC_HELLO_LEN, wtA, &ol, &rep, hh) == SEC_DROP && !rep, "hello made with another secret ignored"); sec_close(&h2); }
    { Sec h2, j2; unsigned char old[100]; int no; no = sec_seal(&j, 1, (const unsigned char *)"old", 3, old); sec_init(&h2, s1, 1); sec_init(&j2, s1, 2);
      wt_check(wt_hs(&h2, &j2), "a second session with the same secret connects");
      wt_check(sec_recv(&h2, 1, 0x0200007f, 7010, 1000, old, no, wtA, &ol, &rep, wtR) == SEC_DROP, "a packet from the earlier session is rejected by the new one"); sec_close(&h2); sec_close(&j2); }
    { unsigned t0 = GetTickCount(); int ok = 1; for (int i = 0; i < 20000; i++) { n = sec_seal(&j, 1, wtB + 100, 132, wtB); if (sec_recv(&h, 1, 0x0200007f, 7010, 1000, wtB, n, wtA, &ol, &rep, wtR) != SEC_DATA) ok = 0; }
      unsigned dt = GetTickCount() - t0; char b[200]; wt_check(ok, "20000 packets sealed and opened in a row");
      wsprintfA(b, "info  20000 x (seal + open) of a 132-byte packet took %u ms = %u microseconds per packet pair", dt, dt * 1000 / 20000); wt_line(b); }
    sec_close(&h); sec_close(&j); sec_close(&x);
}
/* ---- updater sandbox tests ---- */
static void wt_sha8(const char *path, char *out) { char *b = pGlobalAlloc(0x40, UPD_FILE_MAX + 2); unsigned char d[32]; int n = b ? upd_read(path, b, UPD_FILE_MAX + 1) : -1; HANDLE (WINAPI *gf)(HANDLE) = dyn("kernel32.dll", "GlobalFree");
    if (n < 0) { scpy(out, n == -2 ? "(missing)" : "(unreadable)", 16); } else { static const char hx[] = "0123456789abcdef"; cng_sha256((const unsigned char *)b, n, d); for (int i = 0; i < 6; i++) { out[2 * i] = hx[d[i] >> 4]; out[2 * i + 1] = hx[d[i] & 15]; } out[12] = 0; }
    if (b && gf) gf(b); }
static void wt_state(const UpdCtx *c, const char *tag) { static char stg[340], dll[340], dllNew[360], dllBak[360], exeNew[360], exeOld[360], jrn[360], line[400]; char a[20], b[20], o[20], k[20];
    upd_paths(c, stg, dll, dllNew, dllBak, exeNew, exeOld, jrn); wt_sha8(c->exe, a); wt_sha8(dll, b); wt_sha8(exeOld, o); wt_sha8(dllBak, k);
    wsprintfA(line, "      %s: launcher %s, d3d9 %s, _old %s, backup %s, staging folder %s", tag, a, b, o, k, upd_exists(stg) ? "present" : "gone"); wt_line(line); }
/* one scenario folder: update_tests\<name>\src\ (what the "server" offers) and update_tests\<name>\inst\ (a fake install) */
static void wt_scenario(const char *name, int abortAt, int expectCheck, int expectInstalled, int recoverExpect) {
    static UpdCtx c; static UpdManifest m; static char line[400], p[400]; char oldL[20], oldD[20], newL[20], newD[20]; int r, rec = -1; const char *e = 0;
    for (unsigned i = 0; i < sizeof c; i++) ((char *)&c)[i] = 0;
    wsprintfA(c.dir, "%supdate_tests\\%s\\inst\\", gdir, name); wsprintfA(c.exe, "%sKOF XIII Launcher.exe", c.dir); wsprintfA(c.src, "%supdate_tests\\%s\\src\\", gdir, name); c.abortAt = abortAt;
    wsprintfA(line, "-- %s", name); wt_line(line);
    if (!upd_exists(c.exe)) { wt_check(0, "scenario folder is missing"); return; }
    wt_sha8(c.exe, oldL); wsprintfA(p, "%sd3d9.dll", c.dir); wt_sha8(p, oldD);
    wsprintfA(p, "%sspicekof2x_launcher.exe", c.src); wt_sha8(p, newL); wsprintfA(p, "%sspicekof2x_d3d9.dll", c.src); wt_sha8(p, newD);
    wt_state(&c, "before ");
    r = upd_check_core(&c, &m);
    wsprintfA(line, "      check -> %d (%s)", r, r == UPD_OK ? "newer signed release" : r == UPD_SAME ? "same version" : r == -2 ? "no signed manifest" : upd_err_text(r)); wt_line(line);
    wt_check(r == expectCheck, "check result is the expected one");
    if (r == UPD_OK) { e = upd_install_core(&c, &m, 0); wsprintfA(line, "      install -> %s", e ? e : "done"); wt_line(line); wt_state(&c, "after  ");
        if (abortAt) { c.abortAt = 0; rec = upd_recover_core(&c); wsprintfA(line, "      next start, recovery -> %d (%s)", rec, rec == 0 ? "nothing to do" : rec == 1 ? "undone, old version kept" : rec == 2 ? "finished" : "pending"); wt_line(line); wt_state(&c, "healed "); wt_check(rec == recoverExpect, "recovery outcome is the expected one"); } }
    { char a[20], b[20]; static char stg[340], dll[340], dllNew[360], dllBak[360], exeNew[360], exeOld[360], jrn[360]; upd_paths(&c, stg, dll, dllNew, dllBak, exeNew, exeOld, jrn); wt_sha8(c.exe, a); wt_sha8(dll, b);
      int isNew = wt_eq(a, newL, 12) && wt_eq(b, newD, 12), isOld = wt_eq(a, oldL, 12) && wt_eq(b, oldD, 12);
      wt_check(expectInstalled ? isNew : isOld, expectInstalled ? "both files are the new version" : "both files are still the old version (working install kept)");
      wt_check(!upd_exists(stg), "nothing left behind in the staging folder");
      if (expectInstalled && !abortAt) { wt_sha8(exeOld, a); wt_sha8(dllBak, b); wt_check(wt_eq(a, oldL, 12) && wt_eq(b, oldD, 12), "the old launcher and d3d9 were kept as backups"); } }
}
static void wt_updater(void) {
    wt_line(""); wt_line("== 3. updater, in sandbox folders (update_tests) ==");
    wt_scenario("01_valid",              0, UPD_OK, 1, 0);
    wt_scenario("02_unsigned",           0, UPD_E_SIG_FORMAT, 0, 0);
    wt_scenario("03_bad_signature",      0, UPD_E_SIGNATURE, 0, 0);
    wt_scenario("04_manifest_edited",    0, UPD_E_SIGNATURE, 0, 0);
    wt_scenario("05_wrong_key",          0, UPD_E_SIGNATURE, 0, 0);
    wt_scenario("06_older_version",      0, UPD_E_NOT_NEWER, 0, 0);
    wt_scenario("07_same_version",       0, UPD_SAME, 0, 0);
    wt_scenario("08_package_modified",   0, UPD_OK, 0, 0);
    wt_scenario("09_package_truncated",  0, UPD_OK, 0, 0);
    wt_scenario("10_package_too_long",   0, UPD_OK, 0, 0);
    wt_scenario("11_package_missing",    0, UPD_OK, 0, 0);
    wt_scenario("12_no_manifest",        0, -2, 0, 0);
    wt_scenario("13_cut_after_staging",  1, UPD_OK, 0, 1);
    wt_scenario("14_cut_launcher_moved", 2, UPD_OK, 0, 1);
    wt_scenario("15_cut_before_dll",     3, UPD_OK, 1, 2);
}
static void wintest_run(void) {
    char p[360], b[120];
    wt_line("spicekof2x " SPK_VER " - Windows test run"); wt_line("");
    wt_crypto(); wt_channel(); wt_updater();
    wt_line(""); wsprintfA(b, "RESULT: %d checks, %d failed", wtChecks, wtFail); wt_line(b);
    wsprintfA(p, "%swintest_results.txt", gdir); upd_write(p, wtOut, wtN);
}
