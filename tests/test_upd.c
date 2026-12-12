/* unit tests for the update verifier (launcher/upd_core.h): a throw-away key signs test manifests with OpenSSL */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <openssl/evp.h>
#include <openssl/ec.h>
#include <openssl/ecdsa.h>
#include <openssl/sha.h>
#include <openssl/obj_mac.h>
#include <openssl/bn.h>
static int updb_sha256(const unsigned char *msg, int len, unsigned char out[32]) { SHA256(msg, (size_t)len, out); return 1; }
static int updb_ecdsa_verify(const unsigned char pub[64], const unsigned char digest[32], const unsigned char sig[64]) {
    EC_KEY *k = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1); BIGNUM *x = BN_bin2bn(pub, 32, 0), *y = BN_bin2bn(pub + 32, 32, 0); int ok = 0;
    if (EC_KEY_set_public_key_affine_coordinates(k, x, y) == 1) { ECDSA_SIG *s = ECDSA_SIG_new(); ECDSA_SIG_set0(s, BN_bin2bn(sig, 32, 0), BN_bin2bn(sig + 32, 32, 0)); ok = ECDSA_do_verify(digest, 32, s, k) == 1; ECDSA_SIG_free(s); }
    BN_free(x); BN_free(y); EC_KEY_free(k); return ok;
}
#include "../src/launcher/upd_core.h"
static int fails, checks;
#define CHECK(c, name) do { checks++; if (!(c)) { fails++; printf("FAIL %s (line %d)\n", name, __LINE__); } } while (0)
static EC_KEY *key, *key2; static unsigned char pub[64], pub2[64];
static void getpub(EC_KEY *k, unsigned char *out) { BIGNUM *x = BN_new(), *y = BN_new(); EC_POINT_get_affine_coordinates(EC_KEY_get0_group(k), EC_KEY_get0_public_key(k), x, y, 0); BN_bn2binpad(x, out, 32); BN_bn2binpad(y, out + 32, 32); BN_free(x); BN_free(y); }
static void sign(EC_KEY *k, const char *txt, int len, char *hex) { unsigned char dg[32], raw[64]; SHA256((const unsigned char *)txt, len, dg); ECDSA_SIG *s = ECDSA_do_sign(dg, 32, k); const BIGNUM *r, *ss; ECDSA_SIG_get0(s, &r, &ss); BN_bn2binpad(r, raw, 32); BN_bn2binpad(ss, raw + 32, 32); for (int i = 0; i < 64; i++) sprintf(hex + 2 * i, "%02x", raw[i]); ECDSA_SIG_free(s); }
static unsigned char fileD[5000], fileL[6000]; static char shaD[65], shaL[65];
static int mk(char *out, const char *ver, const char *extra) { return sprintf(out, "format=2\nversion=%s\nnetplay=1\nnotes=Test release\nd3d9.size=%d\nd3d9.sha256=%s\nlauncher.size=%d\nlauncher.sha256=%s\n%s", ver, (int)sizeof fileD, shaD, (int)sizeof fileL, shaL, extra); }
static int run(const char *txt, int len, EC_KEY *signer, const char *have, UpdManifest *m) { char hex[140]; sign(signer, txt, len, hex); return upd_manifest_check(pub, txt, len, hex, 128, have, m); }
int main(void) {
    char t[5000], hex[140]; UpdManifest m; int n; unsigned char dg[32];
    key = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1); EC_KEY_generate_key(key); getpub(key, pub);
    key2 = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1); EC_KEY_generate_key(key2); getpub(key2, pub2);
    for (unsigned i = 0; i < sizeof fileD; i++) fileD[i] = (unsigned char)(i * 7); fileD[0] = 'M'; fileD[1] = 'Z';
    for (unsigned i = 0; i < sizeof fileL; i++) fileL[i] = (unsigned char)(i * 13); fileL[0] = 'M'; fileL[1] = 'Z';
    SHA256(fileD, sizeof fileD, dg); for (int i = 0; i < 32; i++) sprintf(shaD + 2 * i, "%02x", dg[i]);
    SHA256(fileL, sizeof fileL, dg); for (int i = 0; i < 32; i++) sprintf(shaL + 2 * i, "%02X", dg[i]);   /* upper case accepted too */

    /* accepted */
    n = mk(t, "1.0.4", ""); CHECK(run(t, n, key, "1.0.3", &m) == UPD_OK, "valid signed manifest");
    CHECK(!strcmp(m.version, "1.0.4") && m.netplay == 1 && m.d3d9Size == sizeof fileD && m.launcherSize == sizeof fileL && !strcmp(m.notes, "Test release"), "fields read");
    CHECK(upd_file_check(fileD, sizeof fileD, m.d3d9Size, m.d3d9Sha) == UPD_OK && upd_file_check(fileL, sizeof fileL, m.launcherSize, m.launcherSha) == UPD_OK, "files match");

    /* signatures */
    sign(key, t, n, hex);
    CHECK(upd_manifest_check(pub, t, n, "", 0, "1.0.3", &m) == UPD_E_SIG_FORMAT, "missing signature");
    CHECK(upd_manifest_check(pub, t, n, hex, 127, "1.0.3", &m) == UPD_E_SIG_FORMAT, "short signature");
    { char h2[140]; memcpy(h2, hex, 129); h2[5] = 'g'; CHECK(upd_manifest_check(pub, t, n, h2, 128, "1.0.3", &m) == UPD_E_SIG_FORMAT, "signature with a non-hex digit"); }
    { char z[129]; memset(z, '0', 128); z[128] = 0; CHECK(upd_manifest_check(pub, t, n, z, 128, "1.0.3", &m) == UPD_E_SIGNATURE, "all-zero signature"); }
    CHECK(run(t, n, key2, "1.0.3", &m) == UPD_E_SIGNATURE, "signed with another key");
    CHECK(upd_manifest_check(pub2, t, n, hex, 128, "1.0.3", &m) == UPD_E_SIGNATURE, "launcher holding another public key");
    { int bad = 0; for (int i = 0; i < n; i++) { char c[5000]; memcpy(c, t, n); c[i] ^= 1; if (upd_manifest_check(pub, c, n, hex, 128, "1.0.3", &m) != UPD_E_SIGNATURE) bad++; } CHECK(bad == 0, "any changed byte of the manifest breaks the signature"); }
    { int bad = 0; for (int i = 0; i < 128; i++) { char h2[140]; memcpy(h2, hex, 129); h2[i] = h2[i] == '0' ? '1' : '0'; int r = upd_manifest_check(pub, t, n, h2, 128, "1.0.3", &m); if (r != UPD_E_SIGNATURE) bad++; } CHECK(bad == 0, "any changed digit of the signature is rejected"); }
    CHECK(upd_manifest_check(pub, t, n - 1, hex, 128, "1.0.3", &m) == UPD_E_SIGNATURE, "truncated manifest");
    { char c[5000]; memcpy(c, t, n); memcpy(c + n, "version=9.9.9\n", 14); CHECK(upd_manifest_check(pub, c, n + 14, hex, 128, "1.0.3", &m) == UPD_E_SIGNATURE, "text appended after signing"); }
    { char big[UPD_MANIFEST_MAX + 10]; memset(big, 'a', sizeof big); CHECK(upd_manifest_check(pub, big, sizeof big, hex, 128, "1.0.3", &m) == UPD_E_MANIFEST, "oversized manifest refused before any work"); }

    /* versions (all properly signed) */
    n = mk(t, "1.0.3", ""); CHECK(run(t, n, key, "1.0.3", &m) == UPD_SAME, "same version is reported as the same, not as an update");
    n = mk(t, "1.0.2", ""); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_NOT_NEWER, "older version rejected (no downgrade)");
    n = mk(t, "0.9", ""); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_NOT_NEWER, "much older rejected");
    n = mk(t, "1.0.10", ""); CHECK(run(t, n, key, "1.0.9", &m) == UPD_OK, "1.0.10 is newer than 1.0.9");
    n = mk(t, "1.1", ""); CHECK(run(t, n, key, "1.0.9", &m) == UPD_OK, "1.1 is newer than 1.0.9");
    n = mk(t, "2", ""); CHECK(run(t, n, key, "1.9.9", &m) == UPD_OK, "2 is newer than 1.9.9");
    n = mk(t, "1.0.4x", ""); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "malformed version");
    n = mk(t, "99999", ""); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "absurd version number");
    n = mk(t, "", ""); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "empty version");

    /* content of a signed manifest is still checked */
    n = sprintf(t, "format=3\nversion=1.0.4\n"); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_FORMAT, "unknown format");
    n = sprintf(t, "version=1.0.4\nnetplay=0\n"); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_FORMAT, "format line missing");
    n = sprintf(t, "format=2\nversion=1.0.4\nnetplay=0\nd3d9.size=5000\nlauncher.size=6000\nd3d9.sha256=%s\n", shaD); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "a hash missing");
    n = mk(t, "1.0.4", "version=1.0.5\n"); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "a key given twice");
    n = sprintf(t, "format=2\nversion=1.0.4\nnetplay=0\nd3d9.size=0\nd3d9.sha256=%s\nlauncher.size=6000\nlauncher.sha256=%s\n", shaD, shaL); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "zero size");
    n = sprintf(t, "format=2\nversion=1.0.4\nnetplay=0\nd3d9.size=999999999\nd3d9.sha256=%s\nlauncher.size=6000\nlauncher.sha256=%s\n", shaD, shaL); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "huge size");
    n = sprintf(t, "format=2\nversion=1.0.4\nnetplay=0\nd3d9.size=-5\nd3d9.sha256=%s\nlauncher.size=6000\nlauncher.sha256=%s\n", shaD, shaL); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "negative size");
    n = sprintf(t, "format=2\nversion=1.0.4\nnetplay=0\nd3d9.size=5000\nd3d9.sha256=%.63s\nlauncher.size=6000\nlauncher.sha256=%s\n", shaD, shaL); CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "short hash");
    n = mk(t, "1.0.4", ""); t[20] = 0; CHECK(run(t, n, key, "1.0.3", &m) == UPD_E_MANIFEST, "NUL byte inside a signed manifest");
    { char c[400]; int k = sprintf(c, "format=2\nversion=1.0.4\nnetplay=0\nnotes="); memset(c + k, 'n', 300); c[k + 300] = '\n'; CHECK(run(c, k + 301, key, "1.0.3", &m) == UPD_E_MANIFEST, "over-long notes do not overflow, manifest refused (rest missing)"); }

    /* packages */
    n = mk(t, "1.0.4", ""); CHECK(run(t, n, key, "1.0.3", &m) == UPD_OK, "valid again");
    { unsigned char c[sizeof fileD]; memcpy(c, fileD, sizeof c); c[4000] ^= 1; CHECK(upd_file_check(c, sizeof c, m.d3d9Size, m.d3d9Sha) == UPD_E_HASH, "modified package (one bit)"); }
    CHECK(upd_file_check(fileD, sizeof fileD - 1, m.d3d9Size, m.d3d9Sha) == UPD_E_SIZE, "truncated package");
    { unsigned char c[sizeof fileD + 1]; memcpy(c, fileD, sizeof fileD); c[sizeof fileD] = 0; CHECK(upd_file_check(c, sizeof c, m.d3d9Size, m.d3d9Sha) == UPD_E_SIZE, "package with a byte appended"); }
    CHECK(upd_file_check(fileL, sizeof fileL, m.d3d9Size, m.d3d9Sha) == UPD_E_SIZE, "the other file in its place");
    { unsigned char c[sizeof fileD]; unsigned char d2[32]; char s2[65], t2[5000]; UpdManifest m2; memcpy(c, fileD, sizeof c); c[0] = 'P'; c[1] = 'K'; SHA256(c, sizeof c, d2); for (int i = 0; i < 32; i++) sprintf(s2 + 2 * i, "%02x", d2[i]);
      int k = sprintf(t2, "format=2\nversion=1.0.4\nnetplay=0\nd3d9.size=%d\nd3d9.sha256=%s\nlauncher.size=%d\nlauncher.sha256=%s\n", (int)sizeof c, s2, (int)sizeof fileL, shaL);
      CHECK(run(t2, k, key, "1.0.3", &m2) == UPD_OK && upd_file_check(c, sizeof c, m2.d3d9Size, m2.d3d9Sha) == UPD_E_NOT_EXE, "a correctly signed file that is not a program is still refused"); }
    printf("update verifier: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
