/* secb_cng.h - Windows CNG (bcrypt.dll) backend: the cryptography used by the shim and the launcher.
 * Nothing here implements a primitive; every operation is a call into the operating system's library, which is loaded
 * from the Windows system folder only.
 *   random numbers      BCryptGenRandom (system RNG)
 *   HMAC-SHA256, SHA256 BCryptCreateHash / BCryptHashData / BCryptFinishHash
 *   AES-256-GCM         BCryptEncrypt / BCryptDecrypt with BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO
 *   ECDSA P-256 verify  BCryptImportKeyPair + BCryptVerifySignature
 * The includer provides: HMODULE, WINAPI, LoadLibraryExA, LoadLibraryA-free environment, GetProcAddress. */
#ifndef SECB_CNG_H
#define SECB_CNG_H
#ifndef SECB_IMP
#define SECB_IMP(n) ({ extern void *_imp__##n; _imp__##n; })
#endif

typedef struct { void *hKey; } SecAead;
typedef struct { unsigned cbSize, dwInfoVersion; unsigned char *pbNonce; unsigned cbNonce; unsigned char *pbAuthData; unsigned cbAuthData;
                 unsigned char *pbTag; unsigned cbTag; unsigned char *pbMacContext; unsigned cbMacContext; unsigned cbAAD; unsigned long long cbData; unsigned dwFlags; } CngAeadInfo;

static long (WINAPI *cngOpen)(void **, const unsigned short *, const unsigned short *, unsigned);
static long (WINAPI *cngSetProp)(void *, const unsigned short *, const unsigned char *, unsigned, unsigned);
static long (WINAPI *cngGenKey)(void *, void **, unsigned char *, unsigned, const unsigned char *, unsigned, unsigned);
static long (WINAPI *cngDestroyKey)(void *);
static long (WINAPI *cngEncrypt)(void *, const unsigned char *, unsigned, void *, unsigned char *, unsigned, unsigned char *, unsigned, unsigned *, unsigned);
static long (WINAPI *cngDecrypt)(void *, const unsigned char *, unsigned, void *, unsigned char *, unsigned, unsigned char *, unsigned, unsigned *, unsigned);
static long (WINAPI *cngCreateHash)(void *, void **, unsigned char *, unsigned, const unsigned char *, unsigned, unsigned);
static long (WINAPI *cngHashData)(void *, const unsigned char *, unsigned, unsigned);
static long (WINAPI *cngFinishHash)(void *, unsigned char *, unsigned, unsigned);
static long (WINAPI *cngDestroyHash)(void *);
static long (WINAPI *cngGenRandom)(void *, unsigned char *, unsigned, unsigned);
static long (WINAPI *cngImportKeyPair)(void *, void *, const unsigned short *, void **, const unsigned char *, unsigned, unsigned);
static long (WINAPI *cngVerifySig)(void *, void *, const unsigned char *, unsigned, const unsigned char *, unsigned, unsigned);
static void *cngAes, *cngHmac, *cngSha, *cngEcdsa; static int cngState;   /* 0 not tried, 1 ready, -1 unavailable */

static int cng_init(void) {
    static const unsigned short sAES[] = {'A','E','S',0}, sSHA[] = {'S','H','A','2','5','6',0}, sECDSA[] = {'E','C','D','S','A','_','P','2','5','6',0},
        sMode[] = {'C','h','a','i','n','i','n','g','M','o','d','e',0}, sGCM[] = {'C','h','a','i','n','i','n','g','M','o','d','e','G','C','M',0};
    if (cngState) return cngState > 0;
    cngState = -1;
    /* v1.0.4: bcrypt.dll is an ordinary entry in the import table now (the linker's /dependentloadflag keeps the search
     * to the Windows system folder). Looking functions up by name at run time is what packed malware does, and virus
     * scanners scored the files accordingly. */
    cngOpen = (void *)SECB_IMP(BCryptOpenAlgorithmProvider); cngSetProp = (void *)SECB_IMP(BCryptSetProperty);
    cngGenKey = (void *)SECB_IMP(BCryptGenerateSymmetricKey); cngDestroyKey = (void *)SECB_IMP(BCryptDestroyKey);
    cngEncrypt = (void *)SECB_IMP(BCryptEncrypt); cngDecrypt = (void *)SECB_IMP(BCryptDecrypt);
    cngCreateHash = (void *)SECB_IMP(BCryptCreateHash); cngHashData = (void *)SECB_IMP(BCryptHashData);
    cngFinishHash = (void *)SECB_IMP(BCryptFinishHash); cngDestroyHash = (void *)SECB_IMP(BCryptDestroyHash);
    cngGenRandom = (void *)SECB_IMP(BCryptGenRandom); cngImportKeyPair = (void *)SECB_IMP(BCryptImportKeyPair);
    cngVerifySig = (void *)SECB_IMP(BCryptVerifySignature);
    if (!cngOpen || !cngSetProp || !cngGenKey || !cngDestroyKey || !cngEncrypt || !cngDecrypt || !cngCreateHash || !cngHashData || !cngFinishHash || !cngDestroyHash || !cngGenRandom || !cngImportKeyPair || !cngVerifySig) return 0;
    if (cngOpen(&cngAes, sAES, 0, 0) < 0 || cngSetProp(cngAes, sMode, (const unsigned char *)sGCM, sizeof sGCM, 0) < 0) return 0;
    if (cngOpen(&cngHmac, sSHA, 0, 8 /* BCRYPT_ALG_HANDLE_HMAC_FLAG */) < 0 || cngOpen(&cngSha, sSHA, 0, 0) < 0 || cngOpen(&cngEcdsa, sECDSA, 0, 0) < 0) return 0;
    cngState = 1; return 1;
}
static int secb_rand(void *out, int n) { return cng_init() && cngGenRandom(0, (unsigned char *)out, (unsigned)n, 2 /* BCRYPT_USE_SYSTEM_PREFERRED_RNG */) >= 0; }
static int cng_hash(void *alg, const unsigned char *key, int keylen, const unsigned char *msg, int len, unsigned char out[32]) {
    void *h = 0; int ok;
    if (!cng_init() || cngCreateHash(alg, &h, 0, 0, key, (unsigned)keylen, 0) < 0) return 0;
    ok = cngHashData(h, msg, (unsigned)len, 0) >= 0 && cngFinishHash(h, out, 32, 0) >= 0;
    cngDestroyHash(h); return ok;
}
static int secb_hmac(const unsigned char *key, int keylen, const unsigned char *msg, int len, unsigned char out[32]) { return cng_hash(cngHmac, key, keylen, msg, len, out); }
static int cng_sha256(const unsigned char *msg, int len, unsigned char out[32]) { return cng_hash(cngSha, 0, 0, msg, len, out); }
/* streaming SHA-256, for files */
static int cng_sha_begin(void **h) { *h = 0; return cng_init() && cngCreateHash(cngSha, h, 0, 0, 0, 0, 0) >= 0; }
static int cng_sha_add(void *h, const unsigned char *p, int n) { return cngHashData(h, p, (unsigned)n, 0) >= 0; }
static int cng_sha_end(void *h, unsigned char out[32]) { int ok = cngFinishHash(h, out, 32, 0) >= 0; cngDestroyHash(h); return ok; }

static int secb_aead_set(SecAead *a, const unsigned char key[32]) { a->hKey = 0; return cng_init() && cngGenKey(cngAes, &a->hKey, 0, 0, key, 32, 0) >= 0; }
static void secb_aead_free(SecAead *a) { if (a->hKey) cngDestroyKey(a->hKey); a->hKey = 0; }
static int secb_aead(SecAead *a, int enc, const unsigned char nonce[12], const unsigned char *aad, int aadlen, const unsigned char *in, int len, unsigned char *out, unsigned char tag[16]) {
    CngAeadInfo ai; unsigned cb = 0; unsigned char n[12]; long st;
    if (!a->hKey) return 0;
    for (int i = 0; i < (int)sizeof ai; i++) ((unsigned char *)&ai)[i] = 0;
    for (int i = 0; i < 12; i++) n[i] = nonce[i];
    ai.cbSize = sizeof ai; ai.dwInfoVersion = 1; ai.pbNonce = n; ai.cbNonce = 12; ai.pbAuthData = (unsigned char *)aad; ai.cbAuthData = (unsigned)aadlen; ai.pbTag = tag; ai.cbTag = 16;
    st = enc ? cngEncrypt(a->hKey, in, (unsigned)len, &ai, 0, 0, out, (unsigned)len, &cb, 0) : cngDecrypt(a->hKey, in, (unsigned)len, &ai, 0, 0, out, (unsigned)len, &cb, 0);
    return st >= 0 && cb == (unsigned)len;
}
/* ECDSA P-256 over a SHA-256 digest. pub = X | Y (32 bytes each, big endian), sig = r | s (32 bytes each, big endian) */
static int cng_ecdsa_verify(const unsigned char pub[64], const unsigned char digest[32], const unsigned char sig[64]) {
    static const unsigned short sBlob[] = {'E','C','C','P','U','B','L','I','C','B','L','O','B',0};
    unsigned char blob[8 + 64]; void *k = 0; int ok;
    if (!cng_init()) return 0;
    blob[0] = 0x45; blob[1] = 0x43; blob[2] = 0x53; blob[3] = 0x31;   /* BCRYPT_ECDSA_PUBLIC_P256_MAGIC "ECS1" */
    blob[4] = 32; blob[5] = blob[6] = blob[7] = 0;
    for (int i = 0; i < 64; i++) blob[8 + i] = pub[i];
    if (cngImportKeyPair(cngEcdsa, 0, sBlob, &k, blob, sizeof blob, 0) < 0) return 0;
    ok = cngVerifySig(k, 0, digest, 32, sig, 64, 0) >= 0;
    cngDestroyKey(k); return ok;
}
#endif
