/* -----------------------------------------------------------------------
 * GGPO.net (http://ggpo.net)  -  Copyright 2009 GroundStorm Studios, LLC.
 *
 * Use of this software is governed by the MIT license that can be found
 * in the LICENSE file.
 */

#include "types.h"
#include "udp.h"
extern "C" { unsigned long ggpo_bind_addr = 0; /* INADDR_ANY; 0x7f000001 = loopback only */ }

SOCKET
CreateSocket(uint16 bind_port, int retries)
{
   SOCKET s;
   sockaddr_in sin;
   uint16 port;
   int optval = 1;

   s = socket(AF_INET, SOCK_DGRAM, 0);
   setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&optval, sizeof optval);
   setsockopt(s, SOL_SOCKET, SO_DONTLINGER, (const char *)&optval, sizeof optval);

   // non-blocking...
   u_long iMode = 1;
   ioctlsocket(s, FIONBIO, &iMode);

   sin.sin_family = AF_INET;
   sin.sin_addr.s_addr = htonl(ggpo_bind_addr);
   for (port = bind_port; port <= bind_port + retries; port++) {
      sin.sin_port = htons(port);
      if (bind(s, (sockaddr *)&sin, sizeof sin) != SOCKET_ERROR) {
         Log("Udp bound to port: %d.\n", port);
         return s;
      }
   }
   closesocket(s);
   return INVALID_SOCKET;
}

Udp::Udp() :
   _socket(INVALID_SOCKET),
   _callbacks(NULL)
{
}

Udp::~Udp(void)
{
   if (_socket != INVALID_SOCKET) {
      closesocket(_socket);
      _socket = INVALID_SOCKET;
   }
}

void
Udp::Init(uint16 port, Poll *poll, Callbacks *callbacks)
{
   _callbacks = callbacks;

   _poll = poll;
   _poll->RegisterLoop(this);

   Log("binding udp socket to port %d.\n", port);
   _socket = CreateSocket(port, 0);
}

/* spicekof2x v1.0.3: every datagram of the rollback library goes through the shim's secure channel (spk_sec.h, channel 2):
 * sealed with AES-256-GCM on the way out, verified and replay-checked on the way in, before anything here parses it. */
extern "C" {
   int spk_net_on = 0;                                    /* set by the shim once the channel exists */
   int spk_net_seal(const char *in, int len, char *out);  /* -> datagram length (len + 28) or -1 */
   int spk_net_open(unsigned addr, unsigned short port, const char *in, int len, char *out);   /* -> plaintext length or -1 */
   int spk_ggpo_fuzz = 0; int spk_ggpo_fuzz_keep = 0; unsigned spk_ggpo_fuzz_sent = 0; int spk_ggpo_loss = 0; unsigned spk_ggpo_loss_dropped = 0; unsigned spk_ggpo_rx_capped = 0;
}
#define SPK_SEAL_OVERHEAD 28
#define SPK_MAX_RX_PER_POLL 128     /* audit: receive work per poll is bounded, whoever is sending */

static int spk_send(SOCKET s, const char *buffer, int len, int flags, struct sockaddr *dst, int destlen) {
   if (!spk_net_on) return sendto(s, buffer, len, flags, dst, destlen);
   char out[MAX_UDP_PACKET_SIZE + SPK_SEAL_OVERHEAD];
   if (len < 0 || len > MAX_UDP_PACKET_SIZE) return SOCKET_ERROR;
   int n = spk_net_seal(buffer, len, out);
   if (n < 0) return SOCKET_ERROR;
   int r = sendto(s, out, n, flags, dst, destlen);
   return r == SOCKET_ERROR ? r : len;
}

void
Udp::SendTo(char *buffer, int len, int flags, struct sockaddr *dst, int destlen)
{
   struct sockaddr_in *to = (struct sockaddr_in *)dst;

#ifdef SPK_TEST
   /* test aids, compiled into the test build only ([Debug] NetFuzz / NetLossPct of the shim).
    * fuzz: about one packet in N also goes out as a damaged copy. The 5-byte header stays valid and the copy is sealed
    * properly, so the other PC really parses it - the way a hostile opponent's packets would arrive. */
   static unsigned fz = 0x2545F491u;
   if (spk_ggpo_fuzz > 0 && len > 5 && len <= MAX_UDP_PACKET_SIZE) {
      fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5;
      if (fz % (unsigned)spk_ggpo_fuzz == 0) {
         char tmp[MAX_UDP_PACKET_SIZE]; int n = len;
         for (int i = 0; i < len; i++) tmp[i] = buffer[i];
         int mode = (fz >> 8) % 4;
         if (mode == 0) { for (int k = 0; k < 6; k++) { fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5; tmp[5 + fz % (unsigned)(len - 5)] = (char)(fz >> 9); } }
         else if (mode == 1) { for (int i = 5; i < len; i++) { fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5; tmp[i] = (char)(fz >> 11); } }
         else if (mode == 2) { n = 5 + (int)((fz >> 12) % (unsigned)(len - 4)); }
         else { for (int i = 5; i < len; i++) tmp[i] = (char)0xff; }
         /* about one damaged copy in eight also gets a message type the protocol may not have */
         if (((fz >> 20) & 7) == 0 && n > 4) tmp[4] = (char)(fz >> 23);
         /* NetFuzzKeep=1: leave the five "player has left" bits of an input message as they were, so the session survives
          * and the damaged copies keep exercising the rest of the parser (without it the first one ends the session) */
         if (spk_ggpo_fuzz_keep && (unsigned char)buffer[4] == 3 && len >= 30) { static const int kb[5] = {5, 9, 13, 17, 25}; for (int k = 0; k < 5; k++) if (kb[k] < n) tmp[kb[k]] = (char)((tmp[kb[k]] & ~1) | (buffer[kb[k]] & 1)); }
         spk_send(_socket, tmp, n, flags, dst, destlen);
         spk_ggpo_fuzz_sent++;
      }
   }
   if (spk_ggpo_loss > 0) { fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5; if ((int)((fz >> 4) % 100) < spk_ggpo_loss) { spk_ggpo_loss_dropped++; return; } }
#endif
   int res = spk_send(_socket, buffer, len, flags, dst, destlen);
   if (res == SOCKET_ERROR) {
      DWORD err = WSAGetLastError();
      Log("unknown error in sendto (erro: %d  wsaerr: %d).\n", res, err);
      /* spicekof2x audit: was an ASSERT (message box + exit). A failed send is a network problem, not a reason to close the game. */
   }
   char dst_ip[1024];
   Log("sent packet length %d to %s:%d (ret:%d).\n", len, inet_ntop(AF_INET, (void *)&to->sin_addr, dst_ip, ARRAY_SIZE(dst_ip)), ntohs(to->sin_port), res);
}

bool
Udp::OnLoopPoll(void *cookie)
{
   uint8          recv_buf[MAX_UDP_PACKET_SIZE + SPK_SEAL_OVERHEAD];
   uint8          plain_buf[MAX_UDP_PACKET_SIZE + SPK_SEAL_OVERHEAD];
   int            handled = 0;
   sockaddr_in    recv_addr;
   int            recv_addr_len;

   for (;;) {
      if (++handled > SPK_MAX_RX_PER_POLL) { spk_ggpo_rx_capped++; break; }
      recv_addr_len = sizeof(recv_addr);
      int len = recvfrom(_socket, (char *)recv_buf, sizeof(recv_buf), 0, (struct sockaddr *)&recv_addr, &recv_addr_len);

      // TODO: handle len == 0... indicates a disconnect.

      if (len == -1) {
         int error = WSAGetLastError();
         if (error != WSAEWOULDBLOCK) {
            Log("recvfrom WSAGetLastError returned %d (%x).\n", error, error);
         }
         break;
      } else if (len > 0) {
         char src_ip[1024];
         Log("recvfrom returned (len:%d  from:%s:%d).\n", len, inet_ntop(AF_INET, (void*)&recv_addr.sin_addr, src_ip, ARRAY_SIZE(src_ip)), ntohs(recv_addr.sin_port) );
         UdpMsg *msg = (UdpMsg *)recv_buf;
         if (spk_net_on) {
            len = spk_net_open((unsigned)recv_addr.sin_addr.S_un.S_addr, recv_addr.sin_port, (const char *)recv_buf, len, (char *)plain_buf);
            if (len < 0 || len > MAX_UDP_PACKET_SIZE) continue;      /* not from this session's opponent, damaged, replayed or stale */
            msg = (UdpMsg *)plain_buf;
         }
         _callbacks->OnMsg(recv_addr, msg, len);
      } 
   }
   return true;
}


void
Udp::Log(const char *fmt, ...)
{
   char buf[1024];
   size_t offset;
   va_list args;

   strcpy_s(buf, "udp | ");
   offset = strlen(buf);
   va_start(args, fmt);
   vsnprintf(buf + offset, ARRAY_SIZE(buf) - offset - 1, fmt, args);
   buf[ARRAY_SIZE(buf)-1] = '\0';
   ::Log(buf);
   va_end(args);
}
