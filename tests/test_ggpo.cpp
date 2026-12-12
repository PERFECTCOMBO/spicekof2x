/* Parser harness for the patched rollback library (GGPO + src/ggpo-patch), run on Linux under ASan/UBSan.
 *
 * Two complete sessions (the same Peer2PeerBackend the shim uses: 2 players, 4-byte inputs) talk through an in-memory
 * network. One of them is the "hostile opponent": besides its honest traffic it sends damaged copies of its own packets,
 * replays old ones, duplicates and reorders. Those arrive at the victim exactly where real packets arrive after the secure
 * channel has verified them (Udp::Callbacks::OnMsg), i.e. this is what a player who HAS the join code can send.
 *
 * Pass = no ASSERT is reached (in the real build: message box, game closes), no sanitizer report, and the honest control
 * runs stay in sync. The victim noticing the opponent is gone ("disconnected") is an allowed outcome. */
#include "types.h"
#include "ggponet.h"
#include "udp.h"
#include <vector>
#include <deque>

unsigned spk_fake_clock = 1000;
static unsigned rs = 1; static unsigned rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

struct Pkt { sockaddr_in from; std::vector<unsigned char> d; };
struct Node { Udp *u; int port; std::deque<Pkt> q; };
static Node nodes[2]; static int nNodes;
static int evilPort, evilRate, evilKeep, loss, mutSent; static std::vector<Pkt> history;

Udp::Udp() : _socket(-1), _callbacks(NULL) { }
Udp::~Udp() { for (int i = 0; i < 2; i++) if (nodes[i].u == this) { nodes[i].u = NULL; nodes[i].q.clear(); } }
void Udp::Log(const char *, ...) { }
void Udp::Init(uint16 port, Poll *poll, Callbacks *cb) { _callbacks = cb; _poll = poll; _poll->RegisterLoop(this);
   Node &n = nodes[port == 7000 ? 0 : 1]; n.u = this; n.port = port; n.q.clear(); }
static void deliver(int toPort, int fromPort, const unsigned char *b, int len) {
   Node &n = nodes[toPort == 7000 ? 0 : 1]; if (!n.u || n.q.size() > 4000) return;
   Pkt p; memset(&p.from, 0, sizeof p.from); p.from.sin_family = AF_INET; p.from.sin_port = htons(fromPort); p.from.sin_addr.s_addr = htonl(0x7f000001);
   p.d.assign(b, b + len); n.q.push_back(p);
}
void Udp::SendTo(char *buffer, int len, int, struct sockaddr *dst, int) {
   int to = ntohs(((sockaddr_in *)dst)->sin_port), from = to == 7000 ? 7001 : 7000;
   const unsigned char *b = (const unsigned char *)buffer;
   if (from == evilPort && evilRate) {
      Pkt h; h.d.assign(b, b + len); if (history.size() < 512) history.push_back(h); else history[rnd() % 512] = h;
      int burst = (rnd() % evilRate) == 0 ? 1 + (int)(rnd() % 3) : 0;
      for (int k = 0; k < burst; k++) {
         unsigned char t[4200]; int n = len; memcpy(t, b, len); int mode = rnd() % 12;
         if (mode == 0) { for (int i = 0; i < 6; i++) t[rnd() % len] = (unsigned char)rnd(); }                 /* a few bytes anywhere */
         else if (mode == 1) { for (int i = 5; i < len; i++) t[i] = (unsigned char)rnd(); }                    /* whole body random */
         else if (mode == 2) { n = (int)(rnd() % (unsigned)(len + 1)); }                                         /* cut short, down to nothing */
         else if (mode == 3) { for (int i = 5; i < len; i++) t[i] = 0xff; }
         else if (mode == 4) { t[4] = (unsigned char)rnd(); }                                                    /* any message type */
         else if (mode == 5) { n = len + (int)(rnd() % 3000); for (int i = len; i < n; i++) t[i] = (unsigned char)rnd(); }   /* padded */
         else if (mode == 6 && !history.empty()) { const Pkt &o = history[rnd() % history.size()]; n = (int)o.d.size(); memcpy(t, o.d.data(), n); }   /* an old packet again */
         else if (mode == 7 && len > 30 && t[4] == 3) { unsigned v = rnd() % 3 == 0 ? rnd() : (rnd() % 64) - 8; memcpy(t + 21, &v, 4); }         /* input: start frame */
         else if (mode == 8 && len > 30 && t[4] == 3) { unsigned short v = (unsigned short)rnd(); memcpy(t + 29, &v, 2); t[31] = (unsigned char)(rnd() % 3 ? t[31] : rnd()); }   /* input: bit count, input size */
         else if (mode == 9 && len > 30 && t[4] == 3) { unsigned v = rnd(); memcpy(t + 25, &v, 4); for (int i = 5; i < 21; i++) if (rnd() % 2) t[i] = (unsigned char)rnd(); }   /* input: ack, "who has left" table */
         else if (mode == 10) { for (int i = 2; i < 4; i++) t[i] = (unsigned char)rnd(); }                       /* sequence number */
         else { for (int i = 5; i < len; i++) if (rnd() % 8 == 0) t[i] ^= (unsigned char)(1u << (rnd() % 8)); }  /* bit flips */
         if (evilKeep) { for (int i = 0; i < 4 && i < n && i < len; i++) t[i] = b[i]; }   /* ...and keep magic and sequence number honest (a wrong sequence number only makes the victim ignore the sender until it times out) */
         if (evilKeep && n > 25 && t[4] == 3) t[25] &= 0xfe;   /* half the sessions: never say "I am leaving", so the session lives and the parser sees everything else */
         deliver(to, from, t, n); mutSent++;
         if (rnd() % 4 == 0) deliver(to, from, t, n);                                                            /* and a duplicate */
      }
   }
   if (loss && (int)(rnd() % 100) < loss) return;
   deliver(to, from, b, len);
   if (from == evilPort && evilRate && rnd() % 16 == 0) deliver(to, from, b, len);
}
bool Udp::OnLoopPoll(void *) {
   Node *n = NULL; for (int i = 0; i < 2; i++) if (nodes[i].u == this) n = &nodes[i]; if (!n) return true;
   for (int k = 0; k < 128 && !n->q.empty(); k++) {
      if (!loss && n->q.size() > 1 && rnd() % 23 == 0) std::swap(n->q[0], n->q[1]);                              /* out of order */
      Pkt p = n->q.front(); n->q.pop_front();
      static unsigned char buf[8192]; memset(buf, 0xa5, sizeof buf); if (!p.d.empty()) memcpy(buf, p.d.data(), p.d.size());
      _callbacks->OnMsg(p.from, (UdpMsg *)buf, (int)p.d.size());
   }
   return true;
}

/* ---- the "game": state = frame count + a running hash of every input pair fed to it ---- */
struct Game { GGPOSession *s; GGPOPlayerHandle me, them; unsigned frame, hash; int running, gone, rollbacks; unsigned hist[1 << 16]; };
static Game G[2]; static Game *cur;
static void step(Game *g, unsigned in[2]) { g->hash = (g->hash ^ in[0]) * 16777619u; g->hash = (g->hash ^ in[1]) * 16777619u; g->frame++; g->hist[g->frame & 0xffff] = g->hash; }
static bool cb_begin(const char *) { return true; }
static bool cb_save(unsigned char **b, int *len, int *ck, int) { unsigned *p = (unsigned *)malloc(8); p[0] = cur->frame; p[1] = cur->hash; *b = (unsigned char *)p; *len = 8; *ck = (int)cur->hash; return true; }
static bool cb_load(unsigned char *b, int) { cur->frame = ((unsigned *)b)[0]; cur->hash = ((unsigned *)b)[1]; cur->rollbacks++; return true; }
static bool cb_log(char *, unsigned char *, int) { return true; }
static void cb_free(void *b) { free(b); }
static bool cb_adv(int) { unsigned in[2] = {0, 0}; int d = 0; ggpo_synchronize_input(cur->s, in, sizeof in, &d); step(cur, in); ggpo_advance_frame(cur->s); return true; }
static bool cb_event(GGPOEvent *e) { if (e->code == GGPO_EVENTCODE_RUNNING) cur->running = 1; if (e->code == GGPO_EVENTCODE_DISCONNECTED_FROM_PEER) cur->gone = 1; return true; }

static void start(int i, int delay) {
   Game *g = &G[i]; memset(g, 0, sizeof *g); cur = g;
   GGPOSessionCallbacks cb; memset(&cb, 0, sizeof cb); cb.begin_game = cb_begin; cb.save_game_state = cb_save; cb.load_game_state = cb_load; cb.log_game_state = cb_log; cb.free_buffer = cb_free; cb.advance_frame = cb_adv; cb.on_event = cb_event;
   if (ggpo_start_session(&g->s, &cb, "harness", 2, sizeof(unsigned), i ? 7001 : 7000) != GGPO_OK) { printf("start_session failed\n"); exit(2); }
   ggpo_set_disconnect_timeout(g->s, 3000); ggpo_set_disconnect_notify_start(g->s, 1000);
   for (int p = 0; p < 2; p++) { GGPOPlayer pl; memset(&pl, 0, sizeof pl); pl.size = sizeof pl; pl.player_num = p + 1; GGPOPlayerHandle h;
      if (p == i) pl.type = GGPO_PLAYERTYPE_LOCAL; else { pl.type = GGPO_PLAYERTYPE_REMOTE; strcpy(pl.u.remote.ip_address, "127.0.0.1"); pl.u.remote.port = p ? 7001 : 7000; }
      ggpo_add_player(g->s, &pl, &h); if (p == i) { g->me = h; ggpo_set_frame_delay(g->s, h, delay); } else g->them = h; }
}
/* one session of `frames` ticks; returns 0 ok. honest=1 also demands that both sides agree on every frame both confirmed */
static long framesPlayed; static int quitAt = -1, quitRel = -1, runTick = -1;
static int session(unsigned seed, int frames, int rate, int lossPct, int honest) {
   rs = seed * 2654435761u + 1; history.clear(); evilPort = 7001; evilRate = rate; loss = lossPct;
   int delay = (int)(rnd() % 9);
   start(0, delay); start(1, (int)(rnd() % 9));
   for (int t = 0; t < frames; t++) {
      spk_fake_clock += 16;
      if (quitRel >= 0 && runTick < 0 && G[0].running && G[1].running) { runTick = t; quitAt = t + quitRel; frames = quitAt + 400; }
      if (t == quitAt && G[1].s) { cur = &G[1]; ggpo_close_session(G[1].s); G[1].s = NULL; }   /* the opponent simply goes away */
      for (int i = 0; i < 2; i++) { Game *g = cur = &G[i]; if (!g->s) continue;
         ggpo_idle(g->s, 0);
         if (g->gone) { ggpo_close_session(g->s); g->s = NULL; continue; }     /* what the shim does: end the session, back to local play */
         if (!g->running) continue;
         unsigned in = rnd() % 5 == 0 ? rnd() : 0, ins[2] = {0, 0}; int d = 0;
         if (ggpo_add_local_input(g->s, g->me, &in, sizeof in) != GGPO_OK) continue;
         if (ggpo_synchronize_input(g->s, ins, sizeof ins, &d) != GGPO_OK) continue;
         step(g, ins); ggpo_advance_frame(g->s);
      }
   }
   int bad = 0; if (!honest) framesPlayed += G[0].frame;
   if (honest) {
      if (!G[0].s || !G[1].s || G[0].frame < (unsigned)frames / 2 || G[1].frame < (unsigned)frames / 2) { printf("  honest run %u did not keep running (frames %u / %u, loss %d%%)\n", seed, G[0].frame, G[1].frame, lossPct); bad = 1; }
      else { /* settle: stop sending new inputs is not possible in GGPO, so compare a frame both confirmed long ago */
         unsigned f = (G[0].frame < G[1].frame ? G[0].frame : G[1].frame); f = f > 40 ? f - 40 : 0;
         if (f && G[0].hist[f & 0xffff] != G[1].hist[f & 0xffff]) { printf("  honest run %u: the two sides disagree at frame %u\n", seed, f); bad = 1; } }
   }
   for (int i = 0; i < 2; i++) if (G[i].s) { cur = &G[i]; ggpo_close_session(G[i].s); G[i].s = NULL; }
   return bad;
}
int main(int argc, char **argv) {
   setvbuf(stdout, NULL, _IONBF, 0);
   int nHostile = argc > 1 ? atoi(argv[1]) : 400, bad = 0, ended = 0, survived = 0; long rb = 0;
   for (int s = 1; s <= 12; s++) { bad += session(1000 + s, 3000, 0, s % 3 == 0 ? 10 : (s % 3 == 1 ? 0 : 3), 1); rb += G[0].rollbacks + G[1].rollbacks; }
   printf("honest control: 12 sessions of 3000 frames (0%%, 3%% and 10%% loss, reordering, input delay 0-8), %ld rollbacks: %s\n", rb, bad ? "FAILED" : "both sides agree");
   for (int s = 1; s <= nHostile; s++) { int rate = 1 + s % 7; evilKeep = s & 1; session(s, 2500, rate, s % 5 == 0 ? 5 : 0, 0); if (G[0].gone) ended++; else survived++; }
   printf("hostile opponent: %d sessions of 2500 frames, %d damaged/replayed packets parsed; no assertion, no memory error; victim ended the session in %d, played on to the end in %d (%ld frames played by the victim in all)\n", nHostile, mutSent, ended, survived, framesPlayed);
   { int noticed = 0, n = 300;
     for (int s = 1; s <= n; s++) { evilKeep = 1; quitRel = -1; runTick = -1; quitAt = 200 + (int)((s * 2654435761u) % 900); if (s % 4 == 0) { quitAt = -1; quitRel = (int)(s % 14); }   /* a quarter leave within the first frames of play */
        session(50000 + s, quitAt < 0 ? 100000 : quitAt + 400, s % 3 ? 0 : 4, 0, 0); if (G[0].gone) noticed++; }
     quitAt = -1; quitRel = -1;
     printf("opponent leaves mid-match: %d sessions (some within the first frames, some while damaged packets are arriving): no assertion; the other side noticed within 6.4 s in %d\n", n, noticed);
     if (noticed != n) bad = 1; }
   printf("%s\n", bad ? "FAILED" : "ggpo parser harness: PASS");
   return bad;
}
extern "C" void ggpo_sync_error_hook(const char *) { }
