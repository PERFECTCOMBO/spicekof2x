/* check_release.c - runs the launcher's own update verifier (src/launcher/upd_core.h, with the public key the launcher ships)
 * over a signed release folder made by release/sign_release.sh. Use it before uploading:
 *   gcc tests/check_release.c -o /tmp/check_release -lcrypto && /tmp/check_release <release folder>
 * It answers: would a launcher OLDER than this release accept it (must be yes), would the
 * same version treat it as its own (yes), would a NEWER launcher refuse it as a downgrade (yes), and does an edited
 * manifest fail (yes). The two files are checked against the manifest as well. */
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
#include "../src/launcher/upd_pubkey.h"
static unsigned char *slurp(const char *dir, const char *name, int *n) { char p[1024]; snprintf(p, sizeof p, "%s/%s", dir, name); FILE *f = fopen(p, "rb"); if (!f) { printf("missing: %s\n", p); exit(2); }
    unsigned char *b = malloc(9 << 20); *n = (int)fread(b, 1, 9 << 20, f); fclose(f); return b; }
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    int nt, ns, nd, nl, bad = 0; char *txt = (char *)slurp(argv[1], "update2.txt", &nt), *sig = (char *)slurp(argv[1], "update2.sig", &ns);
    while (ns > 0 && (sig[ns - 1] == '\n' || sig[ns - 1] == '\r')) ns--;
    UpdManifest m; char newer[32];
    int older = upd_manifest_check(updPub, txt, nt, sig, ns, "1.0.2", &m);
    printf("version in manifest: %s\n", m.version);
    int same = upd_manifest_check(updPub, txt, nt, sig, ns, m.version, &m);
    snprintf(newer, sizeof newer, "%s.1", m.version); { int a, b, c; if (sscanf(m.version, "%d.%d.%d", &a, &b, &c) == 3) snprintf(newer, sizeof newer, "%d.%d.%d", a, b, c + 1); }
    UpdManifest m2; int down = upd_manifest_check(updPub, txt, nt, sig, ns, newer, &m2);
    char *t2 = malloc(nt + 1); memcpy(t2, txt, nt); for (int i = 0; i < nt; i++) if (t2[i] >= '1' && t2[i] <= '8') { t2[i]++; break; }
    int edited = upd_manifest_check(updPub, t2, nt, sig, ns, "1.0.2", &m2);
    printf("  launcher 1.0.2-numbered (older) accepts it:      %s\n", older == UPD_OK ? "yes" : "NO"); bad |= older != UPD_OK;
    printf("  launcher %s treats it as its own version:    %s\n", m.version, same == UPD_SAME ? "yes" : "NO"); bad |= same != UPD_SAME;
    printf("  launcher %s refuses it (no downgrade):       %s\n", newer, down == UPD_E_NOT_NEWER ? "yes" : "NO"); bad |= down != UPD_E_NOT_NEWER;
    printf("  manifest with one digit changed is refused:      %s\n", edited == UPD_E_SIGNATURE ? "yes" : "NO"); bad |= edited != UPD_E_SIGNATURE;
    FILE *f; char p[1024]; snprintf(p, sizeof p, "%s/spicekof2x_d3d9.dll", argv[1]);
    if ((f = fopen(p, "rb"))) { fclose(f); unsigned char *d = slurp(argv[1], "spicekof2x_d3d9.dll", &nd), *l = slurp(argv[1], "spicekof2x_launcher.exe", &nl);
        int a = upd_file_check(d, (unsigned)nd, m.d3d9Size, m.d3d9Sha), b = upd_file_check(l, (unsigned)nl, m.launcherSize, m.launcherSha);
        printf("  d3d9.dll matches the signed size and hash:       %s\n  launcher matches the signed size and hash:       %s\n", a == UPD_OK ? "yes" : "NO", b == UPD_OK ? "yes" : "NO"); bad |= a != UPD_OK || b != UPD_OK; d[nd / 2] ^= 1;
        int c = upd_file_check(d, (unsigned)nd, m.d3d9Size, m.d3d9Sha); printf("  d3d9.dll with one bit flipped is refused:        %s\n", c != UPD_OK ? "yes" : "NO"); bad |= c == UPD_OK; }
    else printf("  (the two program files are not in this folder - only the manifest was checked)\n");
    printf("%s\n", bad ? "RELEASE REFUSED" : "RELEASE OK");
    return bad;
}
