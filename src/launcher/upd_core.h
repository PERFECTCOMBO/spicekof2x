/* upd_core.h - the decisions of the updater, free of any I/O so they can be unit tested (tests/test_upd.c).
 *
 * A release carries   update2.txt   the manifest, plain text "key=value" lines
 *                     update2.sig   128 hex digits: ECDSA P-256 signature (r | s) over the SHA-256 of the manifest's exact bytes
 *                     the files the manifest names (the new d3d9.dll and launcher), plain, no archive
 * The launcher ships the developer's PUBLIC key. Nothing in a manifest is believed, and nothing is downloaded, replaced
 * or started, unless the signature verifies. The manifest then pins each file's exact size and SHA-256.
 *
 * manifest keys:  format=2  version=1.2.3  netplay=0|1  notes=free text
 *                 d3d9.size=N  d3d9.sha256=<64 hex>  launcher.size=N  launcher.sha256=<64 hex>
 *
 * The includer provides:  int updb_sha256(const unsigned char *msg, int len, unsigned char out[32]);          1 = ok
 *                         int updb_ecdsa_verify(const unsigned char pub[64], const unsigned char digest[32], const unsigned char sig[64]);   1 = valid
 */
#ifndef UPD_CORE_H
#define UPD_CORE_H

#define UPD_MANIFEST_MAX 4096
#define UPD_FILE_MAX     (8 << 20)
#define UPD_FILE_MIN     1024

enum { UPD_OK = 0, UPD_SAME = 100, UPD_E_SIG_FORMAT = 1, UPD_E_SIGNATURE, UPD_E_MANIFEST, UPD_E_FORMAT, UPD_E_NOT_NEWER, UPD_E_SIZE, UPD_E_HASH, UPD_E_NOT_EXE };

typedef struct {
    char version[24], notes[160];
    int netplay;
    unsigned d3d9Size, launcherSize;
    unsigned char d3d9Sha[32], launcherSha[32];
} UpdManifest;

static const char *upd_err_text(int e) {
    switch (e) {
    case UPD_OK: return "ok";
    case UPD_E_SIG_FORMAT: case UPD_E_SIGNATURE: return "This release is not signed by the mod's developer. Nothing was changed.";
    case UPD_E_MANIFEST: case UPD_E_FORMAT: return "The update information could not be read. Nothing was changed.";
    case UPD_E_NOT_NEWER: return "That release is not newer than this version.";
    case UPD_E_SIZE: case UPD_E_HASH: case UPD_E_NOT_EXE: return "A downloaded file did not match the signed release. Nothing was changed.";
    }
    return "Update failed. Nothing was changed.";
}
static int upd_hexval(char c) { if (c >= '0' && c <= '9') return c - '0'; c |= 32; if (c >= 'a' && c <= 'f') return c - 'a' + 10; return -1; }
/* exactly n bytes from 2n hex digits; trailing spaces / line ends allowed, anything else is an error */
static int upd_hex(const char *s, int slen, unsigned char *out, int n) {
    int i = 0;
    if (slen < 2 * n) return 0;
    for (; i < n; i++) { int a = upd_hexval(s[2 * i]), b = upd_hexval(s[2 * i + 1]); if (a < 0 || b < 0) return 0; out[i] = (unsigned char)(a * 16 + b); }
    for (i = 2 * n; i < slen; i++) if (s[i] != ' ' && s[i] != '\r' && s[i] != '\n' && s[i] != '\t') return 0;
    return 1;
}
/* value of "key=" at the start of a line; printable ASCII only. Returns its length, -1 when the key is missing or appears twice */
static int upd_get(const char *txt, int len, const char *key, char *out, int cap) {
    int kl = 0, found = 0, n = 0, p = 0; while (key[kl]) kl++;
    out[0] = 0;
    while (p < len) {
        int m = p + kl < len; for (int i = 0; m && i < kl; i++) if (txt[p + i] != key[i]) m = 0;
        if (m && txt[p + kl] == '=') {
            if (found) return -1;
            found = 1; n = 0;
            for (int q = p + kl + 1; q < len && txt[q] != '\r' && txt[q] != '\n'; q++) { unsigned char c = (unsigned char)txt[q]; if (n >= cap - 1) return -1; out[n++] = (c < 32 || c > 126) ? ' ' : (char)c; }
            while (n && out[n - 1] == ' ') n--; out[n] = 0;
        }
        while (p < len && txt[p] != '\n') p++;
        p++;
    }
    return found ? n : -1;
}
/* "1.2.3": up to four numeric parts, each 0..9999, nothing else. 1 = well formed */
static int upd_ver_parse(const char *s, unsigned v[4]) {
    int part = 0, dig = 0; v[0] = v[1] = v[2] = v[3] = 0;
    for (;; s++) {
        if (*s >= '0' && *s <= '9') { v[part] = v[part] * 10 + (unsigned)(*s - '0'); if (++dig > 4) return 0; }
        else if (*s == '.' ) { if (!dig || ++part > 3) return 0; dig = 0; }
        else if (*s == 0) return dig > 0;
        else return 0;
    }
}
static int upd_ver_cmp(const char *a, const char *b, int *ok) {   /* >0: a is newer */
    unsigned x[4], y[4]; *ok = upd_ver_parse(a, x) && upd_ver_parse(b, y);
    for (int i = 0; *ok && i < 4; i++) if (x[i] != y[i]) return x[i] > y[i] ? 1 : -1;
    return 0;
}
static int upd_uint(const char *s, unsigned *out) { unsigned v = 0; int n = 0; for (; *s; s++, n++) { if (*s < '0' || *s > '9' || n >= 9) return 0; v = v * 10 + (unsigned)(*s - '0'); } *out = v; return n > 0; }

/* Step 1: the signature, then the content. `have` is the running version.
 * UPD_OK: a newer release. UPD_SAME: the running version's own manifest. Anything else: refuse. */
static int upd_manifest_check(const unsigned char pub[64], const char *txt, int len, const char *sigHex, int sigLen, const char *have, UpdManifest *m) {
    unsigned char sig[64], dg[32]; char v[200]; int ok, cmp;
    if (len <= 0 || len > UPD_MANIFEST_MAX) return UPD_E_MANIFEST;
    if (!upd_hex(sigHex, sigLen, sig, 64)) return UPD_E_SIG_FORMAT;
    if (!updb_sha256((const unsigned char *)txt, len, dg)) return UPD_E_SIGNATURE;
    if (!updb_ecdsa_verify(pub, dg, sig)) return UPD_E_SIGNATURE;
    /* only now is the text read */
    for (int i = 0; i < len; i++) if (txt[i] == 0) return UPD_E_MANIFEST;
    if (upd_get(txt, len, "format", v, sizeof v) != 1 || v[0] != '2') return UPD_E_FORMAT;
    if (upd_get(txt, len, "version", m->version, sizeof m->version) <= 0) return UPD_E_MANIFEST;
    cmp = upd_ver_cmp(m->version, have, &ok);
    if (!ok) return UPD_E_MANIFEST;
    if (cmp < 0) return UPD_E_NOT_NEWER;                       /* never a downgrade */
    if (upd_get(txt, len, "netplay", v, sizeof v) != 1 || (v[0] != '0' && v[0] != '1')) return UPD_E_MANIFEST;
    m->netplay = v[0] == '1';
    if (upd_get(txt, len, "notes", m->notes, sizeof m->notes) < 0) m->notes[0] = 0;
    if (upd_get(txt, len, "d3d9.size", v, sizeof v) <= 0 || !upd_uint(v, &m->d3d9Size)) return UPD_E_MANIFEST;
    if (upd_get(txt, len, "launcher.size", v, sizeof v) <= 0 || !upd_uint(v, &m->launcherSize)) return UPD_E_MANIFEST;
    if (m->d3d9Size < UPD_FILE_MIN || m->d3d9Size > UPD_FILE_MAX || m->launcherSize < UPD_FILE_MIN || m->launcherSize > UPD_FILE_MAX) return UPD_E_MANIFEST;
    if (upd_get(txt, len, "d3d9.sha256", v, sizeof v) != 64 || !upd_hex(v, 64, m->d3d9Sha, 32)) return UPD_E_MANIFEST;
    if (upd_get(txt, len, "launcher.sha256", v, sizeof v) != 64 || !upd_hex(v, 64, m->launcherSha, 32)) return UPD_E_MANIFEST;
    return cmp == 0 ? UPD_SAME : UPD_OK;                        /* UPD_SAME: this very version - only good for repairing a half-finished install */
}
/* Step 2: a downloaded (or staged, re-read) file against what the signed manifest says */
static int upd_file_check(const unsigned char *data, unsigned len, unsigned wantSize, const unsigned char wantSha[32]) {
    unsigned char dg[32]; unsigned char d = 0;
    if (len != wantSize) return UPD_E_SIZE;
    if (!updb_sha256(data, (int)len, dg)) return UPD_E_HASH;
    for (int i = 0; i < 32; i++) d |= (unsigned char)(dg[i] ^ wantSha[i]);
    if (d) return UPD_E_HASH;
    if (len < 2 || data[0] != 'M' || data[1] != 'Z') return UPD_E_NOT_EXE;
    return UPD_OK;
}
#endif
