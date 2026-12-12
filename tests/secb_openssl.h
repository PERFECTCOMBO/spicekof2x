/* test backend for spk_sec.h: OpenSSL (the Windows build uses CNG, see secb_cng.h) */
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <string.h>
typedef struct { unsigned char key[32]; int set; } SecAead;
static int secb_rand(void *out, int n) { return RAND_bytes((unsigned char *)out, n) == 1; }
static int secb_hmac(const unsigned char *key, int keylen, const unsigned char *msg, int len, unsigned char out[32]) { unsigned int l = 32; return HMAC(EVP_sha256(), key, keylen, msg, (size_t)len, out, &l) != 0 && l == 32; }
static int secb_aead_set(SecAead *a, const unsigned char key[32]) { memcpy(a->key, key, 32); a->set = 1; return 1; }
static void secb_aead_free(SecAead *a) { memset(a, 0, sizeof *a); }
static int secb_aead(SecAead *a, int enc, const unsigned char nonce[12], const unsigned char *aad, int aadlen, const unsigned char *in, int len, unsigned char *out, unsigned char tag[16]) {
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new(); int n = 0, ok = 0, fin = 0;
    if (!c || !a->set) return 0;
    if (EVP_CipherInit_ex(c, EVP_aes_256_gcm(), 0, a->key, nonce, enc) == 1 && EVP_CipherUpdate(c, 0, &n, aad, aadlen) == 1 && (len == 0 || EVP_CipherUpdate(c, out, &n, in, len) == 1)) {
        if (enc) ok = EVP_CipherFinal_ex(c, out + n, &fin) == 1 && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1;
        else ok = EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, 16, tag) == 1 && EVP_CipherFinal_ex(c, out + n, &fin) == 1;
    }
    EVP_CIPHER_CTX_free(c); return ok;
}
