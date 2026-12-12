/* unit tests for the secure channel (spk_sec.h) with a real crypto library behind it */
#include <stdio.h>
#include "secb_openssl.h"
#include "../src/shim/spk_sec.h"
static int fails, checks;
#define CHECK(c, name) do { checks++; if (!(c)) { fails++; printf("FAIL %s (line %d)\n", name, __LINE__); } } while (0)
#define HADDR 0x0100007f
#define JADDR 0x0200007f
static unsigned char out[5000], pkt[5000], rp[64];
/* run the handshake; returns 1 when both ends are keyed and the host is locked */
static int handshake(Sec *h, Sec *j, unsigned now) {
    unsigned char hj[64], hh[64], d[200], pl[16] = "first"; int ol, rep, r;
    if (sec_hello_make(j, 0, hj) != SEC_HELLO_LEN) return 0;
    r = sec_recv(h, 1, JADDR, 7010, now, hj, SEC_HELLO_LEN, out, &ol, &rep, hh); if (r != SEC_HELLO || !rep) return 0;
    r = sec_recv(j, 1, HADDR, 7000, now, hh, SEC_HELLO_LEN, out, &ol, &rep, rp); if (r != SEC_HELLO || !j->keyed) return 0;
    r = sec_seal(j, 1, pl, 6, d); if (r != 6 + SEC_OVERHEAD) return 0;
    r = sec_recv(h, 1, JADDR, 7010, now, d, r, out, &ol, &rep, rp); if (r != SEC_DATA || ol != 6 || memcmp(out, "first", 6)) return 0;
    return h->locked && h->keyed;
}
int main(void) {
    unsigned char sec[16], sec2[16]; Sec h, j, x; int ol, rep, n, r;
    RAND_bytes(sec, 16); RAND_bytes(sec2, 16);

    /* 1. normal session, both directions, both channels */
    sec_init(&h, sec, 1); sec_init(&j, sec, 2);
    CHECK(handshake(&h, &j, 1000), "handshake");
    n = sec_seal(&h, 1, (const unsigned char *)"hello joiner", 13, pkt); CHECK(n == 13 + SEC_OVERHEAD, "seal h->j");
    r = sec_recv(&j, 1, HADDR, 7000, 1000, pkt, n, out, &ol, &rep, rp); CHECK(r == SEC_DATA && ol == 13 && !memcmp(out, "hello joiner", 13), "open h->j");
    n = sec_seal(&j, 2, (const unsigned char *)"ggpo", 4, pkt); r = sec_recv(&h, 2, JADDR, 7011, 1000, pkt, n, out, &ol, &rep, rp); CHECK(r == SEC_DATA && ol == 4, "channel 2 (other port allowed)");
    n = sec_seal(&j, 1, (const unsigned char *)"", 0, pkt); r = sec_recv(&h, 1, JADDR, 7010, 1000, pkt, n, out, &ol, &rep, rp); CHECK(r == SEC_DATA && ol == 0, "empty payload");

    /* 2. duplicates, reordering, stale */
    { unsigned char a[100], b[100], c[100]; int na, nb, nc;
      na = sec_seal(&j, 1, (const unsigned char *)"A", 1, a); nb = sec_seal(&j, 1, (const unsigned char *)"B", 1, b); nc = sec_seal(&j, 1, (const unsigned char *)"C", 1, c);
      CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, c, nc, out, &ol, &rep, rp) == SEC_DATA, "out of order: newest first");
      CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, a, na, out, &ol, &rep, rp) == SEC_DATA, "out of order: older accepted once");
      CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, a, na, out, &ol, &rep, rp) == SEC_DROP, "duplicate dropped");
      CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, c, nc, out, &ol, &rep, rp) == SEC_DROP, "duplicate of newest dropped");
      CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, b, nb, out, &ol, &rep, rp) == SEC_DATA, "gap filled");
      for (int i = 0; i < 70; i++) { n = sec_seal(&j, 1, (const unsigned char *)"x", 1, pkt); sec_recv(&h, 1, JADDR, 7010, 1000, pkt, n, out, &ol, &rep, rp); }
      CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, b, nb, out, &ol, &rep, rp) == SEC_DROP, "packet older than the window dropped");
      CHECK(h.nReplay >= 3, "replay counter"); }

    /* 3. tampering and lengths */
    n = sec_seal(&j, 1, (const unsigned char *)"payload-payload", 15, pkt);
    for (int i = 0; i < n; i++) { unsigned char t[100]; memcpy(t, pkt, n); t[i] ^= 0x40; CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, t, n, out, &ol, &rep, rp) != SEC_DATA, "one flipped bit anywhere is rejected"); }
    for (int l = 0; l < n; l++) CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, pkt, l, out, &ol, &rep, rp) != SEC_DATA, "truncated packet rejected");
    { unsigned char big[SEC_MAX_PLAIN + SEC_OVERHEAD + 8]; memset(big, 0x55, sizeof big); big[0] = 'S'; big[1] = 2; big[2] = 1; big[3] = 2;
      CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, big, sizeof big, out, &ol, &rep, rp) == SEC_DROP, "oversized packet rejected"); }
    CHECK(sec_recv(&h, 1, JADDR, 7010, 1000, pkt, n, out, &ol, &rep, rp) == SEC_DATA, "the untouched packet still verifies afterwards");
    CHECK(sec_recv(&h, 2, JADDR, 7010, 1000, pkt, n, out, &ol, &rep, rp) == SEC_DROP, "packet for channel 1 refused on channel 2");
    n = sec_seal(&j, 1, (const unsigned char *)"z", 1, pkt);
    CHECK(sec_recv(&h, 1, 0x0300007f, 7010, 1000, pkt, n, out, &ol, &rep, rp) == SEC_DROP, "valid packet from another address ignored");
    CHECK(sec_recv(&h, 1, JADDR, 7999, 1000, pkt, n, out, &ol, &rep, rp) == SEC_DROP, "valid packet from another port ignored");
    CHECK(sec_recv(&j, 1, HADDR, 7000, 1000, pkt, n, out, &ol, &rep, rp) == SEC_DROP, "own packet reflected back is rejected");
    CHECK(sec_seal(&j, 1, pkt, SEC_MAX_PLAIN + 1, out) == -1 && sec_seal(&j, 3, pkt, 1, out) == -1 && sec_seal(&j, 0, pkt, 1, out) == -1, "seal refuses bad sizes and channels");

    /* 4. wrong secret */
    sec_init(&x, sec2, 2);
    { unsigned char hx[64]; sec_hello_make(&x, 0, hx); Sec h2; sec_init(&h2, sec, 1);
      CHECK(sec_recv(&h2, 1, JADDR, 7010, 1000, hx, SEC_HELLO_LEN, out, &ol, &rep, rp) == SEC_DROP && !rep, "hello with another secret ignored, no reply");
      CHECK(h2.nHelloBad == 1, "counted as bad hello");
      x.keyed = 1; unsigned char k[32] = {0}; secb_aead_set(&x.tx, k); n = sec_seal(&x, 1, (const unsigned char *)"q", 1, pkt);
      CHECK(sec_recv(&h2, 1, JADDR, 7010, 1000, pkt, n, out, &ol, &rep, rp) == SEC_DROP && !h2.locked, "data before any hello ignored"); sec_close(&h2); }

    /* 5. stale sessions: traffic recorded earlier is useless against a new session with the SAME secret */
    { Sec h1, j1, h2, j2; unsigned char oldHello[64], oldData[100], hh[64]; int nd;
      sec_init(&h1, sec, 1); sec_init(&j1, sec, 2); sec_hello_make(&j1, 0, oldHello);
      CHECK(handshake(&h1, &j1, 1000), "first session");
      nd = sec_seal(&j1, 1, (const unsigned char *)"old", 3, oldData);
      sec_init(&h2, sec, 1);                                               /* the host starts again */
      r = sec_recv(&h2, 1, 0x0900007f, 5555, 1000, oldHello, SEC_HELLO_LEN, out, &ol, &rep, hh);
      CHECK(r == SEC_HELLO && rep, "a replayed old hello gets a hello back ...");
      CHECK(!h2.locked && !h2.keyed, "... but does not make a connection");
      CHECK(sec_recv(&h2, 1, 0x0900007f, 5555, 1000, oldData, nd, out, &ol, &rep, rp) == SEC_DROP && !h2.locked, "replayed old data fails under the new session keys");
      sec_init(&j2, sec, 2);                                               /* the real opponent still gets in */
      CHECK(handshake(&h2, &j2, 1000), "real opponent connects after the replay attempt");
      CHECK(sec_recv(&h2, 1, JADDR, 7010, 1000, oldData, nd, out, &ol, &rep, rp) == SEC_DROP, "old-session data dropped once locked");
      CHECK(sec_recv(&h2, 1, 0x0900007f, 5555, 1000, oldHello, SEC_HELLO_LEN, out, &ol, &rep, hh) == SEC_DROP, "hello from someone else ignored once locked");
      /* a host hello recorded in session 1 is useless to fool a new joiner */
      { Sec j3; unsigned char hOld[64]; sec_init(&j3, sec, 2); sec_hello_make(&h1, j1.sid, hOld);
        CHECK(sec_recv(&j3, 1, HADDR, 7000, 1000, hOld, SEC_HELLO_LEN, out, &ol, &rep, rp) == SEC_DROP && !j3.keyed, "old host hello does not echo the new joiner's id"); sec_close(&j3); }
      sec_close(&h1); sec_close(&j1); sec_close(&h2); sec_close(&j2); }

    /* 6. hello handling: lengths, version, role, rate limit, retransmission */
    { Sec h3, j3; unsigned char hj[64], hh[64]; sec_init(&h3, sec, 1); sec_init(&j3, sec, 2); sec_hello_make(&j3, 0, hj);
      for (int l = 0; l < 64; l++) if (l != SEC_HELLO_LEN) CHECK(sec_recv(&h3, 1, JADDR, 7010, 1000, hj, l, out, &ol, &rep, hh) == SEC_DROP, "hello with a wrong length");
      { unsigned char v[64]; memcpy(v, hj, 36); v[2] = SEC_PROTO + 1; CHECK(sec_recv(&h3, 1, JADDR, 7010, 1000, v, 36, out, &ol, &rep, hh) == SEC_VERSION, "other protocol version reported"); }
      { unsigned char v[64]; memcpy(v, hj, 36); v[3] = 1; CHECK(sec_recv(&h3, 1, JADDR, 7010, 1000, v, 36, out, &ol, &rep, hh) == SEC_DROP, "hello claiming our own role"); }
      CHECK(sec_recv(&h3, 2, JADDR, 7010, 1000, hj, 36, out, &ol, &rep, hh) == SEC_DROP, "hello on the rollback channel");
      for (int i = 0; i < 200; i++) { unsigned char g[36]; RAND_bytes(g, 36); g[0] = 'S'; g[1] = 1; g[2] = SEC_PROTO; g[3] = 2; sec_recv(&h3, 1, 0x0a00007f + i, 1, 2000, g, 36, out, &ol, &rep, hh); }
      CHECK(sec_recv(&h3, 1, JADDR, 7010, 2000, hj, 36, out, &ol, &rep, hh) == SEC_HELLO && rep, "a flood of garbage hellos does not lock the real one out");
      { int okc = 0; for (int i = 0; i < 100; i++) if (sec_recv(&h3, 1, JADDR, 7010, 3000, hj, 36, out, &ol, &rep, hh) == SEC_HELLO) okc++; CHECK(okc == SEC_HELLO_PER_SEC, "valid hellos limited per second"); }
      CHECK(sec_recv(&h3, 1, JADDR, 7010, 4000, hj, 36, out, &ol, &rep, hh) == SEC_HELLO, "limit resets the next second");
      /* more candidates than slots: memory stays bounded and the latest still works */
      for (int i = 0; i < 20; i++) { Sec t; unsigned char ht[64]; sec_init(&t, sec, 2); sec_hello_make(&t, 0, ht); sec_recv(&h3, 1, 0x0b00007f + i, 9, 5000 + i * 1000, ht, 36, out, &ol, &rep, hh); sec_close(&t); }
      CHECK(sec_recv(&h3, 1, JADDR, 7010, 60000, hj, 36, out, &ol, &rep, hh) == SEC_HELLO && rep, "hello again after many others");
      CHECK(sec_recv(&j3, 1, HADDR, 7000, 60000, hh, 36, out, &ol, &rep, rp) == SEC_HELLO && j3.keyed, "joiner keyed");
      CHECK(sec_recv(&j3, 1, HADDR, 7000, 60000, hh, 36, out, &ol, &rep, rp) == SEC_HELLO, "repeated host hello harmless");
      n = sec_seal(&j3, 1, (const unsigned char *)"go", 2, pkt); CHECK(sec_recv(&h3, 1, JADDR, 7010, 60000, pkt, n, out, &ol, &rep, rp) == SEC_DATA && h3.locked, "host locks on first data");
      CHECK(sec_recv(&h3, 1, JADDR, 7010, 60000, hj, 36, out, &ol, &rep, hh) == SEC_HELLO && rep, "late hello from the locked peer is answered again");
      sec_close(&h3); sec_close(&j3); }

    /* 7. random garbage never yields data */
    { int bad = 0; for (int i = 0; i < 200000; i++) { unsigned char g[80]; int l = 1 + (i % 79); RAND_bytes(g, l); if (i & 1) { g[0] = 'S'; g[1] = 2; g[2] = 1; g[3] = 2; } if (sec_recv(&h, 1, JADDR, 7010, 1000, g, l, out, &ol, &rep, rp) == SEC_DATA) bad++; }
      CHECK(bad == 0, "200000 random datagrams: none accepted"); }
    sec_close(&h); sec_close(&j);
    printf("secure channel: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
