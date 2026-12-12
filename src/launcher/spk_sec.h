/* spk_sec.h - spicekof2x secure channel, protocol 3 (v1.0.3)
 *
 * Both games share a 128-bit random secret (carried by the join code, never sent). On top of UDP this gives:
 *   - a signed HELLO exchange in which each side contributes a fresh random 8-byte session id,
 *   - per-direction AES-256-GCM keys derived from the secret and BOTH session ids (so traffic recorded in an earlier
 *     session, or for another opponent, never verifies again),
 *   - a 64-bit packet counter per channel and direction with a 64-packet replay window (duplicates and stale packets are
 *     dropped, moderate reordering is accepted).
 *
 * All cryptography comes from the platform library through the secb_* backend the includer provides:
 *   int  secb_rand(void *out, int n);                                                   1 = ok
 *   int  secb_hmac(const unsigned char *key, int keylen, const unsigned char *msg, int len, unsigned char out[32]);
 *   int  secb_aead_set(SecAead *a, const unsigned char key[32]);                         1 = ok
 *   int  secb_aead(SecAead *a, int enc, const unsigned char nonce[12], const unsigned char *aad, int aadlen,
 *                  const unsigned char *in, int len, unsigned char *out, unsigned char tag[16]);   1 = ok (tag verified)
 *   void secb_aead_free(SecAead *a);
 * (Windows: CNG / bcrypt.dll. Unit tests on Linux: OpenSSL.)  No cryptographic primitive is implemented here.
 *
 * Wire format
 *   HELLO (36 bytes): 'S' 01 proto role  sid[8]  echo[8]  tag[16]      tag = HMAC-SHA256(secret, "spk3 hello" | bytes 0..19)[0..15]
 *   DATA           : 'S' 02 chan role  counter[8 LE]  ciphertext  tag[16]
 *                    nonce = chan role 00 00 counter ; additional data = the 12 header bytes
 *   keys           : HMAC-SHA256(secret, "spk3 key" | dir | host sid | joiner sid), dir 1 = host to joiner, 2 = joiner to host
 */
#ifndef SPK_SEC_H
#define SPK_SEC_H

#define SEC_PROTO      3
#define SEC_HELLO_LEN  36
#define SEC_OVERHEAD   28          /* 12 header + 16 tag */
#define SEC_MAX_PLAIN  4096
#define SEC_NCHAN      2           /* 1 = lockstep packets, 2 = rollback (GGPO) packets */
#define SEC_NCAND      4
#define SEC_HELLO_PER_SEC 20

enum { SEC_DROP = 0, SEC_HELLO = 1, SEC_DATA = 2, SEC_VERSION = 3 };

typedef unsigned long long sec_u64;

typedef struct {
    int used; unsigned addr; unsigned short port; unsigned char psid[8];
    SecAead tx, rx;
} SecCand;

typedef struct {
    unsigned char secret[16]; int role;                 /* 1 host, 2 joiner */
    unsigned char sid[8], psid[8];
    int keyed;                                          /* session keys are set */
    int locked;                                         /* the peer has proved it holds them (a DATA packet verified) */
    unsigned paddr; unsigned short pport;               /* host: where the locked peer is */
    SecAead tx, rx;
    sec_u64 txctr[SEC_NCHAN + 1], rxhi[SEC_NCHAN + 1], rxmap[SEC_NCHAN + 1];
    SecCand cand[SEC_NCAND]; unsigned candNext;
    unsigned helloWindow, helloCount;                   /* rate limit for hello processing */
    /* counters for logs and tests */
    unsigned nBadLen, nBadTag, nReplay, nStale, nHelloBad, nHelloOk, nHelloLimited, nDataOk, nVersion;
} Sec;

static void sec_memcpy(void *d, const void *s, int n) { unsigned char *a = (unsigned char *)d; const unsigned char *b = (const unsigned char *)s; while (n-- > 0) *a++ = *b++; }
static void sec_memset(void *d, int v, int n) { unsigned char *a = (unsigned char *)d; while (n-- > 0) *a++ = (unsigned char)v; }
static int sec_ct_eq(const unsigned char *a, const unsigned char *b, int n) { unsigned char v = 0; while (n-- > 0) v |= (unsigned char)(*a++ ^ *b++); return v == 0; }

static int sec_init(Sec *s, const unsigned char secret[16], int role) {
    sec_memset(s, 0, (int)sizeof *s);
    sec_memcpy(s->secret, secret, 16); s->role = role;
    return secb_rand(s->sid, 8);
}
static void sec_close(Sec *s) {
    if (s->keyed) { secb_aead_free(&s->tx); secb_aead_free(&s->rx); }
    for (int i = 0; i < SEC_NCAND; i++) if (s->cand[i].used) { secb_aead_free(&s->cand[i].tx); secb_aead_free(&s->cand[i].rx); }
    sec_memset(s, 0, (int)sizeof *s);
}
static int sec_hello_tag(const Sec *s, const unsigned char *h, unsigned char tag[16]) {
    unsigned char m[10 + 20], d[32];
    sec_memcpy(m, "spk3 hello", 10); sec_memcpy(m + 10, h, 20);
    if (!secb_hmac(s->secret, 16, m, 30, d)) return 0;
    sec_memcpy(tag, d, 16); return 1;
}
/* the hello this side sends now; echo is the other side's session id once known (zeros before) */
static int sec_hello_make(const Sec *s, const unsigned char *echo, unsigned char out[SEC_HELLO_LEN]) {
    out[0] = 'S'; out[1] = 1; out[2] = SEC_PROTO; out[3] = (unsigned char)s->role;
    sec_memcpy(out + 4, s->sid, 8);
    if (echo) sec_memcpy(out + 12, echo, 8); else sec_memset(out + 12, 0, 8);
    return sec_hello_tag(s, out, out + 20) ? SEC_HELLO_LEN : 0;
}
static int sec_derive(const Sec *s, const unsigned char *sidH, const unsigned char *sidJ, SecAead *tx, SecAead *rx) {
    unsigned char m[8 + 1 + 16], kh[32], kj[32]; int ok;
    sec_memcpy(m, "spk3 key", 8); sec_memcpy(m + 9, sidH, 8); sec_memcpy(m + 17, sidJ, 8);
    m[8] = 1; if (!secb_hmac(s->secret, 16, m, 25, kh)) return 0;
    m[8] = 2; if (!secb_hmac(s->secret, 16, m, 25, kj)) return 0;
    ok = secb_aead_set(tx, s->role == 1 ? kh : kj);
    if (ok && !secb_aead_set(rx, s->role == 1 ? kj : kh)) { secb_aead_free(tx); ok = 0; }
    sec_memset(kh, 0, 32); sec_memset(kj, 0, 32);
    return ok;
}
static int sec_replay_ok(const Sec *s, int chan, sec_u64 ctr) {
    if (ctr == 0) return 0;
    if (ctr > s->rxhi[chan]) return 1;
    if (s->rxhi[chan] - ctr >= 64) return 0;
    return ((s->rxmap[chan] >> (unsigned)(s->rxhi[chan] - ctr)) & 1) == 0;
}
static void sec_replay_mark(Sec *s, int chan, sec_u64 ctr) {
    if (ctr > s->rxhi[chan]) { sec_u64 d = ctr - s->rxhi[chan]; s->rxmap[chan] = d >= 64 ? 0 : (s->rxmap[chan] << (unsigned)d); s->rxmap[chan] |= 1; s->rxhi[chan] = ctr; }
    else s->rxmap[chan] |= (sec_u64)1 << (unsigned)(s->rxhi[chan] - ctr);
}
static sec_u64 sec_rd64(const unsigned char *p) { sec_u64 v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | p[i]; return v; }
static void sec_wr64(unsigned char *p, sec_u64 v) { for (int i = 0; i < 8; i++) { p[i] = (unsigned char)v; v >>= 8; } }

/* seal one packet for the peer. out must hold len + SEC_OVERHEAD. Returns the datagram length, or -1 when no session is set */
static int sec_seal(Sec *s, int chan, const unsigned char *in, int len, unsigned char *out) {
    unsigned char nonce[12];
    if (!s->keyed || chan < 1 || chan > SEC_NCHAN || len < 0 || len > SEC_MAX_PLAIN) return -1;
    if (s->txctr[chan] == ~(sec_u64)0) return -1;
    s->txctr[chan]++;
    out[0] = 'S'; out[1] = 2; out[2] = (unsigned char)chan; out[3] = (unsigned char)s->role;
    sec_wr64(out + 4, s->txctr[chan]);
    nonce[0] = out[2]; nonce[1] = out[3]; nonce[2] = nonce[3] = 0; sec_memcpy(nonce + 4, out + 4, 8);
    if (!secb_aead(&s->tx, 1, nonce, out, 12, in, len, out + 12, out + 12 + len)) return -1;
    return len + SEC_OVERHEAD;
}
static int sec_open_with(SecAead *rx, int peerRole, const unsigned char *in, int len, unsigned char *out) {
    unsigned char nonce[12], tag[16]; int n = len - SEC_OVERHEAD;
    nonce[0] = in[2]; nonce[1] = (unsigned char)peerRole; nonce[2] = nonce[3] = 0; sec_memcpy(nonce + 4, in + 4, 8);
    sec_memcpy(tag, in + 12 + n, 16);
    return secb_aead(rx, 0, nonce, in, 12, in + 12, n, out, tag) ? n : -1;
}
/* One received datagram. chan = the channel this socket carries. now_ms = any millisecond clock.
 *   SEC_DATA    : *outlen bytes of verified plaintext are in out (which must hold len bytes)
 *   SEC_HELLO   : a valid hello; when *reply is set, send hello (already built in reply_pkt, SEC_HELLO_LEN bytes) back to the sender
 *   SEC_VERSION : the sender speaks another protocol version
 *   SEC_DROP    : ignore */
static int sec_recv(Sec *s, int chan, unsigned addr, unsigned short port, unsigned now_ms, const unsigned char *in, int len,
                    unsigned char *out, int *outlen, int *reply, unsigned char *reply_pkt) {
    int peerRole = s->role == 1 ? 2 : 1;
    if (reply) *reply = 0;
    if (outlen) *outlen = 0;
    if (len < 4 || in[0] != 'S') { s->nBadLen++; return SEC_DROP; }
    if (in[1] == 1) {                                                    /* ---- HELLO ---- */
        unsigned char tag[16];
        if (chan != 1) return SEC_DROP;
        if (len != SEC_HELLO_LEN) { s->nBadLen++; return SEC_DROP; }
        if (in[2] != SEC_PROTO) { s->nVersion++; return SEC_VERSION; }
        if (in[3] != peerRole) { s->nHelloBad++; return SEC_DROP; }
        if (!sec_hello_tag(s, in, tag) || !sec_ct_eq(tag, in + 20, 16)) { s->nHelloBad++; return SEC_DROP; }
        /* only hellos that verified count against the limit (they are the ones that cost a key derivation and a reply), so
         * a flood of garbage cannot use up the allowance of the real opponent */
        { unsigned w = now_ms / 1000; if (w != s->helloWindow) { s->helloWindow = w; s->helloCount = 0; }
          if (++s->helloCount > SEC_HELLO_PER_SEC) { s->nHelloLimited++; return SEC_DROP; } }
        if (s->role == 2) {                                              /* joiner: the host must echo OUR session id */
            if (!sec_ct_eq(in + 12, s->sid, 8)) { s->nStale++; return SEC_DROP; }
            if (s->keyed) { if (!sec_ct_eq(in + 4, s->psid, 8)) { s->nStale++; return SEC_DROP; } s->nHelloOk++; return SEC_HELLO; }
            if (!sec_derive(s, in + 4, s->sid, &s->tx, &s->rx)) return SEC_DROP;
            sec_memcpy(s->psid, in + 4, 8); s->keyed = 1; s->paddr = addr; s->pport = port; s->nHelloOk++;
            return SEC_HELLO;
        }
        /* host */
        if (s->locked) {
            if (addr != s->paddr || port != s->pport || !sec_ct_eq(in + 4, s->psid, 8)) { s->nStale++; return SEC_DROP; }
            if (reply && reply_pkt && sec_hello_make(s, s->psid, reply_pkt)) *reply = 1;   /* our hello got lost: say it again */
            s->nHelloOk++; return SEC_HELLO;
        }
        { SecCand *c = 0;
          for (int i = 0; i < SEC_NCAND; i++) if (s->cand[i].used && s->cand[i].addr == addr && s->cand[i].port == port && sec_ct_eq(s->cand[i].psid, in + 4, 8)) c = &s->cand[i];
          if (!c) { c = &s->cand[s->candNext++ % SEC_NCAND];
              if (c->used) { secb_aead_free(&c->tx); secb_aead_free(&c->rx); c->used = 0; }
              if (!sec_derive(s, s->sid, in + 4, &c->tx, &c->rx)) return SEC_DROP;
              c->used = 1; c->addr = addr; c->port = port; sec_memcpy(c->psid, in + 4, 8); }
          if (reply && reply_pkt && sec_hello_make(s, c->psid, reply_pkt)) *reply = 1; }
        s->nHelloOk++; return SEC_HELLO;
    }
    if (in[1] != 2) { s->nBadLen++; return SEC_DROP; }                    /* ---- DATA ---- */
    if (len < SEC_OVERHEAD || len > SEC_MAX_PLAIN + SEC_OVERHEAD) { s->nBadLen++; return SEC_DROP; }
    if (in[2] != chan || in[3] != peerRole) { s->nBadLen++; return SEC_DROP; }
    {
        sec_u64 ctr = sec_rd64(in + 4); int n;
        if (s->role == 1 && !s->locked) {                                /* host: the first verified DATA picks the opponent */
            if (chan != 1) return SEC_DROP;
            for (int i = 0; i < SEC_NCAND; i++) { SecCand *c = &s->cand[i];
                if (!c->used || c->addr != addr || c->port != port) continue;
                n = sec_open_with(&c->rx, peerRole, in, len, out);
                if (n < 0) continue;
                s->tx = c->tx; s->rx = c->rx; sec_memcpy(s->psid, c->psid, 8); s->paddr = addr; s->pport = port; c->used = 0;
                for (int k = 0; k < SEC_NCAND; k++) if (s->cand[k].used) { secb_aead_free(&s->cand[k].tx); secb_aead_free(&s->cand[k].rx); s->cand[k].used = 0; }
                s->keyed = 1; s->locked = 1; sec_replay_mark(s, chan, ctr); s->nDataOk++;
                if (outlen) *outlen = n; return SEC_DATA; }
            s->nBadTag++; return SEC_DROP;
        }
        if (!s->keyed) { s->nStale++; return SEC_DROP; }
        if (addr != s->paddr || (chan == 1 && port != s->pport)) { s->nStale++; return SEC_DROP; }
        if (!sec_replay_ok(s, chan, ctr)) { s->nReplay++; return SEC_DROP; }
        n = sec_open_with(&s->rx, peerRole, in, len, out);
        if (n < 0) { s->nBadTag++; return SEC_DROP; }
        sec_replay_mark(s, chan, ctr); s->locked = 1; s->nDataOk++;
        if (outlen) *outlen = n; return SEC_DATA;
    }
}
#endif
