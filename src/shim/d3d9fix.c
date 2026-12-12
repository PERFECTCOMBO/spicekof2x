/* KOF XIII Climax (Type X2) windowed-mode d3d9 shim.
 * Drop d3d9.dll next to game.exe. Forces the game's Direct3D 9 device into
 * windowed mode and logs what the renderer does to kof13_d3d9fix.log.
 * Optional kof13_d3d9fix.ini:
 *   [Window]
 *   Width=0        ; client width  (0 = game's render width)
 *   Height=0       ; client height (0 = game's render height)
 *   Borderless=0   ; 1 = no title bar
 *   Windowed=1     ; 0 = leave fullscreen alone (log only)
 */
typedef unsigned int UINT, DWORD, BOOL;
typedef unsigned short WORD;
typedef long LONG, HRESULT;
typedef void *HANDLE, *HWND, *HMODULE, *LPVOID;
typedef struct { LONG left, top, right, bottom; } RECT;
typedef long LPARAM_;

#define WINAPI __stdcall
#define IMPORT __declspec(dllimport)
#include "mini_crt.h"

IMPORT HMODULE WINAPI LoadLibraryA(const char *);
IMPORT void *WINAPI GetProcAddress(HMODULE, const char *);
IMPORT UINT WINAPI GetSystemDirectoryA(char *, UINT);
IMPORT DWORD WINAPI GetModuleFileNameA(HMODULE, char *, DWORD);
IMPORT BOOL WINAPI VirtualProtect(void *, unsigned long, DWORD, DWORD *);
IMPORT HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
IMPORT BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMPORT BOOL WINAPI CloseHandle(HANDLE);
IMPORT DWORD WINAPI SetFilePointer(HANDLE, LONG, LONG *, DWORD);
IMPORT UINT WINAPI GetPrivateProfileIntA(const char *, const char *, int, const char *);
IMPORT DWORD WINAPI GetTickCount(void);
IMPORT HMODULE WINAPI GetModuleHandleA(const char *);
IMPORT DWORD WINAPI GetLastError(void);
IMPORT DWORD WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, DWORD, const char *);
IMPORT HANDLE WINAPI CreateThread(void *, unsigned long, DWORD(WINAPI *)(void *), void *, DWORD, DWORD *);
IMPORT void WINAPI Sleep(DWORD);
IMPORT BOOL WINAPI GetFileAttributesExA(const char *, int, void *);
IMPORT UINT WINAPI SendInput(UINT, void *, int);
IMPORT HWND WINAPI GetForegroundWindow(void);
IMPORT UINT WINAPI timeBeginPeriod(UINT);
IMPORT BOOL WINAPI CryptAcquireContextA(DWORD *, const char *, const char *, DWORD, DWORD);
IMPORT BOOL WINAPI CryptImportKey(DWORD, const unsigned char *, DWORD, DWORD, DWORD, DWORD *);
IMPORT BOOL WINAPI CryptExportKey(DWORD, DWORD, DWORD, DWORD, unsigned char *, DWORD *);
IMPORT BOOL WINAPI CryptDestroyKey(DWORD);
IMPORT BOOL WINAPI CryptEncrypt(DWORD, DWORD, BOOL, DWORD, unsigned char *, DWORD *, DWORD);
IMPORT BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
IMPORT void WINAPI SetLastError(DWORD);
IMPORT int __cdecl wsprintfA(char *, const char *, ...);
IMPORT LONG WINAPI GetWindowLongA(HWND, int);
IMPORT LONG WINAPI SetWindowLongA(HWND, int, LONG);
IMPORT BOOL WINAPI SetWindowPos(HWND, HWND, int, int, int, int, UINT);
IMPORT BOOL WINAPI AdjustWindowRectEx(RECT *, DWORD, BOOL, DWORD);
IMPORT int WINAPI GetSystemMetrics(int);
IMPORT BOOL WINAPI ShowWindow(HWND, int);
IMPORT BOOL WINAPI IsWindow(HWND);
/* end the process at once (no DLL unload work that can hang and leave game.exe behind) */
static void kof_die(void) { typedef HANDLE (WINAPI *GCP_t)(void); typedef BOOL (WINAPI *TP_t)(HANDLE, UINT); HMODULE k = GetModuleHandleA("kernel32.dll");
    TP_t tp = (TP_t)GetProcAddress(k, "TerminateProcess"); GCP_t gc = (GCP_t)GetProcAddress(k, "GetCurrentProcess"); if (tp && gc) tp(gc(), 0); }
IMPORT BOOL WINAPI EnumDisplayMonitors(void *, const RECT *, BOOL(WINAPI *)(void *, void *, RECT *, LPARAM_), LPARAM_);
IMPORT BOOL WINAPI GetMonitorInfoA(void *, void *);
IMPORT BOOL WINAPI GetClientRect(HWND, RECT *);
IMPORT void *WINAPI GetDC(HWND);
IMPORT int WINAPI ReleaseDC(HWND, void *);
IMPORT int WINAPI FillRect(void *, const RECT *, void *);
IMPORT BOOL WINAPI SetWindowTextA(HWND, const char *);
IMPORT void *WINAPI GetStockObject(int);
IMPORT BOOL WINAPI SetProcessDPIAware(void);

typedef struct {
    UINT BackBufferWidth, BackBufferHeight, BackBufferFormat, BackBufferCount;
    UINT MultiSampleType; DWORD MultiSampleQuality; UINT SwapEffect;
    HWND hDeviceWindow; BOOL Windowed; BOOL EnableAutoDepthStencil;
    UINT AutoDepthStencilFormat; DWORD Flags;
    UINT FullScreen_RefreshRateInHz, PresentationInterval;
} D3DPP;

static HMODULE real;
static char logpath[300], inipath[300];
static void np_hook_seed(int say);
static void np_hook_menu(void);
static int cfgNetLoadLag, npMenuHooked, cfgNetSkew, cfgNetNoMenuBar;
/* v49: the game's Lua 5.1 states are all created by lua_newstate(0x6b2c80) from 0x6c4f20 with the allocator
 * 0x6c4e00 (free -> 0x5510b0(ptr), realloc -> 0x5510a0(ptr, size)). Replacing the pushed allocator address
 * (imm32 at 0x6c4f2a) puts every Lua allocation under our control. Step 1: only count. */
static volatile unsigned luaLive, luaBlocks, luaAllocs, luaFrees, luaGrows, luaPeak, luaBigBlk;
static unsigned cfgNetHpLo; static unsigned cfgNetDump;
/* ---------- v50: Lua heap in our own arena, with per-frame undo (NetLua=2) ----------
 * Measured: about 26 MB of Lua data in 430,000 blocks, only 1-2 allocations a frame. Copying it every frame is too
 * slow, so: all Lua memory comes from one region allocated with MEM_WRITE_WATCH. At every state save the pages
 * written since the previous save are copied (their old content, from a shadow copy) into that frame's undo
 * record. Going back to frame f = put back the undo records of the frames after f, newest first. The allocator's
 * own lists live inside the region, so allocations and frees made in the undone frames are undone with it. */
#define LA_SIZE (64u << 20)
#define LA_RING 16
#define LA_UMAX 4096   /* most pages one frame's undo record may hold */
#define LA_POOL 8192   /* v56: undo pages shared by all records (32 MB); a record that needs room pushes out the oldest ones */
typedef struct { unsigned magic, bump, used, blocks, freeS[65], freeL[32]; } LaHdr;
typedef struct { int frame, n, bad; unsigned start; unsigned pg[LA_UMAX]; } LaUndoHdr;
static unsigned laPoolPos;
static unsigned char *laBase, *laShadow, *laUndoData; static LaUndoHdr *laUndo; static void **laDirty;
static volatile long laLock; static int laOn, laTrack, laLastCp = -1, laBaseCp; static unsigned laFallback, laMaxDirty, laSumDirty, laNCp, laRewinds, laRewindFail, laTCp, laTCpMax;
static unsigned (WINAPI *pGetWriteWatch)(DWORD, void *, DWORD, void **, DWORD *, DWORD *); static unsigned (WINAPI *pResetWriteWatch)(void *, DWORD);
static void la_lock(void) { while (__sync_lock_test_and_set(&laLock, 1)) Sleep(0); }
static void la_unlock(void) { __sync_lock_release(&laLock); }
static int la_cls(unsigned n, unsigned *size) { if (n <= 512) { unsigned c = (n + 7) >> 3; if (!c) c = 1; *size = c * 8; return (int)c; } unsigned p = 10; while ((1u << p) < n) p++; *size = 1u << p; return 100 + (int)p; }
static void *la_alloc(unsigned n) {
    LaHdr *h = (LaHdr *)laBase; unsigned size; int c = la_cls(n, &size); unsigned *head = c < 100 ? &h->freeS[c] : &h->freeL[c - 100];
    if (*head) { unsigned o = *head; *head = *(unsigned *)(laBase + o); h->used += size; h->blocks++; return laBase + o; }
    if (h->bump + size > LA_SIZE) return 0;
    unsigned o = h->bump; h->bump += size; h->used += size; h->blocks++; return laBase + o;
}
static void la_free(void *ptr, unsigned osize) {
    LaHdr *h = (LaHdr *)laBase; unsigned size; int c = la_cls(osize, &size); unsigned *head = c < 100 ? &h->freeS[c] : &h->freeL[c - 100];
    unsigned o = (unsigned)((unsigned char *)ptr - laBase); *(unsigned *)(laBase + o) = *head; *head = o; h->used -= size; h->blocks--;
}
static int la_in(void *p) { return (unsigned char *)p >= laBase && (unsigned char *)p < laBase + LA_SIZE; }
static void *__cdecl np_lalloc(void *ud, void *ptr, unsigned osize, unsigned nsize) {
    typedef void *(__cdecl *LA_t)(void *, void *, unsigned, unsigned); LA_t orig = (LA_t)0x6c4e00; void *r = 0;
    if (!laOn) { r = orig(ud, ptr, osize, nsize);
        if (nsize == 0) { if (ptr) { luaFrees++; luaBlocks--; luaLive -= osize; } }
        else if (r) { if (!ptr) { luaAllocs++; luaBlocks++; luaLive += nsize; } else { luaGrows++; luaLive += nsize - osize; }
            if (nsize > luaBigBlk) luaBigBlk = nsize; if (luaLive > luaPeak) luaPeak = luaLive; }
        return r; }
    if (ptr && !la_in(ptr)) {                      /* a block the arena could not hold earlier */
        if (nsize == 0) { orig(ud, ptr, osize, 0); return 0; }
        return orig(ud, ptr, osize, nsize); }
    la_lock();
    if (nsize == 0) { if (ptr) { la_free(ptr, osize); luaFrees++; } }
    else if (!ptr) { r = la_alloc(nsize); luaAllocs++; }
    else { unsigned so, sn; if (la_cls(osize, &so) == la_cls(nsize, &sn)) r = ptr;
        else { r = la_alloc(nsize); if (r) { memcpy(r, ptr, osize < nsize ? osize : nsize); la_free(ptr, osize); } }
        luaGrows++; }
    { LaHdr *h = (LaHdr *)laBase; luaLive = h->used; luaBlocks = h->blocks; if (h->used > luaPeak) luaPeak = h->used; if (nsize > luaBigBlk) luaBigBlk = nsize; }
    la_unlock();
    if (nsize && !r) { laFallback++; r = orig(ud, 0, 0, nsize); if (r && ptr) { memcpy(r, ptr, osize < nsize ? osize : nsize); la_lock(); la_free(ptr, osize); la_unlock(); } }
    return r;
}
static int la_init(void) {
    typedef void *(WINAPI *VA_t)(void *, DWORD, DWORD, DWORD); HMODULE k = GetModuleHandleA("kernel32.dll"); VA_t va = (VA_t)GetProcAddress(k, "VirtualAlloc");
    pGetWriteWatch = (void *)GetProcAddress(k, "GetWriteWatch"); pResetWriteWatch = (void *)GetProcAddress(k, "ResetWriteWatch");
    if (!va || !pGetWriteWatch || !pResetWriteWatch) return 0;
    laBase = (unsigned char *)va(0, LA_SIZE, 0x3000 | 0x200000, 4); laShadow = (unsigned char *)va(0, LA_SIZE, 0x3000, 4);
    laUndoData = (unsigned char *)va(0, LA_POOL * 4096u, 0x3000, 4); laUndo = (LaUndoHdr *)va(0, LA_RING * sizeof(LaUndoHdr), 0x3000, 4); laDirty = (void **)va(0, (LA_SIZE >> 12) * sizeof(void *), 0x3000, 4);
    if (!laBase || !laShadow || !laUndoData || !laUndo || !laDirty) return 0;
    LaHdr *h = (LaHdr *)laBase; h->magic = 0x4c41; h->bump = 4096; laOn = 1; return 1;
}
/* pages of the used part written since the last call; resets the watch */
static int la_dirty(void) { LaHdr *h = (LaHdr *)laBase; DWORD cnt = LA_SIZE >> 12, gran = 0; unsigned len = (h->bump + 4095) & ~4095u;
    if (pGetWriteWatch(1, laBase, len, laDirty, &cnt, &gran) != 0) return -1; return (int)cnt; }
static void la_begin(void) { if (!laOn) return; la_lock(); LaHdr *h = (LaHdr *)laBase; memcpy(laShadow, laBase, (h->bump + 4095) & ~4095u); pResetWriteWatch(laBase, LA_SIZE);
    laLastCp = -1; laBaseCp = 0; laTrack = 1; laPoolPos = 0; laMaxDirty = laSumDirty = laNCp = laRewinds = laRewindFail = laTCp = laTCpMax = 0; for (int i = 0; i < LA_RING; i++) laUndo[i].frame = -1; la_unlock(); }
static void la_end(void) { laTrack = 0; }
static unsigned qtick(void);
static void la_checkpoint(int frame) {
    if (!laTrack) return; unsigned t0 = qtick(); la_lock();
    int n = la_dirty(); LaUndoHdr *u = 0;
    if (n >= 0) {
        if (laLastCp >= 0 && frame == laLastCp + 1) { u = &laUndo[laLastCp % LA_RING]; u->frame = laLastCp; u->n = 0; u->bad = n > LA_UMAX || n > LA_POOL;
            if (!u->bad) { if (laPoolPos + (unsigned)n > LA_POOL) laPoolPos = 0; u->start = laPoolPos; laPoolPos += (unsigned)n;
                for (int r = 0; r < LA_RING; r++) { LaUndoHdr *o = &laUndo[r]; if (o != u && o->frame >= 0 && !o->bad && o->n > 0 && o->start < u->start + (unsigned)n && u->start < o->start + (unsigned)o->n) o->frame = -1; } } }
        else if (frame != laLastCp) laBaseCp = frame;                    /* first save of the round, or a gap: nothing older can be undone */
        unsigned char *ud = u && !u->bad ? laUndoData + u->start * 4096u : 0;
        for (int i = 0; i < n; i++) { unsigned pg = (unsigned)((unsigned char *)laDirty[i] - laBase) >> 12;
            if (u && !u->bad) { u->pg[u->n] = pg; memcpy(ud + (unsigned)u->n * 4096u, laShadow + pg * 4096u, 4096); u->n++; }
            memcpy(laShadow + pg * 4096u, laBase + pg * 4096u, 4096); }
        if ((unsigned)n > laMaxDirty) laMaxDirty = (unsigned)n; laSumDirty += (unsigned)n; laNCp++; laLastCp = frame; }
    la_unlock(); t0 = qtick() - t0; laTCp += t0; if (t0 > laTCpMax) laTCpMax = t0;
}
static void la_rewind(int frame) {
    if (!laTrack || laLastCp < 0 || frame > laLastCp) return; la_lock();
    int ok = frame >= laBaseCp; for (int k = laLastCp - 1; ok && k >= frame; k--) { LaUndoHdr *u = &laUndo[k % LA_RING]; if (u->frame != k || u->bad) ok = 0; }
    if (!ok) { laRewindFail++; la_unlock(); return; }
    int n = la_dirty(); for (int i = 0; i < n; i++) { unsigned pg = (unsigned)((unsigned char *)laDirty[i] - laBase) >> 12; memcpy(laBase + pg * 4096u, laShadow + pg * 4096u, 4096); }
    for (int k = laLastCp - 1; k >= frame; k--) { LaUndoHdr *u = &laUndo[k % LA_RING]; unsigned char *ud = laUndoData + u->start * 4096u;
        for (int i = 0; i < u->n; i++) { memcpy(laBase + u->pg[i] * 4096u, ud + (unsigned)i * 4096u, 4096); memcpy(laShadow + u->pg[i] * 4096u, ud + (unsigned)i * 4096u, 4096); }
        u->frame = -1; }
    pResetWriteWatch(laBase, LA_SIZE); laLastCp = frame; laRewinds++; la_unlock();
}
static int np_hook_lua(void) {
    unsigned char *p = (unsigned char *)0x6c4f29; DWORD old; int ok = 0;
    if (!VirtualProtect(p, 5, 0x40, &old)) return 0;
    if (p[0] == 0x68 && *(DWORD *)(p + 1) == 0x6c4e00) { *(DWORD *)(p + 1) = (DWORD)np_lalloc; ok = 1; }
    VirtualProtect(p, 5, old, &old); return ok;
}
static int luaHooked;
IMPORT BOOL WINAPI WritePrivateProfileStringA(const char *, const char *, const char *, const char *);
IMPORT BOOL WINAPI TextOutA(void *, int, int, const char *, int);
IMPORT DWORD WINAPI SetTextColor(void *, DWORD);
IMPORT DWORD WINAPI SetBkColor(void *, DWORD);
IMPORT void *WINAPI SelectObject(void *, void *);
IMPORT BOOL WINAPI GetTextExtentPoint32A(void *, const char *, int, void *);
IMPORT void *WINAPI CreateCompatibleDC(void *);
IMPORT void *WINAPI CreateDIBSection(void *, const void *, UINT, void **, HANDLE, DWORD);
IMPORT void *WINAPI CreateFontA(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, const char *);
IMPORT BOOL WINAPI DeleteObject(void *);
IMPORT BOOL WINAPI DeleteDC(void *);
/* v41 debug keys, all off by default: [Debug] NetScript=1 (scripted inputs during rollback rounds), NetScriptMask=hex
 * button bits player 2 presses, NetLatencyMs (GGPO's simulated send latency), NetTrace=1 (per-frame trace file) */
static int cfgNetTraceBadOnly;
static unsigned cfgNetSecret; static unsigned char cfgNetKey[16]; static int cfgNetFuzz, cfgNetLoss; static unsigned npFuzzSent;
extern int spk_ggpo_fuzz, spk_ggpo_fuzz_keep; extern unsigned spk_ggpo_fuzz_sent; extern int spk_ggpo_loss; extern int spk_net_on; extern int spk_ggpo_attack; extern unsigned spk_ggpo_attack_sent, spk_ggpo_guard_hits, spk_ggpo_loss_dropped, spk_ggpo_rx_capped;
static int cfgNetScript, cfgNetLat, cfgNetTrace, cfgNetLocal = 7000; static DWORD cfgNetScriptMask, cfgNetScriptStart;
static int cfgNetNoMute, cfgNetNoSilent;   /* debug: keep sound / presenting on during replayed frames */
static unsigned npRoundF0, npAddedF = ~0u, npDecF, npDecWaits, npIntroWaits;
static char inipathG[300];
/* scripted round inputs (button word: 1 A, 2 B, 4 C, 8 D, 0x100 right, 0x200 up, 0x400 left, 0x800 down, 0x1000 start).
 * NetScript=1: P2 taps A every 2 s.  2: both walk in for 1.5 s, then P2 taps A 3x a second (hits, hitstop, KO).
 * 3: P2 (on the right) does down, down-left, left+A every 3 s (projectile), P1 stands.  side: 1 = P1, 2 = P2. */
static unsigned npBarSeq_fwd(void);
static DWORD np_script(int mode, int side, unsigned f) {
    if (mode == 7 && side == 1) return f < 60 ? 0 : ((f / 40) & 1) ? 0x100 : 0;   /* v55 mode 7: P1 only steps forward now and then, P2 mashes as in mode 6 - rounds end by KO */
    if (mode == 10) {   /* v58 mode 10: both players run random "macros" of 12 frames: special-move motions, super motions, MAX activation, rolls, blowback, jump-ins, low strings. Another sequence every round. */
        if (f < 60) return 0;
        unsigned sl = f / 12, i = (f % 12) / 2, h = (sl * 2654435761u) ^ ((unsigned)side * 0x9e3779b9u) ^ (cfgNetScriptMask * 0x85ebca6bu) ^ (npBarSeq_fwd() * 0xc2b2ae35u); h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
        unsigned F = ((h >> 8) & 7) ? (side == 2 ? 0x400u : 0x100u) : (side == 2 ? 0x100u : 0x400u), B = F ^ 0x500u, D = 0x800, U = 0x200;   /* usually facing the other player */
        enum { A_ = 1, B_ = 2, C_ = 4, D_ = 8 };
        static const unsigned char m[16][6][2] = {   /* {direction code, buttons}: direction 0 none 1 F 2 B 3 D 4 DF 5 DB 6 UF 7 U */
            {{0,0},{0,0},{0,0},{0,0},{0,0},{0,0}}, {{1,0},{1,0},{1,0},{1,0},{1,0},{1,0}},
            {{3,0},{4,0},{1,A_},{0,0},{0,0},{0,0}}, {{3,0},{4,0},{1,C_},{0,0},{0,0},{0,0}},
            {{3,0},{5,0},{2,B_},{0,0},{0,0},{0,0}}, {{3,0},{5,0},{2,D_},{0,0},{0,0},{0,0}},
            {{1,0},{3,0},{4,C_},{0,0},{0,0},{0,0}}, {{3,0},{4,0},{1,0},{3,0},{4,0},{1,A_}},
            {{3,0},{5,0},{2,0},{3,0},{5,0},{2,C_}}, {{0,B_|C_},{0,0},{1,0},{1,C_},{0,0},{0,0}},
            {{1,A_|B_},{0,0},{0,0},{0,0},{0,0},{0,0}}, {{1,0},{1,C_|D_},{0,0},{0,0},{0,0},{0,0}},
            {{6,0},{6,0},{0,0},{0,0},{0,C_},{0,0}}, {{3,B_},{3,0},{3,B_},{3,0},{3,A_},{3,0}},
            {{1,0},{1,C_},{3,0},{4,0},{1,A_},{0,0}}, {{3,0},{4,0},{1,A_|C_},{0,0},{1,0},{1,D_}} };
        unsigned dc = m[h & 15][i][0], bt = m[h & 15][i][1];
        unsigned d = dc == 1 ? F : dc == 2 ? B : dc == 3 ? D : dc == 4 ? (D | F) : dc == 5 ? (D | B) : dc == 6 ? (U | F) : dc == 7 ? U : 0;
        return d | (((f % 12) & 1) ? 0 : bt);   /* a button is down for the first frame of its 2-frame step */
    }
    if (mode == 9 && side == 2) mode = 3;   /* v57 mode 9: P2 throws the projectile of mode 3, P1 mashes at random */
    if (mode == 8 && side == 2) mode = 4;   /* v56 mode 8: P2 does the low-hit strings of mode 4, P1 mashes at random - blocked and traded hits, rounds end by KO */
    if (mode >= 5 && mode <= 9) {   /* v53: both players mash at random (same sequence every run): a new stick position and button set every 5 frames */
        if (f < 60) return 0;
        unsigned w = f / 5, h = (w * 2654435761u) ^ ((unsigned)side * 0x9e3779b9u) ^ (cfgNetScriptMask * 0x85ebca6bu) ^ (npBarSeq_fwd() * 0xc2b2ae35u);   /* NetScriptMask picks another sequence; every round has its own */ h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
        static const unsigned short dirs[16] = {0, 0, 0x400, 0x400, 0x100, 0x100, 0x800, 0x800, 0x200, 0xC00, 0x900, 0x600, 0x300, 0x400, 0x100, 0};
        unsigned d = dirs[h & 15], b = 0;
        if (mode >= 6 && (h & 0x30000) && d != 0x800) d = (d & 0xA00) | (side == 2 ? 0x400 : 0x100);   /* mode 6: mostly walk at each other, so rounds end by KO */
        if ((f % 5) < 2) { if (!(h & 0x300)) b |= 1; if (!(h & 0xC00)) b |= 2; if (!(h & 0x3000)) b |= 4; if (!(h & 0xC000)) b |= 8; }
        return d | b;
    }
    if (mode == 2) { if (side == 1) return f < 90 ? 0x100 : 0; return 0x400 | ((f % 24) < 3 ? 4 : 0); }   /* P2 keeps walking in and presses C: close heavy hits and throws until KO */
    if (mode == 4) { if (side == 1) return 0; return (f % 50) < 20 ? 0x400 : (0x800 | ((f % 8) < 3 ? 2 : 0)); }   /* P2: step in, then crouching B x4, repeat - fast low hits until KO */
    if (mode == 3) { unsigned k = f % 180; if (side != 2 || f < 60) return 0; return k < 3 ? 0x800 : k < 6 ? 0xC00 : k < 9 ? 0x401 : 0; }
    return side == 2 && f >= 300 && (f % 120) < 3 ? cfgNetScriptMask : 0;
}
static void np_status(const char *st) { if (inipathG[0]) WritePrivateProfileStringA("Status", "Net", st, inipathG); }
/* v40: player names. Shown by the game itself in place of its "CHALLENGER" label, so only characters that
 * label's font is known to have: capitals, digits, space and a few signs; 12 at most. */
static char cfgNetName[16];
static void np_name_clean(char *out, const char *in) {
    int o = 0;
    for (int i = 0; in[i] && i < 40 && o < 12; i++) { char c = in[i]; if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '!' || (c == ' ' && o > 0)) out[o++] = c; }
    while (o > 0 && out[o - 1] == ' ') o--;
    out[o] = 0;
}
static int cfgFpsLimit = 60;   /* [Display] FpsLimit: the game's speed follows the screen's refresh rate, so cap it (0 = off) */
static volatile int cfgInDelay = -1;   /* [Game] InputDelay: -1 leave the cabinet setting alone, 0 force off, 1 force on */
static int cfgNetHud = 1, cfgNetHudTop;
static volatile int cfgFps;   /* [Display] ShowFPS=1: frames shown per second, top-left corner */
static int cfgHudFilter = 1;
static char cfgStage[16]; static unsigned stageIdx; static void np_hook_stage(void);
static int cfgW, cfgH, cfgBorderless, cfgWindowed = 1, cfgRW = 1280, cfgRH = 720, cfgMonitor, cfgKeepAspect = 1, cfgVerbose, cfgScale = 1, cfgVsync = 1, cfgHiRes, cfgHiMode, cfgSharpen, cfgProbe; static int npFixTs = 1, cfgNetHitchMs; static int cfgNetAuto, cfgNetAdapt, cfgNetPingAdd, cfgNetPingStep, cfgNetPingStepAt = 1800; static int cfgRbTypes = 1023, cfgRbStress, cfgRbSync, cfgRbGgpo, cfgRbGgCheck = 7; static int cfgNet, cfgNetEcho, cfgNetPort = 7000, cfgNetDelay = 3, cfgNetRb, cfgNetRbDelay = 2; static char cfgNetPeer[64]; /* 0 off, 1 sharp, 2 smooth */
static UINT curW, curH;
static unsigned long frames;
static DWORD t0;

static void lgraw(const char *s) {
    HANDLE h = CreateFileA(logpath, 4 /*FILE_APPEND_DATA*/, 3, 0, 4 /*OPEN_ALWAYS*/, 0x80, 0);
    if (h == (HANDLE)-1) return;
    DWORD n = 0, len = 0; while (s[len]) len++;
    SetFilePointer(h, 0, 0, 2);
    WriteFile(h, s, len, &n, 0); WriteFile(h, "\r\n", 2, &n, 0);
    CloseHandle(h);
}

#define lg(x) do { if (cfgVerbose) lgraw(x); } while (0)
static int pathsdone, profileOn;
static void init_paths(void) {
    if (pathsdone) return; pathsdone = 1;
    char p[300]; int i, slash = 0;
    DWORD n = GetModuleFileNameA(0, p, 260);
    for (i = 0; i < (int)n; i++) if (p[i] == '\\') slash = i;
    p[slash + 1] = 0;
    wsprintfA(logpath, "%sspicekof2x.log", p);
    wsprintfA(inipath, "%sspicekof2x.ini", p);
    /* v42: a second copy of the game can run from the same folder with its own settings and log:
     * environment variable SPICEKOF2X_PROFILE=B -> spicekof2x_B.ini / spicekof2x_B.log */
    { typedef DWORD (WINAPI *GE_t)(const char *, char *, DWORD); GE_t ge = (GE_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetEnvironmentVariableA"); char pr[16];
      DWORD k = ge ? ge("SPICEKOF2X_PROFILE", pr, sizeof pr) : 0; int ok = k > 0 && k < 9;
      for (DWORD j = 0; ok && j < k; j++) { char c = pr[j] | 32; if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) ok = 0; }
      if (ok) { wsprintfA(logpath, "%sspicekof2x_%s.log", p, pr); wsprintfA(inipath, "%sspicekof2x_%s.ini", p, pr); profileOn = 1; } }
    char m[32];
    GetPrivateProfileStringA("Display", "Mode", "window", m, sizeof m, inipath);
    cfgBorderless = (m[0] | 32) == 'b';                  /* "borderless" */
    cfgWindowed = (m[0] | 32) != 'o';                    /* "original" = untouched fullscreen */
    cfgW = GetPrivateProfileIntA("Display", "Width", 1280, inipath);
    cfgH = GetPrivateProfileIntA("Display", "Height", 720, inipath);
    cfgMonitor = GetPrivateProfileIntA("Display", "Monitor", 1, inipath) - 1;
    cfgKeepAspect = GetPrivateProfileIntA("Display", "KeepAspect", 1, inipath);
    cfgVsync = GetPrivateProfileIntA("Display", "VSync", 1, inipath);
    cfgSharpen = GetPrivateProfileIntA("Display", "Sharpen", 0, inipath);
    cfgFps = GetPrivateProfileIntA("Display", "ShowFPS", 0, inipath) != 0;
    cfgFpsLimit = GetPrivateProfileIntA("Display", "FpsLimit", 60, inipath); if (cfgFpsLimit < 0 || cfgFpsLimit > 1000) cfgFpsLimit = 60;
    cfgInDelay = (int)GetPrivateProfileIntA("Game", "InputDelay", -1, inipath); if (cfgInDelay > 1) cfgInDelay = 1;
    cfgProbe = GetPrivateProfileIntA("Debug", "RollbackProbe", 0, inipath);
    cfgRbTypes = GetPrivateProfileIntA("Debug", "RollbackTypes", 1023, inipath);
    cfgRbStress = GetPrivateProfileIntA("Debug", "RollbackStress", 0, inipath);
    cfgRbSync = GetPrivateProfileIntA("Debug", "RollbackSyncTest", 0, inipath);
    cfgRbGgpo = GetPrivateProfileIntA("Debug", "RollbackGGPO", 0, inipath);
    cfgRbGgCheck = GetPrivateProfileIntA("Debug", "RollbackGGPOCheck", 7, inipath);
    { char nm[16]; GetPrivateProfileStringA("Netplay", "Mode", "off", nm, sizeof nm, inipath);
      cfgNet = (nm[0] == 'h' || nm[0] == 'H') ? 1 : (nm[0] == 'j' || nm[0] == 'J') ? 2 : 0;
      if (nm[0] == 't' || nm[0] == 'T') { cfgNet = 1; cfgNetEcho = 1; }
      GetPrivateProfileStringA("Netplay", "Peer", "", cfgNetPeer, sizeof cfgNetPeer, inipath);
      { char raw[40]; GetPrivateProfileStringA("Netplay", "Name", "", raw, sizeof raw, inipath); np_name_clean(cfgNetName, raw); }
      { char m[40]; GetPrivateProfileStringA("Netplay", "Secret", "", m, sizeof m, inipath); int nd = 0;   /* v1.0.3: the join code's 128-bit secret, 32 hex digits */
        memset(cfgNetKey, 0, 16); cfgNetSecret = 0;
        for (int i = 0; m[i] && nd < 32; i++) { char c = m[i] | 32; unsigned d; if (c >= '0' && c <= '9') d = (unsigned)(c - '0'); else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10); else continue; cfgNetKey[nd / 2] |= (unsigned char)(nd & 1 ? d : d << 4); nd++; }
        if (nd != 32) memset(cfgNetKey, 0, 16);
        for (int i = 0; i < 16; i++) cfgNetSecret |= cfgNetKey[i]; }
      cfgNetPort = GetPrivateProfileIntA("Netplay", "Port", 7000, inipath);
      cfgNetLocal = GetPrivateProfileIntA("Netplay", "LocalPort", cfgNetPort, inipath); if (cfgNetLocal < 1 || cfgNetLocal > 65534) cfgNetLocal = cfgNetPort;
#ifdef SPK_TEST
      { char m[20]; GetPrivateProfileStringA("Debug", "NetScriptStart", "0", m, sizeof m, inipath); DWORD v = 0; for (int i = 0; m[i]; i++) { char c = m[i] | 32; if (c >= '0' && c <= '9') v = v * 16 + (DWORD)(c - '0'); else if (c >= 'a' && c <= 'f') v = v * 16 + (DWORD)(c - 'a' + 10); } cfgNetScriptStart = v; }
#endif
      cfgNetDelay = GetPrivateProfileIntA("Netplay", "Delay", 3, inipath); if (cfgNetDelay < 1) cfgNetDelay = 1; if (cfgNetDelay > 30) cfgNetDelay = 30;
      cfgNetHud = GetPrivateProfileIntA("Netplay", "ShowStats", 1, inipath) != 0;
      { char sp[8]; GetPrivateProfileStringA("Netplay", "StatsPosition", "bottom", sp, sizeof sp, inipath); cfgNetHudTop = sp[0] == 't' || sp[0] == 'T'; }   /* the ping / delay / rollback / sync line at the bottom of an online match */
      cfgNetRb = GetPrivateProfileIntA("Netplay", "Rollback", 0, inipath) != 0; if (cfgNetEcho) cfgNetRb = 0;
      cfgNetAuto = GetPrivateProfileIntA("Netplay", "AutoDelay", 0, inipath) != 0;
      cfgNetAdapt = GetPrivateProfileIntA("Netplay", "AutoDelayAdapt", 0, inipath) != 0;
      { int i = 0; for (; inipath[i] && i < 299; i++) inipathG[i] = inipath[i]; inipathG[i] = 0; }
#ifdef SPK_TEST
      cfgNetLoadLag = (int)GetPrivateProfileIntA("Debug", "NetLoadLagMs", 0, inipath);
      cfgNetPingStep = (int)GetPrivateProfileIntA("Debug", "NetPingStep", 0, inipath); if (cfgNetPingStep < 0 || cfgNetPingStep > 900) cfgNetPingStep = 0;   /* test build: the pretend ping rises by this much after 1800 replies (about half a minute) */
      cfgNetPingStepAt = (int)GetPrivateProfileIntA("Debug", "NetPingStepAt", 1800, inipath); if (cfgNetPingStepAt < 0) cfgNetPingStepAt = 1800;
      cfgNetHitchMs = (int)GetPrivateProfileIntA("Debug", "NetHitchMs", 0, inipath); if (cfgNetHitchMs < 0 || cfgNetHitchMs > 2000) cfgNetHitchMs = 0;
      npFixTs = GetPrivateProfileIntA("Debug", "NetOldTimeSync", 0, inipath) == 0;
      cfgNetPingAdd = (int)GetPrivateProfileIntA("Debug", "NetPingAdd", 0, inipath); if (cfgNetPingAdd < 0 || cfgNetPingAdd > 900) cfgNetPingAdd = 0;   /* test build: pretend the ping is this much higher (for the automatic delay) */
      cfgNetSkew = (int)GetPrivateProfileIntA("Debug", "NetMenuSkew", 0, inipath); cfgNetNoMenuBar = (int)GetPrivateProfileIntA("Debug", "NetNoMenuBarrier", 0, inipath);
      cfgNetFuzz = (int)GetPrivateProfileIntA("Debug", "NetFuzz", 0, inipath); cfgNetLoss = (int)GetPrivateProfileIntA("Debug", "NetLossPct", 0, inipath); if (cfgNetLoss < 0 || cfgNetLoss > 90) cfgNetLoss = 0; cfgNetScript = GetPrivateProfileIntA("Debug", "NetScript", 0, inipath); cfgNetNoMute = GetPrivateProfileIntA("Debug", "NetNoMute", 0, inipath) != 0; cfgNetNoSilent = GetPrivateProfileIntA("Debug", "NetNoSilent", 0, inipath) != 0; cfgNetLat = GetPrivateProfileIntA("Debug", "NetLatencyMs", 0, inipath); cfgNetTrace = GetPrivateProfileIntA("Debug", "NetTrace", 0, inipath) != 0; cfgNetTraceBadOnly = GetPrivateProfileIntA("Debug", "NetTrace", 0, inipath) == 2; cfgNetHpLo = GetPrivateProfileIntA("Debug", "NetHpLog", 0, inipath); cfgNetDump = GetPrivateProfileIntA("Debug", "NetDump", 0, inipath);
#endif
#ifdef SPK_TEST
      { char m[20]; GetPrivateProfileStringA("Debug", "NetScriptMask", "0", m, sizeof m, inipath); DWORD v = 0; for (int i = 0; m[i]; i++) { char c = m[i] | 32; if (c >= '0' && c <= '9') v = v * 16 + (DWORD)(c - '0'); else if (c >= 'a' && c <= 'f') v = v * 16 + (DWORD)(c - 'a' + 10); } cfgNetScriptMask = v; }
#endif
      if (cfgNet) { WritePrivateProfileStringA("Status", "Cancel", "0", inipath); WritePrivateProfileStringA("Status", "Net", "starting", inipath); } else WritePrivateProfileStringA("Status", "Net", "offline", inipath);
      cfgNetRbDelay = GetPrivateProfileIntA("Netplay", "RollbackDelay", 2, inipath); if (cfgNetRbDelay < 0) cfgNetRbDelay = 0; if (cfgNetRbDelay > 8) cfgNetRbDelay = 8;
      GetPrivateProfileStringA("Game", "Stage", "", cfgStage, sizeof cfgStage, inipath); stageIdx = GetPrivateProfileIntA("Game", "StageFirst", 0, inipath);
#ifdef SPK_TEST
      spk_ggpo_fuzz = cfgNetFuzz; spk_ggpo_fuzz_keep = (int)GetPrivateProfileIntA("Debug", "NetFuzzKeep", 0, inipath); spk_ggpo_loss = cfgNetLoss; spk_ggpo_attack = (int)GetPrivateProfileIntA("Debug", "NetAttack", 0, inipath);
#else
      /* release build: the network test switches do nothing (scripted inputs, damaged-packet sender, simulated lag and loss, forced stages, traces) */
      cfgNetFuzz = 0; cfgNetLoss = 0; cfgNetScript = 0; cfgNetLat = 0; cfgNetTrace = 0; cfgNetTraceBadOnly = 0; cfgNetHpLo = 0; cfgNetDump = 0; cfgNetScriptMask = 0; cfgNetScriptStart = 0; cfgStage[0] = 0;
      /* [Netplay] LocalPort stays usable: it is an ordinary setting (which UDP port this PC listens on), and it is what lets
       * two copies of the release build be checked against each other on one PC */
#endif
      if (cfgStage[0]) np_hook_stage();   /* Stage=log only reports what the game picks */
      if (cfgNet) { cfgProbe = 2; cfgRbGgpo = 0; cfgRbSync = 0; cfgRbStress = 0; if (!cfgNetEcho) { np_hook_seed(0); np_hook_menu(); } { int lm = GetPrivateProfileIntA("Debug", "NetLua", cfgNetRb ? 2 : 0, inipath); /* v55: with rollback on, the script memory undo is on unless NetLua=0 says otherwise */ if (lm) { if (lm >= 2) la_init(); luaHooked = np_hook_lua(); } } } }
    if (cfgSharpen < 0) cfgSharpen = 0; if (cfgSharpen > 100) cfgSharpen = 100;
    cfgRW = GetPrivateProfileIntA("Render", "Width", 1280, inipath);
    cfgRH = GetPrivateProfileIntA("Render", "Height", 720, inipath);
    cfgHiMode = (cfgRW != 1280 || cfgRH != 720) ? GetPrivateProfileIntA("Render", "HiRes", 0, inipath) : 0;
    cfgHudFilter = (int)GetPrivateProfileIntA("Render", "HudFilter", 1, inipath);
    cfgHiRes = cfgHiMode == 1;   /* 1 = enlarge buffers in d3d9, 2 = tell the game its screen is Width x Height */
    cfgVerbose = GetPrivateProfileIntA("Debug", "Verbose", 0, inipath);
    GetPrivateProfileStringA("Display", "Scaling", "sharp", m, sizeof m, inipath);
    cfgScale = (m[0] | 32) == 'o' ? 0 : (m[0] | 32) == 's' && (m[1] | 32) == 'm' ? 2 : 1;
    if (cfgW < 320) cfgW = 1280;
    if (cfgH < 240) cfgH = 720;
}

static void setup(void) {
    if (real) return;
    init_paths();
    char p[300];
    GetSystemDirectoryA(p, 260);
    char d[300]; wsprintfA(d, "%s\\d3d9.dll", p);
    real = LoadLibraryA(d);
    char b[400]; wsprintfA(b, "real d3d9 = %s (%p)  mode=%s size=%dx%d monitor=%d keep16:9=%d render=%dx%d",
                           d, real, !cfgWindowed ? "original" : cfgBorderless ? "borderless" : "window",
                           cfgW, cfgH, cfgMonitor + 1, cfgKeepAspect, cfgRW, cfgRH);
    lgraw(b);
}

#define VT(o, i) ((*(void ***)(o))[i])
static void patch(void **vt, int idx, void *fn, void **orig) {
    DWORD old;
    if (*orig) return;
    *orig = vt[idx];
    VirtualProtect(&vt[idx], 4, 0x40, &old);
    vt[idx] = fn;
    VirtualProtect(&vt[idx], 4, old, &old);
}

static void logpp(const char *tag, D3DPP *pp) {
    char b[400];
    wsprintfA(b, "%s: %ux%u fmt=%u count=%u ms=%u swap=%u hwnd=%p windowed=%d depth=%d/%u flags=%x refresh=%u interval=%x",
              tag, pp->BackBufferWidth, pp->BackBufferHeight, pp->BackBufferFormat, pp->BackBufferCount,
              pp->MultiSampleType, pp->SwapEffect, pp->hDeviceWindow, pp->Windowed,
              pp->EnableAutoDepthStencil, pp->AutoDepthStencilFormat, pp->Flags,
              pp->FullScreen_RefreshRateInHz, pp->PresentationInterval);
    lg(b);
}

/* monitors: index 0 = main monitor, then the others in Windows' order */
static RECT monFull[8], monWork[8];
static int nMon;
static BOOL WINAPI mon_cb(void *hm, void *dc, RECT *r, LPARAM_ l) {
    DWORD mi[10]; mi[0] = 40; /* MONITORINFO: cbSize, rcMonitor, rcWork, dwFlags */
    if (nMon >= 8 || !GetMonitorInfoA(hm, mi)) return 1;
    RECT f = {(LONG)mi[1], (LONG)mi[2], (LONG)mi[3], (LONG)mi[4]}, w = {(LONG)mi[5], (LONG)mi[6], (LONG)mi[7], (LONG)mi[8]};
    if (mi[9] & 1) {           /* primary: put first */
        for (int i = nMon; i > 0; i--) { monFull[i] = monFull[i - 1]; monWork[i] = monWork[i - 1]; }
        monFull[0] = f; monWork[0] = w;
    } else { monFull[nMon] = f; monWork[nMon] = w; }
    nMon++;
    return 1;
}
static void get_monitor(RECT *full, RECT *work) {
    nMon = 0;
    EnumDisplayMonitors(0, 0, mon_cb, 0);
    int i = (cfgMonitor >= 0 && cfgMonitor < nMon) ? cfgMonitor : 0;
    if (!nMon) { RECT r = {0, 0, GetSystemMetrics(0), GetSystemMetrics(1)}; *full = *work = r; return; }
    *full = monFull[i]; *work = monWork[i];
}

static HWND fixedWnd;
static void make_windowed(D3DPP *pp, HWND focus) {
    if (!cfgWindowed) return;
    HWND w = pp->hDeviceWindow ? pp->hDeviceWindow : focus;
    pp->Windowed = 1;
    pp->FullScreen_RefreshRateInHz = 0;
    if (cfgVsync) pp->PresentationInterval = 1;
    pp->BackBufferWidth = cfgRW;
    pp->BackBufferHeight = cfgRH;
    if (pp->BackBufferFormat == 0) pp->BackBufferFormat = 22; /* X8R8G8B8 */
    if (!w || !IsWindow(w)) return;
    fixedWnd = w;
    RECT mf, mw; get_monitor(&mf, &mw);
    DWORD style;
    int x, y, ww, wh;
    if (cfgBorderless) {
        style = 0x80000000u | 0x10000000u;                 /* WS_POPUP | WS_VISIBLE, covers the monitor */
        x = mf.left; y = mf.top; ww = mf.right - mf.left; wh = mf.bottom - mf.top;
    } else {
        style = 0x00CA0000u | 0x10000000u;                 /* title bar, close, minimize */
        int cw = cfgW, ch = cfgH;
        int aw = mw.right - mw.left, ah = mw.bottom - mw.top;
        RECT fr = {0, 0, 100, 100}; AdjustWindowRectEx(&fr, style, 0, 0);
        int bw = (fr.right - fr.left) - 100, bh = (fr.bottom - fr.top) - 100;
        if (cw + bw > aw || ch + bh > ah) {                /* too big for this monitor: shrink, keep shape */
            int mx = aw - bw, my = ah - bh;
            if (mx * ch < my * cw) { ch = mx * ch / cw; cw = mx; } else { cw = my * cw / ch; ch = my; }
        }
        ww = cw + bw; wh = ch + bh;
        x = mw.left + (aw - ww) / 2; y = mw.top + (ah - wh) / 2;
    }
    SetWindowLongA(w, -16, (LONG)style);
    SetWindowLongA(w, -20, 0);
    SetWindowPos(w, (HWND)-2, x, y, ww, wh, 0x0020 | 0x0040);
    ShowWindow(w, 1);
    SetWindowTextA(w, "spicekof2x - KOF XIII Climax");
}

/* ---------- diagnostics (v3) ---------- */
static unsigned long nClear, nDraw, nDrawUP, nScene, nSetRT, nStretchFail, lastClearColor, nTexFail, nTexOk;
static unsigned long nXOk, nXFail;
typedef HRESULT(WINAPI *Clear_t)(void *, DWORD, const void *, DWORD, DWORD, DWORD, DWORD);
typedef HRESULT(WINAPI *Begin_t)(void *);
typedef HRESULT(WINAPI *DP_t)(void *, DWORD, DWORD, DWORD);
typedef HRESULT(WINAPI *DIP_t)(void *, DWORD, LONG, DWORD, DWORD, DWORD, DWORD);
typedef HRESULT(WINAPI *DPUP_t)(void *, DWORD, DWORD, const void *, DWORD);
typedef HRESULT(WINAPI *DIPUP_t)(void *, DWORD, DWORD, DWORD, DWORD, const void *, DWORD, const void *, DWORD);
typedef HRESULT(WINAPI *SR_t)(void *, void *, const void *, void *, const void *, DWORD);
typedef HRESULT(WINAPI *SRT_t)(void *, DWORD, void *);
typedef HRESULT(WINAPI *CT_t)(void *, UINT, UINT, UINT, DWORD, DWORD, DWORD, void **, HANDLE *);
static Clear_t oClear; static Begin_t oBegin; static DP_t oDP; static DIP_t oDIP;
static DPUP_t oDPUP; static DIPUP_t oDIPUP; static SR_t oSR; static SRT_t oSRT; static CT_t oCT;

/* v63: with HiRes=2 the game's Flash HUD layers are still authored for 1280x720 and get stretched to the render size. The game
 * samples their bitmaps without filtering, which at 1.5x doubles every other pixel (jagged names and bars). While such a
 * layer is being drawn, sampler 0 is switched to linear filtering for the draw and put back afterwards. [Render] HudFilter=0 turns it off. */
typedef HRESULT (WINAPI *SSMP_t)(void *, DWORD, DWORD, DWORD);
static SSMP_t oSSS; static DWORD ssMag = 2, ssMin = 2; static int vpFlashFwd; static unsigned nHudFix;
static HRESULT WINAPI hSSS(void *d, DWORD smp, DWORD type, DWORD v) { if (smp == 0) { if (type == 5) ssMag = v; else if (type == 6) ssMin = v; } return oSSS(d, smp, type, v); }
/* v64: HudFilter=2 also filters the stage and effects (everything drawn unfiltered into the enlarged screen) - except draws
 * with a second texture bound: the fighters are palette images (index texture + palette), and blending palette indices
 * gives wrong colours. */
typedef HRESULT (WINAPI *STX_t)(void *, DWORD, void *);
static STX_t oSTX; static void *ssTex1; static unsigned nWorldFix; static int curRTscaledFwd(void);
static HRESULT WINAPI hSTX(void *d, DWORD st, void *t) { if (st == 1) ssTex1 = t; return oSTX(d, st, t); }
#define HUD_PRE(d)  int hudFx = cfgHudFilter && oSSS && (ssMag == 1 || ssMin == 1) && (vpFlashFwd || (cfgHudFilter >= 2 && oSTX && !ssTex1 && curRTscaledFwd())); if (hudFx) { oSSS(d, 0, 5, 2); oSSS(d, 0, 6, 2); if (!nHudFix++) lgraw("hires: HUD layer was drawn unfiltered - now filtered (HudFilter=1)"); }
#define HUD_POST(d) if (hudFx) { oSSS(d, 0, 5, ssMag); oSSS(d, 0, 6, ssMin); }
static HRESULT WINAPI hClear(void *d, DWORD n, const void *r, DWORD f, DWORD c, DWORD z, DWORD st) {
    nClear++; if (f & 1) lastClearColor = c; return oClear(d, n, r, f, c, z, st); }
static HRESULT WINAPI hBegin(void *d) { nScene++; return oBegin(d); }
static HRESULT WINAPI hDP(void *d, DWORD t, DWORD s0, DWORD c) { nDraw++; HUD_PRE(d) HRESULT hr = oDP(d, t, s0, c); HUD_POST(d) return hr; }
static HRESULT WINAPI hDIP(void *d, DWORD t, LONG b, DWORD m, DWORD n, DWORD s0, DWORD c) {
    nDraw++; HUD_PRE(d) HRESULT hr = oDIP(d, t, b, m, n, s0, c); HUD_POST(d) return hr; }
static HRESULT WINAPI hDPUP(void *d, DWORD t, DWORD c, const void *p, DWORD st) { nDrawUP++; HUD_PRE(d) HRESULT hr = oDPUP(d, t, c, p, st); HUD_POST(d) return hr; }
static HRESULT WINAPI hDIPUP(void *d, DWORD t, DWORD m, DWORD n, DWORD c, const void *i, DWORD f, const void *v, DWORD st) {
    nDrawUP++; HUD_PRE(d) HRESULT hr = oDIPUP(d, t, m, n, c, i, f, v, st); HUD_POST(d) return hr; }
static HRESULT WINAPI hSR(void *d, void *a, const void *b, void *c, const void *e, DWORD f) {
    HRESULT hr = oSR(d, a, b, c, e, f);
    if (hr < 0 && nStretchFail++ < 10) { char x[64]; wsprintfA(x, "StretchRect -> %08x", hr); lg(x); }
    return hr; }
static HRESULT WINAPI hSRT(void *d, DWORD i, void *s0) { nSetRT++; return oSRT(d, i, s0); }
static HRESULT WINAPI hCT(void *d, UINT w, UINT h, UINT l, DWORD u, DWORD f, DWORD p, void **t, HANDLE *sh) {
    HRESULT hr = oCT(d, w, h, l, u, f, p, t, sh);
    if (hr < 0) { if (nTexFail++ < 20) { char x[128]; wsprintfA(x, "CreateTexture %ux%u fmt=%u usage=%x pool=%u -> %08x", w, h, f, u, p, hr); lg(x); } }
    else nTexOk++;
    return hr; }

typedef HRESULT(WINAPI *DXT_t)(void *, const void *, UINT, UINT, UINT, UINT, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, void *, void *, void **);
static DXT_t oDXT;
static HRESULT WINAPI hDXT(void *dev, const void *src, UINT size, UINT w, UINT h, UINT mips, DWORD usage, DWORD fmt,
                           DWORD pool, DWORD filt, DWORD mfilt, DWORD key, void *info, void *pal, void **tex) {
    HRESULT hr = oDXT(dev, src, size, w, h, mips, usage, fmt, pool, filt, mfilt, key, info, pal, tex);
    if (hr < 0) nXFail++; else nXOk++;
    if ((hr < 0 && nXFail <= 25) || nXOk + nXFail <= 5) {
        const unsigned char *b = (const unsigned char *)src;
        char x[200];
        wsprintfA(x, "D3DXCreateTextureFromFileInMemoryEx size=%u first bytes=%02x %02x %02x %02x -> %08x",
                  size, size > 0 ? b[0] : 0, size > 1 ? b[1] : 0, size > 2 ? b[2] : 0, size > 3 ? b[3] : 0, hr);
        lg(x);
    }
    return hr; }

static int ieq(const char *a, const char *b) {
    for (;; a++, b++) { char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0; if (!x) return 1; } }
static int seq(const char *a, const char *b) { for (; *a == *b; a++, b++) if (!*a) return 1; return 0; }

static void hook_d3dx_iat(void) {
    unsigned char *base = (unsigned char *)GetModuleHandleA(0);
    if (!base) return;
    unsigned char *nt = base + *(LONG *)(base + 0x3c);
    DWORD irva = *(DWORD *)(nt + 0x18 + 0x68);
    if (!irva) return;
    DWORD *desc = (DWORD *)(base + irva);
    for (; desc[3]; desc += 5) {
        if (!ieq((char *)(base + desc[3]), "d3dx9_37.dll")) continue;
        DWORD *oft = (DWORD *)(base + (desc[0] ? desc[0] : desc[4]));
        void **ft = (void **)(base + desc[4]);
        for (int i = 0; oft[i]; i++) {
            if (oft[i] & 0x80000000u) continue;
            if (seq((char *)(base + oft[i] + 2), "D3DXCreateTextureFromFileInMemoryEx")) {
                DWORD old;
                oDXT = (DXT_t)ft[i];
                VirtualProtect(&ft[i], 4, 0x40, &old); ft[i] = (void *)hDXT; VirtualProtect(&ft[i], 4, old, &old);
                lg("hooked D3DXCreateTextureFromFileInMemoryEx");
            }
        }
    }
}



/* ---------- v5: in-process replacement for cryptserver.exe ----------
 * Protocol (from cryptserver.exe + game.exe):
 *   game -> FF FD len32 PUBLICKEYBLOB      (game's exchange key; no reply)
 *   game -> FF FE len32 SIMPLEBLOB         (file key, encrypted to the arcade key)
 *   reply <- len32 SIMPLEBLOB              (same key, re-encrypted to the game's key; len 0 = error)
 */
static unsigned char inbuf[65536], outbuf[65536];
static DWORD inlen, outpos, outlen;
static DWORD cprov, cpriv, cgame;
static int crypto_ready;
static unsigned long nFE, nFEok;

static void crypt_init(void) {
    if (crypto_ready) return;
    crypto_ready = -1;
    static const char *paths[] = {"TypeXmulti\\txac\\303002.key", "303002.key"};
    static unsigned char key[4096]; DWORD klen = 0;
    char dir[300], p[400], b[300];
    int i, slash = 0; DWORD n = GetModuleFileNameA(0, dir, 260);
    for (i = 0; i < (int)n; i++) if (dir[i] == '\\') slash = i;
    dir[slash + 1] = 0;
    for (i = 0; i < 2 && !klen; i++) {
        wsprintfA(p, "%s%s", dir, paths[i]);
        HANDLE h = CreateFileA(p, 0x80000000, 1, 0, 3, 0, 0);
        if (h == (HANDLE)-1) continue;
        ReadFile(h, key, sizeof key, &klen, 0);
        CloseHandle(h);
        wsprintfA(b, "crypt: key %s (%u bytes)", p, klen); lg(b);
    }
    if (!klen) { lgraw("crypt: key file not found"); return; }
    static const char *prov = "Microsoft Base Cryptographic Provider v1.0";
    BOOL ok = CryptAcquireContextA(&cprov, 0, prov, 1, 0xF0000000u /*VERIFYCONTEXT*/);
    wsprintfA(b, "crypt: acquire temp context -> %d err=%x", ok, ok ? 0 : GetLastError()); lg(b);
    if (ok && !CryptImportKey(cprov, key, klen, 0, 0, &cpriv)) {
        wsprintfA(b, "crypt: import arcade key (temp) failed err=%x", GetLastError()); lgraw(b);
        ok = 0;
    }
    if (!ok) {
        ok = CryptAcquireContextA(&cprov, "KOF13FixCrypt", prov, 1, 0) ||
             CryptAcquireContextA(&cprov, "KOF13FixCrypt", prov, 1, 8);
        wsprintfA(b, "crypt: acquire KOF13FixCrypt -> %d err=%x", ok, ok ? 0 : GetLastError()); lg(b);
        if (ok && !CryptImportKey(cprov, key, klen, 0, 0, &cpriv)) {
            wsprintfA(b, "crypt: import arcade key failed err=%x", GetLastError()); lgraw(b);
            return;
        }
    }
    if (!ok) return;
    lgraw("crypt: arcade key loaded, built-in crypt server ready");
    crypto_ready = 1;
}

static void out_put(const void *p, DWORD n) {
    if (outpos == outlen) outpos = outlen = 0;
    if (outlen + n > sizeof outbuf) return;
    const unsigned char *s = (const unsigned char *)p;
    for (DWORD i = 0; i < n; i++) outbuf[outlen + i] = s[i];
    outlen += n;
}

static void handle_msg(unsigned char type, const unsigned char *d, DWORD len) {
    char b[200];
    if (type == 0xFD) {
        if (cgame) { CryptDestroyKey(cgame); cgame = 0; }
        BOOL ok = crypto_ready == 1 && CryptImportKey(cprov, d, len, 0, 0, &cgame);
        wsprintfA(b, "crypt: game public key (%u bytes) -> %d err=%x", len, ok, ok ? 0 : GetLastError()); lg(b);
        return;
    }
    /* 0xFE: re-wrap a file key */
    nFE++;
    DWORD sess = 0, n = 0, zero = 0;
    unsigned char blob[1024];
    BOOL ok = crypto_ready == 1 && cgame &&
              CryptImportKey(cprov, d, len, cpriv, 1 /*CRYPT_EXPORTABLE*/, &sess);
    DWORD err = ok ? 0 : GetLastError();
    if (ok) {
        /* protocol 2: reply = RSA_encrypt(game public key, PLAINTEXTKEYBLOB of the file key) */
        n = sizeof blob;
        ok = CryptExportKey(sess, 0, 8 /*PLAINTEXTKEYBLOB*/, 0, blob, &n);
        if (!ok) err = 0x10000000 | GetLastError();
        if (ok) {
            ok = CryptEncrypt(cgame, 0, 1, 0, blob, &n, sizeof blob);
            if (!ok) err = 0x20000000 | GetLastError();
        }
        CryptDestroyKey(sess);
    }
    if (ok) { nFEok++; out_put(&n, 4); out_put(blob, n); }
    else out_put(&zero, 4);
    if (!ok || nFE <= 3 || nFE % 100 == 0) {
        wsprintfA(b, "crypt: file key #%lu (%u bytes) -> %s err=%x (ok %lu/%lu)", nFE, len, ok ? "ok" : "FAILED", err, nFEok, nFE);
        if (!ok) lgraw(b); else lg(b);
    }
}

static void pipe_write(const unsigned char *p, DWORD n) {
    if (inlen + n > sizeof inbuf) { lg("crypt: input overflow, resetting"); inlen = 0; }
    for (DWORD i = 0; i < n; i++) inbuf[inlen + i] = p[i];
    inlen += n;
    for (;;) {
        DWORD s = 0;
        while (s < inlen && inbuf[s] != 0xFF) s++;          /* sync to message start */
        if (s) { for (DWORD i = s; i < inlen; i++) inbuf[i - s] = inbuf[i]; inlen -= s; }
        if (inlen < 6) return;
        if (inbuf[1] != 0xFD && inbuf[1] != 0xFE) { inbuf[0] = 0; continue; }
        DWORD len = inbuf[2] | (inbuf[3] << 8) | (inbuf[4] << 16) | ((DWORD)inbuf[5] << 24);
        if (len > sizeof inbuf - 6) { lg("crypt: bad length"); inlen = 0; return; }
        if (inlen < 6 + len) return;
        handle_msg(inbuf[1], inbuf + 6, len);
        DWORD used = 6 + len;
        for (DWORD i = used; i < inlen; i++) inbuf[i - used] = inbuf[i];
        inlen -= used;
    }
}

static DWORD pipe_read(unsigned char *p, DWORD n) {
    DWORD avail = outlen - outpos, k = n < avail ? n : avail;
    for (DWORD i = 0; i < k; i++) p[i] = outbuf[outpos + i];
    outpos += k;
    return k;
}


/* ---------- v12: HiRes - let the game draw its own 1280x720 render targets at Render Width x Height ---------- */
typedef struct { DWORD X, Y, Width, Height; float MinZ, MaxZ; } VP9;
typedef struct { DWORD Format, Type, Usage, Pool, MS, MSQ, Width, Height; } SD9;
typedef HRESULT(WINAPI *CRT_t)(void *, UINT, UINT, DWORD, DWORD, DWORD, BOOL, void **, HANDLE *);
typedef HRESULT(WINAPI *CDS_t)(void *, UINT, UINT, DWORD, DWORD, DWORD, BOOL, void **, HANDLE *);
typedef HRESULT(WINAPI *SVP_t)(void *, const VP9 *);
typedef HRESULT(WINAPI *SSR_t)(void *, const RECT *);
typedef HRESULT(WINAPI *SFVF_t)(void *, DWORD);
typedef HRESULT(WINAPI *SGD_t)(void *, SD9 *);
static CRT_t oCRT; static CDS_t oCDS; static SVP_t oSVP; static SSR_t oSSR; static SFVF_t oSFVF;
static int nHiLog, curRTscaled, nRhw, vpFlash; static int curRTscaledFwd(void) { return curRTscaled; }
static DWORD curFVF;
static int curPosT = -1;
/* a 16:9 size no bigger than 1280x720 is one of the game's screen-sized buffers (full, half, quarter...) */
static int hi_fits(UINT w, UINT h) { return cfgHiRes && w && h && w <= 1280 && h <= 720 && w * 720 == h * 1280; }
static UINT hi_w(UINT w) { return (w * (UINT)cfgRW + 640) / 1280; }
static UINT hi_h(UINT h) { return (h * (UINT)cfgRH + 360) / 720; }
static void hi_log(const char *what, UINT w, UINT h, UINT nw, UINT nh, DWORD fmt, HRESULT hr) {
    if (nHiLog++ > 80) return;
    char b[160]; wsprintfA(b, "hires: %s %ux%u fmt=%u -> %ux%u (%08x)", what, w, h, fmt, nw, nh, hr); lgraw(b); }
static int surf_scaled(void *surf) {   /* is this surface one we enlarged (or the back buffer)? */
    if (!surf) return 0;
    SD9 d; if (((SGD_t)VT(surf, 12))(surf, &d) < 0) return 0;
    if (d.Width == (DWORD)cfgRW && d.Height == (DWORD)cfgRH) return 1;
    return d.Width * 720 == d.Height * 1280 && d.Width > 0 && (d.Width * 1280) % (DWORD)cfgRW == 0 && d.Width * 1280 / (DWORD)cfgRW <= 1280;
}
static HRESULT WINAPI hCT2(void *d, UINT w, UINT h, UINT l, DWORD u, DWORD f, DWORD p, void **t, HANDLE *sh) {
    if ((u & 3) && hi_fits(w, h)) {   /* RENDERTARGET or DEPTHSTENCIL usage */
        UINT nw = hi_w(w), nh = hi_h(h);
        HRESULT hr = hCT(d, nw, nh, l, u, f, p, t, sh);
        hi_log("texture", w, h, nw, nh, f, hr);
        if (hr >= 0) return hr;
    } else if ((u & 3) && cfgHiMode) hi_log("texture (kept)", w, h, w, h, f, 0);
    return hCT(d, w, h, l, u, f, p, t, sh);
}
static HRESULT WINAPI hCRT(void *d, UINT w, UINT h, DWORD f, DWORD ms, DWORD q, BOOL lk, void **s0, HANDLE *sh) {
    if (hi_fits(w, h)) { UINT nw = hi_w(w), nh = hi_h(h); HRESULT hr = oCRT(d, nw, nh, f, ms, q, lk, s0, sh);
        hi_log("rendertarget", w, h, nw, nh, f, hr); if (hr >= 0) return hr; }
    return oCRT(d, w, h, f, ms, q, lk, s0, sh);
}
static HRESULT WINAPI hCDS(void *d, UINT w, UINT h, DWORD f, DWORD ms, DWORD q, BOOL disc, void **s0, HANDLE *sh) {
    if (hi_fits(w, h)) { UINT nw = hi_w(w), nh = hi_h(h); HRESULT hr = oCDS(d, nw, nh, f, ms, q, disc, s0, sh);
        hi_log("depth", w, h, nw, nh, f, hr); if (hr >= 0) return hr; }
    else if (cfgHiMode) hi_log("depth (kept)", w, h, w, h, f, 0);
    return oCDS(d, w, h, f, ms, q, disc, s0, sh);
}
static HRESULT WINAPI hSRT2(void *d, DWORD i, void *s0) {
    HRESULT hr = hSRT(d, i, s0);
    if (cfgHiRes && i == 0 && hr >= 0) curRTscaled = surf_scaled(s0);
    if (cfgHiMode >= 2 && i == 0 && hr >= 0) { SD9 sd; curRTscaled = s0 && ((SGD_t)VT(s0, 12))(s0, &sd) >= 0 && sd.Width == (DWORD)cfgRW && sd.Height == (DWORD)cfgRH; vpFlash = 0; vpFlashFwd = 0; }
    return hr;
}

static HRESULT WINAPI hSVP(void *d, const VP9 *v) {
    vpFlash = 0; vpFlashFwd = 0;
    if (cfgHiMode == 3 && v) { static int nv; static DWORD lw, lh;
        if ((v->Width != lw || v->Height != lh) && nv++ < 20) { char b[96]; wsprintfA(b, "hires: d3d viewport %u,%u %ux%u (rt full=%d)", v->X, v->Y, v->Width, v->Height, curRTscaled); lgraw(b); lw = v->Width; lh = v->Height; } }
    /* mode 2: the game itself draws at full size; only its Flash HUD layers still ask for a 1280x720 viewport */
    if (cfgHiMode == 2 && curRTscaled && v && v->X == 0 && v->Y == 0 && v->Width == 1280 && v->Height == 720) {
        VP9 n = *v; n.Width = cfgRW; n.Height = cfgRH; vpFlash = 1; vpFlashFwd = 1;
        static int nl; if (nl++ < 3) lgraw("hires: stretching a 1280x720 Flash layer to full screen");
        return oSVP(d, &n);
    }
    if (cfgHiRes && curRTscaled && v && v->X + v->Width <= 1280 && v->Y + v->Height <= 720) {
        VP9 n = *v;
        n.X = hi_w(v->X); n.Y = hi_h(v->Y); n.Width = hi_w(v->X + v->Width) - n.X; n.Height = hi_h(v->Y + v->Height) - n.Y;
        return oSVP(d, &n);
    }
    return oSVP(d, v);
}
static HRESULT WINAPI hSSR(void *d, const RECT *r) {
    if (cfgHiMode == 2 && vpFlash && r && r->right <= 1280 && r->bottom <= 720) {
        RECT n = { (LONG)hi_w(r->left), (LONG)hi_h(r->top), (LONG)hi_w(r->right), (LONG)hi_h(r->bottom) };
        return oSSR(d, &n);
    }
    if (cfgHiRes && curRTscaled && r && r->right <= 1280 && r->bottom <= 720) {
        RECT n = { (LONG)hi_w(r->left), (LONG)hi_h(r->top), (LONG)hi_w(r->right), (LONG)hi_h(r->bottom) };
        return oSSR(d, &n);
    }
    return oSSR(d, r);
}
static HRESULT WINAPI hSFVF(void *d, DWORD f) { curFVF = f; curPosT = -1; return oSFVF(d, f); }
static RECT *hi_rect(const RECT *r, void *surf, RECT *tmp) {
    if (!r || !surf_scaled(surf) || r->right > 1280 || r->bottom > 720) return (RECT *)r;
    tmp->left = hi_w(r->left); tmp->top = hi_h(r->top); tmp->right = hi_w(r->right); tmp->bottom = hi_h(r->bottom);
    return tmp;
}
static HRESULT WINAPI hSR2(void *d, void *a, const void *b, void *c, const void *e, DWORD f) {
    if (cfgHiRes) { RECT t1, t2; b = hi_rect((const RECT *)b, a, &t1); e = hi_rect((const RECT *)e, c, &t2); }
    return hSR(d, a, b, c, e, f);
}

/* pre-transformed (screen-pixel) geometry: the game positions some HUD/overlay quads in 1280x720 pixels */
typedef struct { WORD Stream, Offset; unsigned char Type, Method, Usage, UsageIndex; } VE9;
typedef HRESULT(WINAPI *CVD_t)(void *, const VE9 *, void **);
typedef HRESULT(WINAPI *SVD_t)(void *, void *);
typedef HRESULT(WINAPI *GSS_t)(void *, UINT, void **, UINT *, UINT *);
typedef HRESULT(WINAPI *SSS_t)(void *, UINT, void *, UINT, UINT);
typedef HRESULT(WINAPI *GI_t)(void *, void **);
typedef HRESULT(WINAPI *SI_t)(void *, void *);
typedef HRESULT(WINAPI *Lock_t)(void *, UINT, UINT, void **, DWORD);
typedef HRESULT(WINAPI *Unl_t)(void *);
typedef DWORD(WINAPI *Rel_t)(void *);
typedef struct { DWORD Format, Type, Usage, Pool; UINT Size; } IBD9;
typedef HRESULT(WINAPI *IBGD_t)(void *, IBD9 *);
static CVD_t oCVD; static SVD_t oSVD;
static void *ptDecl[128]; static int ptOff[128], nPt;

static unsigned char vtmp[262144];
static unsigned short itmp[32768];
static UINT prim_verts(DWORD t, UINT n) { return t == 1 ? n : t == 2 ? 2 * n : t == 3 ? n + 1 : t == 4 ? 3 * n : n + 2; }
static void scale_verts(unsigned char *v, UINT n, UINT stride, int off) {
    float sx = (float)cfgRW / 1280.0f, sy = (float)cfgRH / 720.0f;
    for (UINT i = 0; i < n; i++) { float *p = (float *)(v + i * stride + off); p[0] = (p[0] + 0.5f) * sx - 0.5f; p[1] = (p[1] + 0.5f) * sy - 0.5f; }
}
static int nPtLog;
static void pt_log(const char *how, UINT n) {
    if (nPtLog++ > 12) return;
    char b[96]; wsprintfA(b, "hires: rescaled screen-pixel draw (%s, %u verts)", how, n); lgraw(b); }
static HRESULT WINAPI hCVD(void *d, const VE9 *e, void **out) {
    HRESULT hr = oCVD(d, e, out);
    if (hr >= 0 && out && *out && e && nPt < 128)
        for (const VE9 *x = e; x->Stream != 0xFF; x++)
            if (x->Usage == 9 && x->Stream == 0) { ptDecl[nPt] = *out; ptOff[nPt++] = x->Offset; break; }
    return hr;
}
static HRESULT WINAPI hSVD(void *d, void *decl) {
    curPosT = -1; curFVF = 0;
    for (int i = 0; i < nPt; i++) if (ptDecl[i] == decl) { curPosT = ptOff[i]; break; }
    return oSVD(d, decl);
}
static int pt_active(void) { return cfgHiRes && curRTscaled && (curPosT >= 0 || (curFVF & 0xE) == 4); }
static int pt_off(void) { return curPosT >= 0 ? curPosT : 0; }

static HRESULT WINAPI hDPUP2(void *d, DWORD t, DWORD c, const void *p, DWORD st) {
    if (pt_active() && p) {
        UINT n = prim_verts(t, c);
        if (n * st <= sizeof vtmp) { memcpy(vtmp, p, n * st); scale_verts(vtmp, n, st, pt_off()); pt_log("UP", n); return hDPUP(d, t, c, vtmp, st); }
    }
    return hDPUP(d, t, c, p, st);
}
static HRESULT WINAPI hDIPUP2(void *d, DWORD t, DWORD mn, DWORD nv, DWORD c, const void *ix, DWORD f, const void *v, DWORD st) {
    if (pt_active() && v && (mn + nv) * st <= sizeof vtmp) {
        memcpy(vtmp, v, (mn + nv) * st); scale_verts(vtmp + mn * st, nv, st, pt_off()); pt_log("indexed UP", nv);
        return hDIPUP(d, t, mn, nv, c, ix, f, vtmp, st);
    }
    return hDIPUP(d, t, mn, nv, c, ix, f, v, st);
}
/* buffer draws: read the vertices back, scale them, draw them as a UP draw, then put the buffers back */
static int vb_fetch(void *d, UINT first, UINT n, void **vb, UINT *off, UINT *st) {
    *vb = 0;
    if (((GSS_t)VT(d, 101))(d, 0, vb, off, st) < 0 || !*vb || !*st) return 0;
    if (n * *st > sizeof vtmp) return 0;
    void *p;
    if (((Lock_t)VT(*vb, 11))(*vb, *off + first * *st, n * *st, &p, 0x10) < 0) return 0;
    memcpy(vtmp, p, n * *st);
    ((Unl_t)VT(*vb, 12))(*vb);
    scale_verts(vtmp, n, *st, pt_off());
    return 1;
}
static void vb_restore(void *d, void *vb, UINT off, UINT st) {
    ((SSS_t)VT(d, 100))(d, 0, vb, off, st);
    ((Rel_t)VT(vb, 2))(vb);
}
static HRESULT WINAPI hDP2(void *d, DWORD t, DWORD s0, DWORD c) {
    if (pt_active()) {
        UINT n = prim_verts(t, c), off, st; void *vb;
        if (vb_fetch(d, s0, n, &vb, &off, &st)) {
            pt_log("buffer", n);
            HRESULT hr = hDPUP(d, t, c, vtmp, st);
            vb_restore(d, vb, off, st);
            return hr;
        }
        if (vb) ((Rel_t)VT(vb, 2))(vb);
    }
    return hDP(d, t, s0, c);
}
static HRESULT WINAPI hDIP2(void *d, DWORD t, LONG base, DWORD mn, DWORD nv, DWORD si, DWORD c) {
    if (pt_active()) {
        UINT ni = prim_verts(t, c), off, st; void *vb = 0, *ib = 0;
        if (ni <= 32768 && ((GI_t)VT(d, 105))(d, &ib) >= 0 && ib) {
            IBD9 id; void *p;
            if (((IBGD_t)VT(ib, 13))(ib, &id) >= 0) {
                UINT isz = id.Format == 102 ? 4 : 2;
                if (((Lock_t)VT(ib, 11))(ib, si * isz, ni * isz, &p, 0x10) >= 0) {
                    int ok = 1;
                    for (UINT i = 0; i < ni; i++) {
                        UINT x = isz == 4 ? ((DWORD *)p)[i] : ((unsigned short *)p)[i];
                        if (x < mn || x - mn >= nv) { ok = 0; break; }
                        itmp[i] = (unsigned short)(x - mn);
                    }
                    ((Unl_t)VT(ib, 12))(ib);
                    if (ok && vb_fetch(d, (UINT)(base + (LONG)mn), nv, &vb, &off, &st)) {
                        pt_log("indexed buffer", nv);
                        HRESULT hr = hDIPUP(d, t, 0, nv, c, itmp, 101, vtmp, st);
                        vb_restore(d, vb, off, st);
                        ((SI_t)VT(d, 104))(d, ib);
                        ((Rel_t)VT(ib, 2))(ib);
                        return hr;
                    }
                    if (vb) ((Rel_t)VT(vb, 2))(vb);
                }
            }
            ((Rel_t)VT(ib, 2))(ib);
        }
    }
    return hDIP(d, t, base, mn, nv, si, c);
}

/* ---------- v4: file / pipe / crypto tracing ---------- */
static void *iat_hook(const char *dll, const char *fn, void *newfn) {
    unsigned char *base = (unsigned char *)GetModuleHandleA(0);
    unsigned char *nt = base + *(LONG *)(base + 0x3c);
    DWORD irva = *(DWORD *)(nt + 0x18 + 0x68);
    DWORD *desc = (DWORD *)(base + irva);
    for (; desc[3]; desc += 5) {
        if (!ieq((char *)(base + desc[3]), dll)) continue;
        DWORD *oft = (DWORD *)(base + (desc[0] ? desc[0] : desc[4]));
        void **ft = (void **)(base + desc[4]);
        for (int i = 0; oft[i]; i++) {
            if (oft[i] & 0x80000000u) continue;
            if (seq((char *)(base + oft[i] + 2), fn)) {
                DWORD old; void *o = ft[i];
                VirtualProtect(&ft[i], 4, 0x40, &old); ft[i] = newfn; VirtualProtect(&ft[i], 4, old, &old);
                return o;
            }
        }
    }
    char b[128]; wsprintfA(b, "iat: %s!%s not found", dll, fn); lgraw(b);
    return 0;
}
static int nCF;
static HANDLE pipeH = (HANDLE)-1;
typedef HANDLE(WINAPI *CFA_t)(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
typedef HANDLE(WINAPI *CFW_t)(const unsigned short *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
typedef BOOL(WINAPI *RF_t)(HANDLE, void *, DWORD, DWORD *, void *);
typedef BOOL(WINAPI *WF_t)(HANDLE, const void *, DWORD, DWORD *, void *);
typedef UINT(WINAPI *GDT_t)(const char *);
typedef BOOL(WINAPI *CAC_t)(DWORD *, const char *, const char *, DWORD, DWORD);
typedef BOOL(WINAPI *CIK_t)(DWORD, const unsigned char *, DWORD, DWORD, DWORD, DWORD *);
typedef BOOL(WINAPI *CD_t)(DWORD, DWORD, BOOL, DWORD, unsigned char *, DWORD *);
typedef BOOL(WINAPI *CGK_t)(DWORD, DWORD, DWORD, DWORD *);
typedef BOOL(WINAPI *CEK_t)(DWORD, DWORD, DWORD, DWORD, unsigned char *, DWORD *);
static CFA_t oCFA; static CFW_t oCFW; static RF_t oRF; static WF_t oWF; static GDT_t oGDT;
static CAC_t oCAC; static CIK_t oCIK; static CD_t oCD; static CGK_t oCGK; static CEK_t oCEK;
static unsigned long nDecOk, nDecFail, nPipeR, nPipeW;

static void logcf(const char *name, DWORD acc, DWORD disp, HANDLE h, DWORD err) {
    if (nCF++ > 300) return;
    char b[400];
    wsprintfA(b, "CreateFile \"%s\" acc=%x disp=%u -> %p err=%u", name, acc, disp, h, h == (HANDLE)-1 ? err : 0);
    lg(b);
}
static int haspipe(const char *n) { for (; *n; n++) if ((n[0]|32)=='p' && (n[1]|32)=='i' && (n[2]|32)=='p' && (n[3]|32)=='e') return 1; return 0; }
static HANDLE WINAPI hCFA(const char *n, DWORD a, DWORD sh, void *sa, DWORD d, DWORD f, HANDLE t) {
    if (n && ieq(n, "\\\\.\\pipe\\TtxAppCtyptPipe")) {
        crypt_init();
        HANDLE h = oCFA("NUL", 0xC0000000, 3, 0, 3, 0, 0);
        pipeH = h; inlen = outpos = outlen = 0;
        char b[128]; wsprintfA(b, "crypt: game opened the crypt pipe -> using built-in server (handle %p)", h); lgraw(b);
        SetLastError(0); return h;
    }
    HANDLE h = oCFA(n, a, sh, sa, d, f, t); DWORD e = GetLastError();
    if (n) { if (haspipe(n) && h != (HANDLE)-1) pipeH = h; logcf(n, a, d, h, e); }
    SetLastError(e); return h; }
static HANDLE WINAPI hCFW(const unsigned short *n, DWORD a, DWORD sh, void *sa, DWORD d, DWORD f, HANDLE t) {
    HANDLE h = oCFW(n, a, sh, sa, d, f, t); DWORD e = GetLastError();
    if (n) { char c[300]; int i; for (i = 0; n[i] && i < 290; i++) c[i] = n[i] < 128 ? (char)n[i] : '?'; c[i] = 0;
             if (haspipe(c) && h != (HANDLE)-1) pipeH = h; logcf(c, a, d, h, e); }
    SetLastError(e); return h; }
static BOOL WINAPI hRF(HANDLE h, void *buf, DWORD n, DWORD *rd, void *ov) {
    if (h == pipeH && h != (HANDLE)-1) { DWORD k = pipe_read((unsigned char *)buf, n); if (rd) *rd = k; return 1; }
    BOOL r = oRF(h, buf, n, rd, ov); DWORD e = GetLastError();
#ifdef SPK_TEST
    if (cfgNetLoadLag > 0 && n >= 4096) Sleep((DWORD)cfgNetLoadLag);   /* [Debug] NetLoadLagMs: every sizeable file read on this copy takes longer */
#endif
    if (h == pipeH && nPipeR++ < 20) { char b[128]; wsprintfA(b, "pipe ReadFile want=%u got=%u ok=%d err=%u", n, rd ? *rd : 0, r, r ? 0 : e); lg(b); }
    SetLastError(e); return r; }
static BOOL WINAPI hWF(HANDLE h, const void *buf, DWORD n, DWORD *wr, void *ov) {
    if (h == pipeH && h != (HANDLE)-1) { pipe_write((const unsigned char *)buf, n); if (wr) *wr = n; return 1; }
    BOOL r = oWF(h, buf, n, wr, ov); DWORD e = GetLastError();
    if (h == pipeH && nPipeW++ < 20) { char b[128]; wsprintfA(b, "pipe WriteFile len=%u wrote=%u ok=%d err=%u", n, wr ? *wr : 0, r, r ? 0 : e); lg(b); }
    SetLastError(e); return r; }
static UINT WINAPI hGDT(const char *p) {
    UINT r = oGDT(p); static int n; if (n++ < 10) { char b[128]; wsprintfA(b, "GetDriveTypeA(%s) -> %u", p ? p : "(null)", r); lg(b); } return r; }
static BOOL WINAPI hCAC(DWORD *ph, const char *cont, const char *prov, DWORD type, DWORD fl) {
    BOOL r = oCAC(ph, cont, prov, type, fl); DWORD e = GetLastError();
    static int n; if (n++ < 20) { char b[300]; wsprintfA(b, "CryptAcquireContextA(%s, %s, type=%u, flags=%x) -> %d err=%x", cont ? cont : "(null)", prov ? prov : "(null)", type, fl, r, r ? 0 : e); lg(b); }
    SetLastError(e); return r; }
static BOOL WINAPI hCIK(DWORD p, const unsigned char *d, DWORD l, DWORD pub, DWORD fl, DWORD *k) {
    BOOL r = oCIK(p, d, l, pub, fl, k); DWORD e = GetLastError();
    static int n; if (n++ < 20) { char b[160]; wsprintfA(b, "CryptImportKey len=%u blobtype=%u flags=%x -> %d err=%x", l, d ? d[0] : 0, fl, r, r ? 0 : e); lg(b); }
    SetLastError(e); return r; }
static BOOL WINAPI hCD(DWORD k, DWORD hsh, BOOL fin, DWORD fl, unsigned char *d, DWORD *l) {
    DWORD inl = l ? *l : 0;
    BOOL r = oCD(k, hsh, fin, fl, d, l); DWORD e = GetLastError();
    if (r) nDecOk++; else nDecFail++;
#ifdef SPK_TEST
    if (cfgNetLoadLag > 0) Sleep((DWORD)cfgNetLoadLag);   /* [Debug] NetLoadLagMs: this copy loads slowly, like a PC with a slower disk */
#endif
    if ((!r && nDecFail <= 10) || nDecOk + nDecFail <= 3) { char b[160]; wsprintfA(b, "CryptDecrypt len=%u final=%d -> %d err=%x (ok=%lu fail=%lu)", inl, fin, r, r ? 0 : e, nDecOk, nDecFail); lg(b); }
    SetLastError(e); return r; }
static BOOL WINAPI hCGK(DWORD p, DWORD alg, DWORD fl, DWORD *k) {
    BOOL r = oCGK(p, alg, fl, k); DWORD e = GetLastError();
    static int n; if (n++ < 10) { char b[128]; wsprintfA(b, "CryptGenKey alg=%x flags=%x -> %d err=%x", alg, fl, r, r ? 0 : e); lg(b); }
    SetLastError(e); return r; }
static BOOL WINAPI hCEK(DWORD k, DWORD ek, DWORD t, DWORD fl, unsigned char *d, DWORD *l) {
    BOOL r = oCEK(k, ek, t, fl, d, l); DWORD e = GetLastError();
    static int n; if (n++ < 10) { char b[128]; wsprintfA(b, "CryptExportKey type=%u -> %d len=%u err=%x", t, r, l ? *l : 0, r ? 0 : e); lg(b); }
    SetLastError(e); return r; }


static void rb_save(void); static void rb_load(void);
/* ---------- v18: rollback research probe ([Debug] RollbackProbe=1) ----------
 * Logs the game's big allocations and threads, and lets us snapshot / restore / diff the
 * game's memory between frames (F9 save, F10 load, F11 diff, Shift+F12 quit). */

typedef void *(WINAPI *VA_t)(void *, DWORD, DWORD, DWORD);
typedef BOOL(WINAPI *VF_t)(void *, DWORD, DWORD);
typedef HANDLE(WINAPI *HC_t)(DWORD, DWORD, DWORD);
typedef void *(WINAPI *HA_t)(HANDLE, DWORD, DWORD);
typedef BOOL(WINAPI *HF_t)(HANDLE, DWORD, void *);
typedef HANDLE(WINAPI *CTh_t)(void *, DWORD, void *, void *, DWORD, DWORD *);
typedef BOOL(WINAPI *QPC_t)(long long *);
typedef DWORD(WINAPI *GCTI_t)(void);
#define PR_MAXREG 96
static struct { unsigned char *p; DWORD n; DWORD caller; unsigned char *snap; } preg[PR_MAXREG];
static int npreg;
static VA_t oVA; static VF_t oVF; static HC_t oHC; static HA_t oHA; static HF_t oHF; static CTh_t oCTh;
static volatile LONG prAllocs, prFrees, prBytes;
static volatile int prReq;          /* 1 save, 2 load, 3 diff (handled on the render thread) */
static int prHaveSnap;
static QPC_t pQPC; static GCTI_t pGCTI;
static long long pr_now(void) { long long t = 0; if (pQPC) pQPC(&t); return t; }
static void *WINAPI hVA(void *a, DWORD n, DWORD type, DWORD prot) {
    void *p = oVA(a, n, type, prot);
    DWORD caller = (DWORD)__builtin_return_address(0);
    char b[160]; wsprintfA(b, "probe: VirtualAlloc(%08x, %u KB, type %x, prot %x) -> %08x  from %08x", (DWORD)a, n / 1024, type, prot, (DWORD)p, caller); lgraw(b);
    if (p && (type & 0x1000) && n >= 65536 && (prot == 4 || prot == 0x40) && npreg < PR_MAXREG) {
        int dup = 0; for (int i = 0; i < npreg; i++) if (preg[i].p == p) dup = 1;
        if (!dup) { preg[npreg].p = (unsigned char *)p; preg[npreg].n = n; preg[npreg].caller = caller; preg[npreg].snap = 0; npreg++; }
    }
    return p;
}
static BOOL WINAPI hVF(void *a, DWORD n, DWORD type) {
    char b[128]; wsprintfA(b, "probe: VirtualFree(%08x, %u, %x) from %08x", (DWORD)a, n, type, (DWORD)__builtin_return_address(0)); lgraw(b);
    if (type & 0x8000) for (int i = 0; i < npreg; i++) if (preg[i].p == a) preg[i].n = 0;
    return oVF(a, n, type);
}
static HANDLE WINAPI hHC(DWORD o, DWORD i, DWORD m) {
    HANDLE h = oHC(o, i, m);
    char b[128]; wsprintfA(b, "probe: HeapCreate(%x, %u KB, %u KB) -> %08x from %08x", o, i / 1024, m / 1024, (DWORD)h, (DWORD)__builtin_return_address(0)); lgraw(b);
    return h;
}
static void *WINAPI hHA(HANDLE h, DWORD f, DWORD n) { prAllocs++; prBytes += n; return oHA(h, f, n); }
static void rb_on_free(void *p); static int rbOn; static unsigned rbFrame;
static BOOL WINAPI hHF(HANDLE h, DWORD f, void *p) { prFrees++; if (rbOn) rb_on_free(p); return oHF(h, f, p); }
static HANDLE WINAPI hCTh(void *sa, DWORD st, void *fn, void *arg, DWORD fl, DWORD *id) {
    DWORD tid = 0; HANDLE h = oCTh(sa, st, fn, arg, fl, &tid); if (id) *id = tid;
    char b[128]; wsprintfA(b, "probe: CreateThread start %08x arg %08x -> tid %u  from %08x", (DWORD)fn, (DWORD)arg, tid, (DWORD)__builtin_return_address(0)); lgraw(b);
    return h;
}
static void probe_hooks(void) {
    HMODULE k = GetModuleHandleA("kernel32.dll");
    pQPC = (QPC_t)GetProcAddress(k, "QueryPerformanceCounter");
    pGCTI = (GCTI_t)GetProcAddress(k, "GetCurrentThreadId");
    oVA = (VA_t)iat_hook("kernel32.dll", "VirtualAlloc", (void *)hVA);
    oVF = (VF_t)iat_hook("kernel32.dll", "VirtualFree", (void *)hVF);
    oHC = (HC_t)iat_hook("kernel32.dll", "HeapCreate", (void *)hHC);
    oHA = (HA_t)iat_hook("kernel32.dll", "HeapAlloc", (void *)hHA);
    oHF = (HF_t)iat_hook("kernel32.dll", "HeapFree", (void *)hHF);
    oCTh = (CTh_t)iat_hook("kernel32.dll", "CreateThread", (void *)hCTh);
    char b[96]; wsprintfA(b, "probe: on (loader thread %u)", pGCTI ? pGCTI() : 0); lgraw(b);
}
/* the game's own static memory: .data + bss of game.exe */
static void pr_static(unsigned char **p, DWORD *n) {
    unsigned char *base = (unsigned char *)GetModuleHandleA(0);
    unsigned char *nt = base + *(LONG *)(base + 0x3c);
    int ns = *(WORD *)(nt + 6); unsigned char *sh = nt + 0x18 + *(WORD *)(nt + 0x14);
    *p = 0; *n = 0;
    for (int i = 0; i < ns; i++, sh += 40)
        if (sh[0] == '.' && sh[1] == 'd' && sh[2] == 'a' && sh[3] == 't' && sh[4] == 'a') { *p = base + *(DWORD *)(sh + 12); *n = *(DWORD *)(sh + 8); }
}
static unsigned char *prStaticSnap; static unsigned char *prStaticP; static DWORD prStaticN;
static void rb_watch_tick(void); static int rbUpdHooked; static volatile int rbReq;
static void probe_frame(void) {
    if (cfgProbe == 2 && !rbUpdHooked) rb_watch_tick();
    static int logged; if (!logged) { logged = 1; char b[64]; wsprintfA(b, "probe: render thread %u", pGCTI ? pGCTI() : 0); lgraw(b); }
    static DWORD lastStat; DWORD now = GetTickCount();
    if (now - lastStat > 5000) { lastStat = now; char b[128]; wsprintfA(b, "probe: heap last 5s: %d allocs, %d frees, %d KB", prAllocs, prFrees, prBytes / 1024); lgraw(b); prAllocs = prFrees = prBytes = 0; }
    int req = prReq; if (!req) return; prReq = 0;
    if (!prStaticP) pr_static(&prStaticP, &prStaticN);
    long long t0 = pr_now(), f = 0;
    { typedef BOOL(WINAPI *QPF_t)(long long *); QPF_t q = (QPF_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "QueryPerformanceFrequency"); if (q) q(&f); }
    char b[200];
    if (cfgProbe == 2 && (req == 1 || req == 2 || req == 3)) { if (rbUpdHooked) { rbReq = req; return; } if (req == 1) rb_save(); else if (req == 2) rb_load(); return; }
    if (req == 1) {
        DWORD total = 0;
        if (!prStaticSnap) prStaticSnap = (unsigned char *)oVA(0, prStaticN, 0x3000, 4);
        if (prStaticSnap) { memcpy(prStaticSnap, prStaticP, prStaticN); total += prStaticN; }
        for (int i = 0; i < npreg; i++) if (preg[i].n) {
            if (!preg[i].snap) preg[i].snap = (unsigned char *)oVA(0, preg[i].n, 0x3000, 4);
            if (preg[i].snap) { memcpy(preg[i].snap, preg[i].p, preg[i].n); total += preg[i].n; }
        }
        prHaveSnap = 1;
        DWORD tpu = (DWORD)f / 1000000u; DWORD us = tpu ? (DWORD)(pr_now() - t0) / tpu : 0;
        wsprintfA(b, "probe: SAVE  %u KB in %u us (static %u KB + %d regions)", total / 1024, (DWORD)us, prStaticN / 1024, npreg); lgraw(b);
    } else if (req == 2 && prHaveSnap) {
        if (prStaticSnap) memcpy(prStaticP, prStaticSnap, prStaticN);
        for (int i = 0; i < npreg; i++) if (preg[i].n && preg[i].snap) memcpy(preg[i].p, preg[i].snap, preg[i].n);
        DWORD tpu = (DWORD)f / 1000000u; DWORD us = tpu ? (DWORD)(pr_now() - t0) / tpu : 0;
        wsprintfA(b, "probe: LOAD  done in %u us", (DWORD)us); lgraw(b);
    } else if (req == 3 && prHaveSnap) {
        /* which 4 KB pages changed since the snapshot, per region */
        DWORD ch = 0, pages = prStaticN / 4096, firstCh = 0xFFFFFFFF, lastCh = 0;
        for (DWORD pg = 0; pg < pages; pg++) {
            const DWORD *a = (const DWORD *)(prStaticP + pg * 4096), *c = (const DWORD *)(prStaticSnap + pg * 4096);
            for (int w = 0; w < 1024; w++) if (a[w] != c[w]) { ch++; if (firstCh == 0xFFFFFFFF) firstCh = pg; lastCh = pg; break; }
        }
        wsprintfA(b, "probe: DIFF static: %u of %u pages changed (%08x..%08x)", ch, pages, (DWORD)prStaticP + firstCh * 4096, (DWORD)prStaticP + lastCh * 4096 + 4095); lgraw(b);
        /* changed-page map of the static block, 64 KB per character, so we can see the hot areas */
        { static char map[1100]; int m = 0; DWORD blocks = (prStaticN + 65535) / 65536;
          for (DWORD bl = 0; bl < blocks && m < 1090; bl++) {
              int c2 = 0;
              for (DWORD pg = bl * 16; pg < bl * 16 + 16 && pg < pages; pg++) {
                  const DWORD *a = (const DWORD *)(prStaticP + pg * 4096), *c = (const DWORD *)(prStaticSnap + pg * 4096);
                  for (int w = 0; w < 1024; w++) if (a[w] != c[w]) { c2++; break; }
              }
              map[m++] = c2 == 0 ? '.' : c2 < 4 ? 'o' : c2 < 12 ? 'O' : '#';
              if (bl % 64 == 63) map[m++] = '|';
          }
          map[m] = 0; lgraw("probe: static map (64KB/char, |=4MB):"); lgraw(map); }
        for (int i = 0; i < npreg; i++) if (preg[i].n && preg[i].snap) {
            DWORD c3 = 0, pg2 = preg[i].n / 4096;
            for (DWORD pg = 0; pg < pg2; pg++) {
                const DWORD *a = (const DWORD *)(preg[i].p + pg * 4096), *c = (const DWORD *)(preg[i].snap + pg * 4096);
                for (int w = 0; w < 1024; w++) if (a[w] != c[w]) { c3++; break; }
            }
            wsprintfA(b, "probe: DIFF region %08x (%u KB, from %08x): %u of %u pages changed", (DWORD)preg[i].p, preg[i].n / 1024, preg[i].caller, c3, pg2); lgraw(b);
        }
    }
}


/* ---------- v19: rollback save-state v0 - track every AnimObj, save/load its plain-data fields ----------
 * Climax AnimObj: sizeof 0x220, ctor 0x71a090, dtor body 0x715180 (both start with a 10-byte prologue). */
#define RB_MAXOBJ 1024
/* tracked classes: 0 AnimObj (0x220), 1 PlayerController (0x2b8), 2 CollisionReactorProxy (0xac) */
#define RB_NT 10
typedef struct { unsigned int a, b; } RbR;
static const RbR rbR0[] = {{0x08c, 0x11c}, {0x120, 0x1a0}, {0x1a4, 0x1a8}, {0x1e4, 0x220}, {0, 0}};
static const RbR rbR1[] = {{0x038, 0x048}, {0x050, 0x164}, {0x180, 0x188}, {0x1a0, 0x1a8}, {0x1c4, 0x1d2}, {0x1d3, 0x1d5}, {0x1d6, 0x1d8}, {0x1f8, 0x208}, {0x268, 0x284}, {0, 0}};
static const RbR rbR2[] = {{0x008, 0x054}, {0x078, 0x0ac}, {0, 0}};
/* type 3: the game's own globals, as offsets from the image base 0x400000 */
static const RbR rbR3[] = {{0x243b73c, 0x243b740} /* collision freshness clock */,
                            {0x243b850, 0x243b9f8} /* v54: the camera singleton 0x283b840 from +0x10 (two vector pairs, position at +0x40, matrices, flags up to its guard word): the screen-edge clamp 0x7299b0 reads its position, so a camera left where a predicted frame put it moved a fighter by a different amount */,
                            {0x243e20c, 0x243e218} /* v52: PlayerControllerManager 0x283e1fc +0x10..0x1c. +0x19 is the 'no more damage' flag: a fighter's update sets it the frame it sees its life below 0 (0x6e03ab), the damage routine 0x6e1510 skips everything while it is set (0x6e17e4), a script binding clears it at round end (0x70e453). Not restored, a KO seen in a predicted frame made the replayed lethal hit do nothing */,
                            {0x243db64, 0x243deb4} /* v45: the whole BattleProfile singleton (0x283db60, up to the next static at 0x283deb4) except its vtable: besides round timer and flags (+0x2d0..0x2f0) it holds the round state machine - with only the timer part restored, a rollback across the moment a round was decided left the flags and the state machine disagreeing */,
                            {0x041f63c, 0x041f64c} /* GamePause 0x81f634 +0x8..0x18: pause/step/weak-pause flags, weak-pause frame count */,
                            {0x041f27c, 0x041f2cc} /* the game's own random generators at 0x81f27c and 0x81f2a4 (state + index) */,
                            /* v59: the third generator (0x814434) is no longer rolled back: its only users (0x5bee0c, 0x5beeb0) make unique names for engine objects, about every 696 frames and not in step with the simulation */
                            {0, 0}};
/* type 4: a PlayerController's command history (PC+0x4c -> 0x4008 bytes: refcount, 16 KB ring, ring head) */
static const RbR rbR4[] = {{0x004, 0x4008}, {0, 0}};
/* type 5: a PlayerController's Input (PC+0x28): +0x10 buttons, +0x14 previous buttons, +0x18 connected */
static const RbR rbR5[] = {{0x010, 0x019}, {0, 0}};
/* type 6: the main thread's CRT per-thread data (_getptd 0x5298db): +0x14 = rand() state, used by the game's Lua math.random */
static const RbR rbR6[] = {{0x014, 0x018}, {0, 0}};
/* types 7-9: an AnimObj's hook (AnimObj+0x54), found by vtable: AvatarHook 0x7c88f4 (counters +0x14..0x48, refresh-collision flag +0xcc),
 * MissileHook 0x7c89e4 (+0x14..0x34) and its MissileController 0x7c89bc (hook+0x10: +0x14..0x20, +0x3c..0x48) */
static const RbR rbR7[] = {{0x014, 0x048}, {0x0cc, 0x0cd}, {0, 0}};
static const RbR rbR8[] = {{0x014, 0x034}, {0, 0}};
static const RbR rbR9[] = {{0x014, 0x020}, {0x03c, 0x048}, {0, 0}};
static const RbR *const rbRanges[RB_NT] = {rbR0, rbR1, rbR2, rbR3, rbR4, rbR5, rbR6, rbR7, rbR8, rbR9};
static const char *const rbName[RB_NT] = {"AnimObj", "PlayerController", "CollisionProxy", "Globals", "OpHistory", "Input", "RandState", "AvatarHook", "MissileHook", "MissileCtl"};
static unsigned char *rb_derived(unsigned char *o, int t, int pass, int *dt) {
    if (t == 1) { *dt = pass == 1 ? 4 : 5; return *(unsigned char **)(o + (pass == 1 ? 0x4c : 0x28)); }
    if (t == 0) {
        unsigned char *h = *(unsigned char **)(o + 0x54); if (!h) return 0;
        DWORD vt = *(DWORD *)h;
        if (pass == 1) { if (vt == 0x7c88f4) { *dt = 7; return h; } if (vt == 0x7c89e4) { *dt = 8; return h; } return 0; }
        if (vt == 0x7c89e4) { unsigned char *c = *(unsigned char **)(h + 0x10); if (c && *(DWORD *)c == 0x7c89bc) { *dt = 9; return c; } }
    }
    return 0;
}
static unsigned char *rbObj[RB_MAXOBJ]; static unsigned char rbTyp[RB_MAXOBJ]; static unsigned rbObjGen[RB_MAXOBJ], rbGenCtr; static int rbNObj;
static volatile LONG rbLock;
static void rb_lock(void) { while (__sync_lock_test_and_set(&rbLock, 1)) Sleep(0); }
static void rb_unlock(void) { __sync_lock_release(&rbLock); }
static void rb_add(unsigned char *o, int t) {
    rb_lock();
    for (int i = 0; i < rbNObj; i++) if (rbObj[i] == o) { rbTyp[i] = (unsigned char)t; rbObjGen[i] = ++rbGenCtr; rb_unlock(); return; }
    if (rbNObj < RB_MAXOBJ) { rbObj[rbNObj] = o; rbTyp[rbNObj] = (unsigned char)t; rbObjGen[rbNObj] = ++rbGenCtr; rbNObj++; }
    rb_unlock();
}
typedef struct RbObjSnap_ RbObjSnap; static RbObjSnap *rbSnap; static int rbSnapN; static int rbDeadSnap;
static void rb_snap_kill(unsigned char *o);
static int rbDelLog; void rb_park_forget_ext(unsigned char *o);
static void rb_del(unsigned char *o) {
    int t = -1;
    rb_lock();
    for (int i = 0; i < rbNObj; i++) if (rbObj[i] == o) { t = rbTyp[i]; rbObj[i] = rbObj[--rbNObj]; rbTyp[i] = rbTyp[rbNObj]; rbObjGen[i] = rbObjGen[rbNObj]; rb_snap_kill(o); break; }
    rb_unlock();
    if (t == 0) rb_park_forget_ext(o);
    if (t == 1 && rbDelLog < 10) { rbDelLog++; DWORD *fp = (DWORD *)__builtin_frame_address(0); char b[160]; int k = wsprintfA(b, "rollback: PlayerController %08x removed, callers", (DWORD)o);
        for (int i = 0; i < 6 && fp; i++) { k += wsprintfA(b + k, " %06x", fp[1]); DWORD *nx = (DWORD *)fp[0]; if (nx <= fp) break; fp = nx; } lgraw(b); }
}
void __cdecl rb_on_ctor(unsigned char *o) { rb_add(o, 0); }
static unsigned rbFrameG; static int rbDtorLog;
void __cdecl rb_on_dtor(unsigned char *o) {
    rb_del(o);
    if (rbDtorLog < 12 && rbFrameG > 3000) { rbDtorLog++; DWORD *fp = (DWORD *)__builtin_frame_address(0); char b[200]; int k = wsprintfA(b, "rollback: f%u AnimObj %08x dtor, chain", rbFrameG, (DWORD)o);
        for (int i = 0; i < 8 && fp; i++) { k += wsprintfA(b + k, " %06x", fp[1]); DWORD *nx = (DWORD *)fp[0]; if (nx <= fp) break; fp = nx; } lgraw(b); }
}
void __cdecl rb_on_ctor1(unsigned char *o) { rb_add(o, 1); }
void __cdecl rb_on_ctor2(unsigned char *o) { rb_add(o, 2); }
static void rb_on_free(void *p) { if (p && rbNObj) rb_del((unsigned char *)p); }
#define RB_STUB(name, fn, seh, cont) \
    ".globl _" name "\n_" name ":\n pushal\n pushl %ecx\n calll _" fn "\n addl $4, %esp\n popal\n" \
    " pushl %ebp\n movl %esp, %ebp\n pushl $-1\n pushl $" seh "\n movl $" cont ", %eax\n jmp *%eax\n"
__asm__(RB_STUB("rb_ctor_stub", "rb_on_ctor", "0x73ae8c", "0x71a09a")
        RB_STUB("rb_dtor_stub", "rb_on_dtor", "0x73434e", "0x71518a")
        RB_STUB("rb_pc_stub", "rb_on_ctor1", "0x739f1d", "0x6df77a")
        RB_STUB("rb_cp_stub", "rb_on_ctor2", "0x72ffbd", "0x685cea"));
extern void rb_ctor_stub(void); extern void rb_dtor_stub(void); extern void rb_pc_stub(void); extern void rb_cp_stub(void);
/* the game's pool free (0x5510d0: mov ecx,[0x807bdc]; mov eax,[ecx]; mov eax,[eax+0x18]; jmp eax) */
void __cdecl rb_on_pool_free(void *p) { if (p && rbNObj) rb_del((unsigned char *)p); }
__asm__(".globl _rb_free_stub\n_rb_free_stub:\n pushl 4(%esp)\n calll _rb_on_pool_free\n addl $4, %esp\n"
        " movl 0x807bdc, %ecx\n movl (%ecx), %eax\n movl 0x18(%eax), %eax\n jmp *%eax\n");
extern void rb_free_stub(void);
static int rb_hook_free(void) {
    unsigned char *p = (unsigned char *)GetModuleHandleA(0) + (0x5510d0 - 0x400000);
    static const unsigned char e[11] = {0x8b, 0x0d, 0xdc, 0x7b, 0x80, 0x00, 0x8b, 0x01, 0x8b, 0x40, 0x18};
    for (int i = 0; i < 11; i++) if (p[i] != e[i]) return 0;
    DWORD old; VirtualProtect(p, 6, 0x40, &old);
    p[0] = 0xE9; *(LONG *)(p + 1) = (LONG)((unsigned char *)rb_free_stub - (p + 5)); p[5] = 0x90;
    VirtualProtect(p, 6, old, &old);
    return 1;
}
static int rb_detour(DWORD va, DWORD seh, void *stub) {
    unsigned char *p = (unsigned char *)GetModuleHandleA(0) + (va - 0x400000);
    unsigned char e[10] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68};
    *(DWORD *)(e + 6) = seh;
    for (int i = 0; i < 10; i++) if (p[i] != e[i]) return 0;
    DWORD old; VirtualProtect(p, 10, 0x40, &old);
    p[0] = 0xE9; *(LONG *)(p + 1) = (LONG)((unsigned char *)stub - (p + 5));
    for (int i = 5; i < 10; i++) p[i] = 0x90;
    VirtualProtect(p, 10, old, &old);
    return 1;
}
typedef struct { DWORD code, flags; void *rec, *addr; DWORD n; DWORD info[15]; } RbExcRec;
static LONG WINAPI rb_veh(void **ep) {
    RbExcRec *r = (RbExcRec *)ep[0]; unsigned char *ctx = (unsigned char *)ep[1];
    static int n;
    if (r->code != 0xC0000005 && r->code != 0xC000001D && r->code != 0xC0000094) return 0;
    if (n++ > 8) return 0;
    DWORD eip = *(DWORD *)(ctx + 0xb8), esp = *(DWORD *)(ctx + 0xc4);
    char t[200]; wsprintfA(t, "rollback: f%u EXCEPTION %08x at eip %08x (%s %08x) esp %08x eax %08x ecx %08x", rbFrame, r->code, eip,
        r->n >= 2 ? (r->info[0] ? "write" : "read") : "-", r->n >= 2 ? (DWORD)r->info[1] : 0, esp, *(DWORD *)(ctx + 0xb0), *(DWORD *)(ctx + 0xac));
    lgraw(t);
    DWORD *sp = (DWORD *)esp; int k = wsprintfA(t, "rollback:   stack");
    for (int i = 0; i < 24 && k < 180; i++) { DWORD v = sp[i]; if (v >= 0x401000 && v < 0x7c0000) k += wsprintfA(t + k, " %06x", v); }
    lgraw(t);
    DWORD *fp = (DWORD *)*(DWORD *)(ctx + 0xb4); k = wsprintfA(t, "rollback:   ebp chain");
    for (int i = 0; i < 16 && (DWORD)fp > 0x10000 && (DWORD)fp >= esp && k < 180; i++) { k += wsprintfA(t + k, " %06x", fp[1]); DWORD *nx = (DWORD *)fp[0]; if (nx <= fp) break; fp = nx; }
    lgraw(t);
    return 0;
}
static int rb_hook_update(void); static int rb_hook_free(void); static int rb_hook_input(void); static int rb_hook_frame(void); static int rb_hook_kill(void); static int rb_hook_sound(void);
static void rb_install(void) {
    { typedef void *(WINAPI *AVEH_t)(DWORD, void *); AVEH_t f = (AVEH_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "AddVectoredExceptionHandler"); if (f) f(1, (void *)rb_veh); }
    int a = rb_detour(0x71A090, 0x73ae8c, (void *)rb_ctor_stub), b = rb_detour(0x715180, 0x73434e, (void *)rb_dtor_stub);
    int c = rb_detour(0x6DF770, 0x739f1d, (void *)rb_pc_stub), d = rb_detour(0x685CE0, 0x72ffbd, (void *)rb_cp_stub);
    rbOn = 1;
    rb_add((unsigned char *)GetModuleHandleA(0), 3);
    { int u = rb_hook_update(), f = rb_hook_free(), in = rb_hook_input(), fr = rb_hook_frame(), kl = rb_hook_kill(); { int so = rb_hook_sound(); lgraw(so ? "rollback: sound hook on" : "rollback: sound hook FAILED"); } char t2[200]; wsprintfA(t2, "rollback: logic hook %s, frame hook %s, pool-free hook %s, input hook %s, kill hook %s", u ? "on" : "FAILED", fr ? "on" : "FAILED", f ? "on" : "FAILED", in ? "on" : "FAILED", kl ? "on" : "FAILED"); lgraw(t2); }
    char t[128]; wsprintfA(t, "rollback: tracking %s (AnimObj ctor %d dtor %d, PlayerController %d, CollisionProxy %d)", a && b && c && d ? "on" : "PARTLY FAILED", a, b, c, d); lgraw(t);
}
#define RB_ARENA (1u << 20)
#define RB_MAXSNAP 3072
struct RbObjSnap_ { unsigned char *obj; int typ; unsigned char *data; unsigned char *parent; unsigned gen; };
/* a snapshot buffer: RB_MAXOBJ entries followed by a 2 MB data arena */
static RbObjSnap *rb_newbuf(void) { return (RbObjSnap *)oVA(0, sizeof(RbObjSnap) * RB_MAXSNAP + RB_ARENA, 0x3000, 4); }
static int rbHave;
static void rb_snap_kill(unsigned char *o) { for (int j = 0; j < rbSnapN; j++) if (rbSnap[j].obj == o || rbSnap[j].parent == o) { rbSnap[j].obj = 0; rbDeadSnap++; } }

/* watch: the 4 objects that moved most on LOAD, logged at +1/+10/+60 frames */
static unsigned char *rbW[4]; static float rbWD[4], rbWX[4], rbWB[4]; static int rbWT[4]; static int rbWF = -1;
static const int rbPosOff[RB_NT] = {0x120, 0xf4, 0x8c, 0, 0, 0x10, 0x14, 0x14, 0x14, 0x14};
static int fi(float f) { return (int)(f * 10.0f); }
static void rb_watch_log(const char *tag) {
    char t[400]; int k = wsprintfA(t, "rollback: f%u %s", rbFrame, tag);
    for (int w = 0; w < 4; w++) if (rbW[w]) {
        int live = 0; for (int i = 0; i < rbNObj; i++) if (rbObj[i] == rbW[w]) { live = 1; break; }
        if (live) k += wsprintfA(t + k, " [%s %08x x=%d (was %d, saved %d)]", rbName[rbWT[w]], (DWORD)rbW[w], fi(*(float *)(rbW[w] + rbPosOff[rbWT[w]])), fi(rbWB[w]), fi(rbWX[w]));
        else k += wsprintfA(t + k, " [%08x gone]", (DWORD)rbW[w]);
    }
    lgraw(t);
}
static int rbQuiet; static unsigned rbStressLoads;
static void rb_save(void); static void rb_load(void);
static void rb_watch_tick(void) {
    rbFrame++;
    if (cfgRbStress > 0) {
        int pcs = 0; rb_lock(); for (int i = 0; i < rbNObj; i++) pcs += rbTyp[i] == 1; rb_unlock();
        unsigned ph = rbFrame % (unsigned)(2 * cfgRbStress);
        if (pcs >= 2) {
            rbQuiet = (rbStressLoads % 100) != 0;
            if (ph == 0) rb_save();
            else if (ph == (unsigned)cfgRbStress && rbHave) { rb_load(); rbStressLoads++; }
            rbQuiet = 0;
        } else rbHave = 0;
        return;
    }
    if (rbWF < 0) return;
    rbWF++;
    if (rbWF == 1) rb_watch_log("+1f ");
    else if (rbWF == 10) rb_watch_log("+10f");
    else if (rbWF == 60) { rb_watch_log("+60f"); rbWF = -1; }
}
/* ---------- v22: deferred deaths ("parking") + zombie removal ----------
 * AnimObjList::AdvanceAnimation (0x71aef0) deletes an object when AnimObj::AdvanceAnimation says it died.
 * In a fight we put it to sleep instead (0x713920 SetSleeping): it stays in its list, so a rollback revives it
 * just by restoring its state. It is really deleted once its death is older than RB_PARK_W frames. */
#define RB_PARK_MAX 512
#define RB_PARK_W 16
static unsigned char *rbPark[RB_PARK_MAX]; static unsigned rbParkF[RB_PARK_MAX]; static DWORD rbParkV[RB_PARK_MAX]; static int rbParkN; static unsigned rbParkLost;
static unsigned rbParked, rbReaped, rbRevived, rbZombies;
static int rbParkOn;
typedef void (__attribute__((thiscall)) *RbSetSleep_t)(void *, int);
typedef void (__attribute__((thiscall)) *RbDel_t)(void *, int);
static void rb_real_delete(unsigned char *o) { RbDel_t del = *(RbDel_t *)*(void **)o; del(o, 1); }
static unsigned rb_cur_frame(void);
static unsigned rb_park_clock(void);   /* v59 */
void __cdecl rb_on_kill(unsigned char *o) {
    if (rbParkOn) for (int i = 0; i < rbParkN; i++) if (rbPark[i] == o) { o[0x215] &= (unsigned char)~0x10; return; }
    if (rbParkOn && rbParkN < RB_PARK_MAX) {
        ((RbSetSleep_t)0x713920)(o, 1);
        o[0x215] &= (unsigned char)~0x10;   /* FixAutoKill is checked before Sleeping: clear it so it does not die (and spawn its death effect) every frame */
        rbPark[rbParkN] = o; rbParkF[rbParkN] = rb_park_clock(); rbParkV[rbParkN] = *(DWORD *)o; rbParkN++; rbParked++;
        return;
    }
    rb_real_delete(o);
}
/* drop parked entries that are no longer valid objects (freed by a path we did not see) */
static void rb_park_validate(void) {
    for (int i = 0; i < rbParkN; ) {
        unsigned char *o = rbPark[i]; int ok = 0;
        rb_lock(); for (int j = 0; j < rbNObj; j++) if (rbObj[j] == o && rbTyp[j] == 0) { ok = 1; break; } rb_unlock();
        int why = ok ? 0 : 1;
        if (ok && *(volatile DWORD *)o != rbParkV[i]) { ok = 0; why = 2; }
        if (!ok) { static int lg; if (lg < 8) { lg++; char b[160]; wsprintfA(b, "rollback: parked %08x lost (%s) died f%u now f%u vt %08x->%08x", (DWORD)o, why == 1 ? "untracked" : "vtable", rbParkF[i], rbFrame, rbParkV[i], why == 2 ? *(DWORD *)o : 0); lgraw(b); } rbParkN--; rbPark[i] = rbPark[rbParkN]; rbParkF[i] = rbParkF[rbParkN]; rbParkV[i] = rbParkV[rbParkN]; rbParkLost++; }
        else i++;
    }
}
static void rb_park_forget(unsigned char *o) { for (int i = 0; i < rbParkN; i++) if (rbPark[i] == o) { rbParkN--; rbPark[i] = rbPark[rbParkN]; rbParkF[i] = rbParkF[rbParkN]; rbParkV[i] = rbParkV[rbParkN]; return; } }
static int rbParkFreeLog;
void rb_park_forget_ext(unsigned char *o) {
    for (int i = 0; i < rbParkN; i++) if (rbPark[i] == o) {
        if (rbParkFreeLog < 10) { rbParkFreeLog++; DWORD *fp = (DWORD *)__builtin_frame_address(0); char b[200]; int k = wsprintfA(b, "rollback: parked %08x (died f%u) freed at f%u, chain", (DWORD)o, rbParkF[i], rbFrame);
            for (int q = 0; q < 9 && fp; q++) { k += wsprintfA(b + k, " %06x", fp[1]); DWORD *nx = (DWORD *)fp[0]; if (nx <= fp) break; fp = nx; } lgraw(b); }
        break; }
    rb_park_forget(o);
}
static void rb_park_reap(int all) {
    rb_park_validate();
    for (int i = 0; i < rbParkN; ) {
        if (all || rbParkF[i] + RB_PARK_W <= rb_park_clock()) { unsigned char *o = rbPark[i]; rbParkN--; rbPark[i] = rbPark[rbParkN]; rbParkF[i] = rbParkF[rbParkN]; rbParkV[i] = rbParkV[rbParkN]; rb_real_delete(o); rbReaped++; }
        else i++;
    }
}
__asm__(".globl _rb_kill_stub\n_rb_kill_stub:\n pushl %ecx\n calll _rb_on_kill\n addl $4, %esp\n ret\n");
extern void rb_kill_stub(void);
static int rb_hook_kill(void) {
    unsigned char *p = (unsigned char *)0x71af4b;
    static const unsigned char e[14] = {0x6a, 0x01, 0x8b, 0x55, 0xf0, 0x8b, 0x02, 0x8b, 0x4d, 0xf0, 0x8b, 0x10, 0xff, 0xd2};
    for (int i = 0; i < 14; i++) if (p[i] != e[i]) return 0;
    DWORD old; VirtualProtect(p, 14, 0x40, &old);
    p[0] = 0x8b; p[1] = 0x4d; p[2] = 0xf0;
    p[3] = 0xE8; *(LONG *)(p + 4) = (LONG)((unsigned char *)rb_kill_stub - (p + 8));
    for (int i = 8; i < 14; i++) p[i] = 0x90;
    VirtualProtect(p, 14, old, &old);
    return 1;
}

/* ---------- v25: AnimObj containers - collision stack (std::list<CollisionParam> at +0x1a8: head +0x14, size +0x18,
 * node {next, prev, 24-byte value}) and event pool (std::set<int> at +0x1c4: head +0x18, size +0x1c,
 * node {left, parent, right, int}). Saved after the plain ranges; restored with the game's own clear/insert. */
#define RB_CL_MAX 16
#define RB_EV_MAX 32
#define RB_EXTRA (4 + RB_CL_MAX * 24 + 4 + RB_EV_MAX * 4)
static void rb_set_walk(unsigned char *head, unsigned char *n, int *out, int *cnt, int depth) {
    if (n == head || !n || depth > 24 || *cnt >= RB_EV_MAX) return;
    rb_set_walk(head, *(unsigned char **)n, out, cnt, depth + 1);
    if (*cnt < RB_EV_MAX) out[(*cnt)++] = *(int *)(n + 0xc);
    rb_set_walk(head, *(unsigned char **)(n + 8), out, cnt, depth + 1);
}
static void rb_extra_take(unsigned char *o, unsigned char *d) {
    unsigned char *head = *(unsigned char **)(o + 0x1a8 + 0x14); int n = 0;
    if (head) for (unsigned char *q = *(unsigned char **)head; q && q != head && n < RB_CL_MAX; q = *(unsigned char **)q) { memcpy(d + 4 + n * 24, q + 8, 24); n++; }
    *(int *)d = n;
    int *ev = (int *)(d + 4 + RB_CL_MAX * 24); int m = 0;
    unsigned char *sh = *(unsigned char **)(o + 0x1c4 + 0x18);
    if (sh) rb_set_walk(sh, *(unsigned char **)(sh + 4), ev + 1, &m, 0);
    ev[0] = m;
}
typedef void (__attribute__((thiscall)) *RbV0_t)(void *);
typedef void (__attribute__((thiscall)) *RbV1_t)(void *, const void *);
typedef void *(__attribute__((thiscall)) *RbV2_t)(void *, void *, const void *);
static unsigned rbExtraFix;
static int rb_mc(const void *a, const void *b, int n) { const unsigned char *x = a, *y = b; for (int i = 0; i < n; i++) if (x[i] != y[i]) return 1; return 0; }
static void rb_extra_put(unsigned char *o, const unsigned char *d) {
    unsigned char cur[RB_EXTRA]; rb_extra_take(o, cur);
    int n = *(const int *)d; const int *ev = (const int *)(d + 4 + RB_CL_MAX * 24); int m = ev[0];
    if (*(int *)cur != n || rb_mc(cur + 4, d + 4, n * 24)) {
        ((RbV0_t)0x481fb0)(o + 0x1a8);
        for (int i = 0; i < n; i++) ((RbV1_t)0x40c8d0)(o + 0x1a8, d + 4 + i * 24);
        rbExtraFix++;
    }
    const int *cev = (const int *)(cur + 4 + RB_CL_MAX * 24);
    if (cev[0] != m || rb_mc(cev + 1, ev + 1, m * 4)) {
        ((RbV0_t)0x40cbc0)(o + 0x1c4);
        for (int i = 0; i < m; i++) { void *res[2]; ((RbV2_t)0x40c9f0)(o + 0x1c4, res, &ev[1 + i]); }
        rbExtraFix++;
    }
}
static int rb_take(RbObjSnap *buf, int *cnt) {
    int n = 0; unsigned char *ar = (unsigned char *)(buf + RB_MAXSNAP), *end = ar + RB_ARENA;
    rb_lock();
    for (int i = 0; i < rbNObj && n < RB_MAXSNAP - 4; i++) {
        for (int pass = 0; pass < 3; pass++) {
            unsigned char *o = rbObj[i]; int t = rbTyp[i]; unsigned char *par = 0;
            if (pass > 0) { if (t != 0 && t != 1) break; par = o; int dt = 0; o = rb_derived(par, t, pass, &dt); t = dt; if (!o) { o = par; t = rbTyp[i]; continue; } }
            RbObjSnap *s = &buf[n]; s->obj = o; s->typ = t; s->parent = par; s->data = ar; s->gen = rbObjGen[i];
            int sz = 0; for (const RbR *r = rbRanges[t]; r->b; r++) sz += r->b - r->a;
            if (ar + sz + RB_EXTRA + 28 > end) break;
            for (const RbR *r = rbRanges[t]; r->b; r++) { int m = r->b - r->a; memcpy(ar, o + r->a, m); ar += m; }
            if (t == 0) { rb_extra_take(o, ar); ar += RB_EXTRA; }
            if (t == 1) { memcpy(ar, o + 0x1a8, 28); ar += 28; }   /* v53: the move-category string ("skill" ...), see rb_str_put */
            if (cnt) cnt[t]++;
            n++;
        }
    }
    rb_unlock();
    return n;
}
static void rb_save(void) {
    if (!rbSnap) rbSnap = rb_newbuf();
    if (!rbSnap) return;
    int cnt[RB_NT] = {0};
    rbDeadSnap = 0;
    rbSnapN = rb_take(rbSnap, cnt);
    rbHave = 1;
    if (rbQuiet) return;
    char t[128]; wsprintfA(t, "rollback: f%u SAVE %d objects (%d AnimObj, %d PlayerController, %d CollisionProxy)", rbFrame, rbSnapN, cnt[0], cnt[1], cnt[2]); lgraw(t);
}
/* v53: PlayerController+0x1a8 is a std::string (VS2008 layout: +4 16-byte buffer or pointer, +0x14 length, +0x18 capacity) naming
 * the kind of move in progress. Restored by content, never by copying a heap pointer back. */
static unsigned rbStrPut, rbStrSkip;
static void rb_str_put(unsigned char *c, const unsigned char *sv) {
    unsigned sl = *(unsigned *)(sv + 0x14), sc = *(unsigned *)(sv + 0x18), cl = *(unsigned *)(c + 0x14), cc = *(unsigned *)(c + 0x18);
    if (sc >= 16 || sl > 15 || cc < 15 || cl > cc) { if (sc != cc || sl != cl) rbStrSkip++; return; }   /* saved text lived on the heap: leave it */
    unsigned char *dst = cc >= 16 ? *(unsigned char **)(c + 4) : c + 4;
    if (!dst) { rbStrSkip++; return; }
    if (cl != sl || rb_mc(dst, sv + 4, sl + 1)) { memcpy(dst, sv + 4, sl + 1); *(unsigned *)(c + 0x14) = sl; rbStrPut++; }
}
static void rb_load_buf(RbObjSnap *sbuf, int sn) {
    static RbObjSnap *pend[RB_MAXOBJ]; int npend = 0;
    int ok = 0, gone = 0;
    for (int w = 0; w < 4; w++) { rbWD[w] = 0; rbW[w] = 0; }
    rb_lock();
    for (int j = 0; j < sn; j++) {
        RbObjSnap *s = &sbuf[j];
        int live = 0;
        if (s->parent) { for (int i = 0; i < rbNObj; i++) if (rbObj[i] == s->parent && rbObjGen[i] == s->gen) { int dt = 0;
                live = rb_derived(s->parent, rbTyp[i], (s->typ == 4 || s->typ == 7 || s->typ == 8) ? 1 : 2, &dt) == s->obj && dt == s->typ; break; } }
        else for (int i = 0; i < rbNObj; i++) if (rbObj[i] == s->obj && rbTyp[i] == s->typ && rbObjGen[i] == s->gen) { live = 1; break; }
        if (!s->obj || !live) { gone++; continue; }
        if (!(cfgRbTypes & (1 << s->typ))) continue;
        int po = rbPosOff[s->typ];
        float xb = *(float *)(s->obj + po), yb = *(float *)(s->obj + po + 4);
        int k = 0;
        unsigned char lf0 = s->typ == 0 ? s->obj[0x214] : 0, lf1 = s->typ == 0 ? s->obj[0x215] : 0;
        for (const RbR *r = rbRanges[s->typ]; r->b; r++) { int n = r->b - r->a; memcpy(s->obj + r->a, s->data + k, n); k += n; }
        if (s->typ == 0) pend[npend++] = s;
        if (s->typ == 1) rb_str_put(s->obj + 0x1a8, s->data + k);
        if (s->typ == 0) { /* lifecycle bits stay live: AutoKill / FixAutoKill, UpScopeBankCreated */
            (void)lf0; s->obj[0x215] = (unsigned char)((s->obj[0x215] & ~0x40) | (lf1 & 0x40)); }
        float xa = *(float *)(s->obj + po), ya = *(float *)(s->obj + po + 4);
        float d = (xb - xa) * (xb - xa) + (yb - ya) * (yb - ya);
        if (s->typ == 0) d *= 0.5f; /* prefer showing the controller/collision copies */
        for (int w = 0; w < 4; w++) if (d > rbWD[w]) { for (int v = 3; v > w; v--) { rbWD[v] = rbWD[v-1]; rbW[v] = rbW[v-1]; rbWX[v] = rbWX[v-1]; rbWB[v] = rbWB[v-1]; rbWT[v] = rbWT[v-1]; } rbWD[w] = d; rbW[w] = s->obj; rbWX[w] = xa; rbWB[w] = xb; rbWT[w] = s->typ; break; }
        ok++;
    }
    int now = rbNObj;
    rb_unlock();
    for (int i = 0; i < npend; i++) rb_extra_put(pend[i]->obj, pend[i]->data + (0x90 + 0x80 + 4 + 0x3c));
    rb_park_validate();
    for (int i = 0; i < rbParkN; ) { if (!(rbPark[i][0x214] & 1)) { rbParkN--; rbPark[i] = rbPark[rbParkN]; rbParkF[i] = rbParkF[rbParkN]; rbParkV[i] = rbParkV[rbParkN]; rbRevived++; } else i++; }
    { static unsigned char *z[RB_MAXOBJ]; int nz = 0;
      rb_lock();
      for (int i = 0; i < rbNObj; i++) if (rbTyp[i] == 0) {
          int known = 0; for (int j = 0; j < sn; j++) if (sbuf[j].obj == rbObj[i] && sbuf[j].typ == 0 && sbuf[j].gen == rbObjGen[i]) { known = 1; break; }
          if (!known) z[nz++] = rbObj[i];
      }
      rb_unlock();
      for (int i = 0; i < nz; i++) {
          int alive = 0; rb_lock(); for (int j = 0; j < rbNObj; j++) if (rbObj[j] == z[i] && rbTyp[j] == 0) { alive = 1; break; } rb_unlock();
          if (!alive) continue;            /* already deleted together with its parent */
          rb_park_forget(z[i]); rb_real_delete(z[i]); rbZombies++; } }
    if (rbQuiet) return;
    if (cfgRbStress <= 0) { rb_watch_log("load"); rbWF = 0; }
    char t[160]; wsprintfA(t, "rollback: f%u LOAD #%u restored %d objects (%d gone since save, %d freed-and-reused, %d live now)", rbFrame, rbStressLoads, ok, gone, rbDeadSnap, now); lgraw(t);
}
static void rb_load(void) { if (rbHave) rb_load_buf(rbSnap, rbSnapN); }


/* ---------- v20: frame control - hook the game's per-frame logic call (0x6d5615: mov eax,[edx+4]; call eax) ---------- */
__asm__(".globl _rb_upd_stub\n_rb_upd_stub:\n movl 4(%esp), %eax\n pushl %eax\n pushl %ecx\n calll _rb_update\n addl $8, %esp\n ret $4\n"
        ".globl _rb_call_upd\n_rb_call_upd:\n movl 4(%esp), %ecx\n movl 8(%esp), %eax\n pushl %eax\n movl (%ecx), %edx\n calll *4(%edx)\n ret\n"
        ".globl _rb_call_frame\n_rb_call_frame:\n pushl %ebp\n movl 8(%esp), %ecx\n movl $0x6d55e0, %eax\n calll *%eax\n popl %ebp\n ret\n");
extern void rb_upd_stub(void); extern void __cdecl rb_call_upd(void *obj, void *dev); extern void __cdecl rb_call_frame(void *app);
static void *rbApp; static void *rbLastObj, *rbLastDev;

/* ---------- v21: input record/replay - InputNodeImpl vtable 0x7cd7a0 slot 2 = buttons(index) ---------- */
#define RB_RING 256
int rbMute;
static DWORD rbGgIn[2]; static int rbGgFeeding, rbGgReplay; static unsigned rbGgSaves, rbGgLoads, rbGgAdv, rbGgErr; typedef struct GGPOSession GGPOSession; static GGPOSession *rbGg;
static DWORD rbIn[RB_RING][4]; static unsigned rbInFrame[RB_RING];
static unsigned rbReplayFrame; int rbReplaying; static volatile int rbInUpd; static volatile int rbSilent;
static DWORD (__attribute__((thiscall)) *oButtons)(void *, unsigned);
static unsigned rbInLive, rbInHit, rbInMiss, rbCnt[2][2][4];
static DWORD __attribute__((thiscall)) hButtons(void *self, unsigned idx) {
    if (rbGgFeeding && idx < 2) return rbGgIn[idx];
    if (idx < 4) rbCnt[rbReplaying][rbInUpd][idx]++;
    if (rbReplaying && idx < 4) {
        unsigned f = rbReplayFrame, slot = f % RB_RING;
        if (rbInFrame[slot] == f) { rbInHit++; return rbIn[slot][idx]; }
        rbInMiss++;
    }
    if (!rbReplaying) rbInLive++;
    { static int logged; if (logged < 0) { logged++; DWORD *fp = (DWORD *)__builtin_frame_address(0); char b[200]; int k = wsprintfA(b, "rollback: f%u buttons(%u) inUpd %d replay %d silent %d chain", rbFrame, idx, rbInUpd, rbReplaying, rbSilent);
        for (int i = 0; i < 7 && fp; i++) { k += wsprintfA(b + k, " %06x", fp[1]); DWORD *nx = (DWORD *)fp[0]; if (nx <= fp) break; fp = nx; } lgraw(b); } }
    DWORD v = oButtons(self, idx);
    if (!rbReplaying && idx < 4) { unsigned c = rbFrame, slot = c % RB_RING; if (rbInFrame[slot] != c) { rbInFrame[slot] = c; rbIn[slot][0] = rbIn[slot][1] = rbIn[slot][2] = rbIn[slot][3] = 0; } rbIn[slot][idx] = v; }
    return v;
}
/* InputNode::OnFrameUpdate (0x6f09c0): skipped while re-simulating - we set the Input objects ourselves */
/* the game's own calls (JVS-gated, at stage 2) are blocked; we run it once at the start of every frame */
void *rbNode; int rbNodeCalling;
__asm__(".globl _rb_nodeupd_stub\n_rb_nodeupd_stub:\n cmpl $0, _rbNodeCalling\n jne 1f\n"
        " movl %ecx, _rbNode\n ret\n"
        "1:\n pushl %ebp\n movl %esp, %ebp\n subl $0x20, %esp\n movl $0x6f09c6, %eax\n jmp *%eax\n"
        ".globl _rb_call_nodeupd\n_rb_call_nodeupd:\n movl 4(%esp), %ecx\n movl $0x6f09c0, %eax\n jmp *%eax\n");
extern void __cdecl rb_call_nodeupd(void *node);
static void rb_node_update(void) { if (!rbNode) return; rbNodeCalling = 1; rb_call_nodeupd(rbNode); rbNodeCalling = 0; }
extern void rb_nodeupd_stub(void);
static int rb_hook_nodeupd(void) {
    unsigned char *p = (unsigned char *)0x6f09c0;
    static const unsigned char e[6] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x20};
    for (int i = 0; i < 6; i++) if (p[i] != e[i]) return 0;
    DWORD old; VirtualProtect(p, 6, 0x40, &old);
    p[0] = 0xE9; *(LONG *)(p + 1) = (LONG)((unsigned char *)rb_nodeupd_stub - (p + 5)); p[5] = 0x90;
    VirtualProtect(p, 6, old, &old);
    return 1;
}
static int rb_hook_input(void) {
    void **vt = (void **)0x7cd7a0;
    if (vt[2] != (void *)0x68dd50) return 0;
    if (!rb_hook_nodeupd()) return 0;
    DWORD old; VirtualProtect(&vt[2], 4, 0x40, &old);
    oButtons = (DWORD (__attribute__((thiscall)) *)(void *, unsigned))vt[2]; vt[2] = (void *)hButtons;
    VirtualProtect(&vt[2], 4, old, &old);
    return 1;
}
static RbObjSnap *rbChk; static int rbChkN; static unsigned rbSaveFrame; static unsigned rbSyncOk, rbSyncBad;
/* compare two snapshots (same objects), log the first few differences */
static int rb_compare(RbObjSnap *a, int na, RbObjSnap *b, int nb, int logit) {
    int diffs = 0; char t[200];
    for (int i = 0; i < na; i++) {
        RbObjSnap *x = &a[i], *y = 0;
        if (!x->obj) continue;
        for (int j = 0; j < nb; j++) if (b[j].obj == x->obj && b[j].typ == x->typ) { y = &b[j]; break; }
        if (!y) continue;
        int k = 0;
        for (const RbR *r = rbRanges[x->typ]; r->b; r++) {
            for (int o = 0; o < r->b - r->a; o++) if (x->data[k + o] != y->data[k + o]) {
                if (logit && diffs < 6) { int off = r->a + o; char nm[24] = "";
                    if (x->typ == 0) { const unsigned char *st = x->obj + 0x2c; unsigned res = *(unsigned *)(st + 0x18), len = *(unsigned *)(st + 0x14);
                        const char *c = res < 16 ? (const char *)(st + 4) : *(const char **)(st + 4); if (len > 20) len = 20;
                        if (c && (DWORD)c > 0x10000) { for (unsigned q = 0; q < len; q++) nm[q] = c[q] >= 32 && c[q] < 127 ? c[q] : '?'; nm[len] = 0; } }
                    wsprintfA(t, "rollback:   diff %s %08x %s +%03x: %02x%02x%02x%02x vs %02x%02x%02x%02x", rbName[x->typ], (DWORD)x->obj, nm, off,
                    x->data[k+o], x->data[k+o+1], x->data[k+o+2], x->data[k+o+3], y->data[k+o], y->data[k+o+1], y->data[k+o+2], y->data[k+o+3]); lgraw(t); }
                diffs++; o |= 3; /* skip rest of this dword */
            }
            k += r->b - r->a;
        }
    }
    return diffs;
}
static void rb_force_input(unsigned f);
static void rb_resim(void *obj, void *dev, unsigned n) {
    /* rewind to the saved frame and run the logic again n times, then compare with where we were */
    if (!rbChk) rbChk = rb_newbuf();
    if (!rbChk) return;
    rbChkN = rb_take(rbChk, 0);
    int q = rbQuiet; rbQuiet = 1; rb_load(); rbQuiet = q;
    if (rbApp) { rbSilent = 1; rbMute = 1; rbReplaying = 1; for (unsigned i = 0; i < n; i++) { rbReplayFrame = rbSaveFrame + i; rb_node_update(); rb_call_frame(rbApp); } rbReplaying = 0; rbSilent = 0; rbMute = 0; }
    else for (unsigned i = 0; i < n; i++) rb_call_upd(obj, dev);
    static RbObjSnap *now; if (!now) now = rb_newbuf();
    if (!now) return;
    int nn = rb_take(now, 0);
    int d = rb_compare(rbChk, rbChkN, now, nn, (rbSyncBad < 20 || rbSyncBad % 25 == 0 || (rbSyncBad % 5 == 0)));
    if (d) rbSyncBad++; else rbSyncOk++;
    if (d || (rbSyncOk % 200) == 1) { char t[160]; wsprintfA(t, "rollback: f%u SYNCTEST resim %u frames: %s (%d differing dwords) - ok %u, bad %u", rbFrame, n, d ? "DESYNC" : "match", d, rbSyncOk, rbSyncBad); lgraw(t); }
}
/* force each player's Input object to the recorded buttons of frame f (cur) and f-1 (prev) */
static void rb_force_input(unsigned f) {
    unsigned s0 = f % RB_RING, s1 = (f - 1) % RB_RING;
    if (rbInFrame[s0] != f) return;
    rb_lock();
    for (int i = 0; i < rbNObj; i++) if (rbTyp[i] == 1) {
        unsigned char *inp = *(unsigned char **)(rbObj[i] + 0x28);
        if (!inp) continue;
        unsigned idx = *(unsigned *)(inp + 0xc);
        if (idx >= 4) continue;
        *(DWORD *)(inp + 0x10) = rbIn[s0][idx];
        if (rbInFrame[s1] == f - 1) *(DWORD *)(inp + 0x14) = rbIn[s1][idx];
    }
    rb_unlock();
}
static unsigned rb_cur_frame(void) { return rbSilent ? rbReplayFrame : rbFrame; }
void __cdecl rb_update(void *obj, void *dev) {
    if (rbSilent) { rbInUpd = 1; rb_call_upd(obj, dev); rbInUpd = 0; return; }
    rbLastObj = obj; rbLastDev = dev;
    rbInUpd = 1; rb_call_upd(obj, dev); rbInUpd = 0;
    if (rbWF >= 0) { rbWF++; if (rbWF == 1) rb_watch_log("+1f "); else if (rbWF == 10) rb_watch_log("+10f"); else if (rbWF == 60) { rb_watch_log("+60f"); rbWF = -1; } }
}

/* ---------- v24: GGPO session (SyncTest for now) ---------- */
#include "../ggpo_port/src/include/ggponet.h"

static GGPOPlayerHandle rbGgH[2];
#define RB_POOL 40
typedef struct { int used; int n; RbObjSnap *buf;  int frame; unsigned dg[24]; /* NpDg[8] */ } RbGgSave;
static RbGgSave rbGgPool[RB_POOL];


void ggpo_sync_error_hook(const char *msg) { rbGgErr++; if (rbGgErr <= 20) { char b[300]; wsprintfA(b, "rollback: GGPO SYNC ERROR #%u: %s", rbGgErr, msg); lgraw(b); } }
static unsigned rb_checksum(RbObjSnap *buf, int n) {
    unsigned h = 2166136261u;
    for (int j = 0; j < n; j++) {
        RbObjSnap *s = &buf[j];
        if (s->typ == 0) continue;           /* AnimObjs (incl. stage background) are not in the checksum yet */
        int sz = 0; for (const RbR *r = rbRanges[s->typ]; r->b; r++) sz += r->b - r->a;
        if (s->typ == 4) sz = 0x4004;        /* history: whole ring */
        for (int k = 0; k < sz; k++) { h ^= s->data[k]; h *= 16777619u; }
    }
    return h;
}
static bool __cdecl gg_begin(const char *g) { (void)g; return true; }
/* per-frame, per-object hashes of live saves, compared when GGPO re-saves the same frame while replaying */
#define RB_HREC 64
typedef struct { int frame; int n; unsigned char *obj[400]; unsigned char typ[400]; unsigned h[400]; unsigned char pdat[16][0x90]; unsigned char *pobj[16]; unsigned char ptyp[16]; int np; } RbHRec;
static RbHRec rbHRec[RB_HREC];
static unsigned rb_obj_hash(RbObjSnap *e) {
    unsigned h = 2166136261u; int sz = 0; for (const RbR *r = rbRanges[e->typ]; r->b; r++) sz += r->b - r->a;
    for (int k = 0; k < sz; k++) { h ^= e->data[k]; h *= 16777619u; }
    return h;
}
static void rb_hrec(RbObjSnap *buf, int n, int frame) {
    RbHRec *rec = &rbHRec[frame % RB_HREC];
    if (!rbGgReplay) {
        rec->frame = frame; rec->n = 0; rec->np = 0;
        for (int j = 0; j < n && rec->np < 16; j++) if (buf[j].typ != 0 && buf[j].typ != 4) { int sz = 0; for (const RbR *r = rbRanges[buf[j].typ]; r->b; r++) sz += r->b - r->a; if (sz > 0x80) sz = 0x80;
            rec->pobj[rec->np] = buf[j].obj; rec->ptyp[rec->np] = (unsigned char)buf[j].typ; memset(rec->pdat[rec->np], 0, 0x80); memcpy(rec->pdat[rec->np], buf[j].data, sz); rec->np++; }
        for (int j = 0; j < n && rec->n < 400; j++) { rec->obj[rec->n] = buf[j].obj; rec->typ[rec->n] = (unsigned char)buf[j].typ; rec->h[rec->n] = rb_obj_hash(&buf[j]); rec->n++; }
        return;
    }
    if (rec->frame != frame) return;
    static int logs;
    for (int j = 0; j < n; j++) {
        for (int q = 0; q < rec->n; q++) if (rec->obj[q] == buf[j].obj && rec->typ[q] == buf[j].typ) {
            unsigned h = rb_obj_hash(&buf[j]);
            if (h != rec->h[q] && logs < 60) { logs++; char nm[24] = "";
                if (buf[j].typ == 0) { const unsigned char *st = buf[j].obj + 0x2c; unsigned res = *(unsigned *)(st + 0x18), len = *(unsigned *)(st + 0x14);
                    const char *c = res < 16 ? (const char *)(st + 4) : *(const char **)(st + 4); if (len > 20) len = 20;
                    if (c && (DWORD)c > 0x10000) { for (unsigned z = 0; z < len; z++) nm[z] = c[z] >= 32 && c[z] < 127 ? c[z] : '?'; nm[len] = 0; } }
                char b[300]; int kk = wsprintfA(b, "rollback: GGPO frame %d replay differs in %s %08x %s", frame, rbName[buf[j].typ], (DWORD)buf[j].obj, nm);
                if (buf[j].typ != 0) for (int pp = 0; pp < rec->np; pp++) if (rec->pobj[pp] == buf[j].obj && rec->ptyp[pp] == buf[j].typ) {
                    int sz = 0; for (const RbR *r = rbRanges[buf[j].typ]; r->b; r++) sz += r->b - r->a; if (sz > 0x80) sz = 0x80;
                    int dd = 0; for (int o = 0; o + 4 <= sz && dd < 6; o += 4) if (*(unsigned *)(rec->pdat[pp] + o) != *(unsigned *)(buf[j].data + o)) {
                        int off = o; { int acc = 0; for (const RbR *r = rbRanges[buf[j].typ]; r->b; r++) { int m = r->b - r->a; if (o < acc + m) { off = r->a + (o - acc); break; } acc += m; } } dd++;
                        kk += wsprintfA(b + kk, " [+%x %08x vs %08x]", off, *(unsigned *)(rec->pdat[pp] + o), *(unsigned *)(buf[j].data + o)); } }
                lgraw(b); }
            break;
        }
    }
}
/* ---------- v41: rollback trace and timing ----------
 * For every simulation frame of a rollback round: the inputs the game was actually fed (last pass wins), and a
 * checksum of the state at the start of that frame as last saved, built only from values that mean the same on
 * both PCs (round timer, fighter positions, random number states, object count) - no addresses. Plus every
 * rollback (when, back to which frame, how many frames replayed). Dumped to rbtrace_r<round>.txt next to the ini
 * when the round's rollback phase ends; the two PCs' files are compared line by line. */
/* ---------- v46: round decisions under rollback ----------
 * The round flow lives in the game's Lua scripts: every frame they ask RoundTimeIsOver() and FighterIsDead(), and
 * when one says yes they stop the timer and start the round-end sequence. Lua's state is not in the snapshots, so
 * that step can never be rolled back: a rollback across it restores the C++ side to "round running" while the
 * script has moved on (first seen as: timer flag back to 1 after a 2-frame rollback at the time-over frame).
 * So during a rollback round the two questions are answered through this gate:
 *   - "yes" is only passed on NP_DEC_K frames after the condition first became true (same frame on both PCs, and
 *     far enough back that the frame it became true in can no longer change), and
 *   - only in a frame that was simulated with everybody's real inputs; from the moment a condition is pending the
 *     game stops predicting (np_gg_tick), so the frame the script acts in is never replayed.
 * The pending table is part of every saved state. */
#define NP_DEC_K 9
typedef struct { void *key; unsigned first1; unsigned char stale; } NpDg;
static NpDg npDg[8]; static int npGranted, npFrameConfirmed, npGateOn; static unsigned npGrantF;
static unsigned npSimF_fwd(void);
static unsigned char np_gate(void *key, unsigned char raw) {
    if (!npGateOn) return raw;
    NpDg *e = 0; unsigned cur = npSimF_fwd();
    for (int i = 0; i < 8; i++) if (npDg[i].key == key) { e = &npDg[i]; break; }
    if (!e) for (int i = 0; i < 8; i++) if (!npDg[i].key) { e = &npDg[i]; e->key = key; e->first1 = 0; e->stale = 0; break; }
    if (!e) return raw;
    if (!raw) { e->first1 = 0; e->stale = 0; return 0; }
    if (e->stale) return raw;
    if (!e->first1) { if (cur < 4) { e->stale = 1; return raw; } e->first1 = cur + 1; }      /* already true when the round's rollback phase began: not ours to delay */
    if (cur + 1 - e->first1 >= NP_DEC_K && npFrameConfirmed) { if (!npGranted) { npGranted = 1; npGrantF = cur; } return 1; }
    return 0;
}
static int np_dec_pending(void) { if (npGranted) return 1; for (int i = 0; i < 8; i++) if (npDg[i].key && npDg[i].first1 && !npDg[i].stale) return 1; return 0; }
unsigned char __fastcall np_pred_time(void *t, void *e) { return np_gate(t, ((unsigned char (__fastcall *)(void *, void *))0x70a680)(t, e)); }
unsigned char __fastcall np_pred_dead(void *t, void *e) { return np_gate(t, ((unsigned char (__fastcall *)(void *, void *))0x6d6080)(t, e)); }
static int npDecHooked;
static void np_hook_decisions(void) {
    static const DWORD site[3] = {0x70a7aa, 0x70da2f, 0x70da73}, tgt[3] = {0x70a680, 0x6d6080, 0x6d6080}; void *fn[3] = {(void *)np_pred_time, (void *)np_pred_dead, (void *)np_pred_dead}; int ok = 0;
    for (int k = 0; k < 3; k++) { unsigned char *p = (unsigned char *)site[k]; DWORD old;
        if (!VirtualProtect(p, 5, 0x40, &old)) continue;
        if (p[0] == 0xE8 && (DWORD)(p + 5 + *(LONG *)(p + 1)) == tgt[k]) { *(LONG *)(p + 1) = (LONG)((unsigned char *)fn[k] - (p + 5)); ok++; }
        VirtualProtect(p, 5, old, &old); }
    char b[96]; wsprintfA(b, "netplay: round decision hooks %d/3 (time over, fighter dead x2)", ok); lgraw(b);
}
#define NPT_MAX 8192
typedef struct { unsigned in0, in1, sum, rng, gens, timer; unsigned short nobj, saves; unsigned char blk[48]; } NpTr;
typedef struct { unsigned at, to, n; } NpRb;
static NpTr npTr[NPT_MAX]; static NpRb npRbLog[2048]; static unsigned npRbN, npSimF, npTrTop, npDepthHist[17];
static unsigned npTSave, npTSaveMax, npTLoad, npTLoadMax, npTSim, npTSimMax, npNSave, npNLoad, npNSim, npTTick, npTTickMax, npNTick, npQFreq;
static unsigned np_state_sum(void);
static unsigned npSimF_fwd(void) { return npSimF; }
static unsigned qtick(void);
/* test aid: wall-clock time between consecutive rollback frames, per round (60 fps = 16.7 ms). Logged at the end of the round. */
static unsigned npPaceLast, npPaceN, npPaceMax, npPaceLate25, npPaceLate33, npPaceLate50; static unsigned long long npPaceSum;
static void np_pace_reset(void) { npPaceLast = 0; npPaceN = npPaceMax = npPaceLate25 = npPaceLate33 = npPaceLate50 = 0; npPaceSum = 0; }
static void np_pace_tick(void) { unsigned now = qtick(); if (npPaceLast && npQFreq) { unsigned d = now - npPaceLast;
        npPaceSum += d; npPaceN++; if (d > npPaceMax) npPaceMax = d; unsigned f = npQFreq / 1000; if (d > 25 * f) npPaceLate25++; if (d > 33 * f) npPaceLate33++; if (d > 50 * f) npPaceLate50++; } npPaceLast = now; }
static void np_pace_report(unsigned round) { if (!npPaceN || !npQFreq) return; unsigned f = npQFreq / 1000000u; if (!f) f = 1;
    unsigned avg = (unsigned)((unsigned)(npPaceSum >> 4) / npPaceN) * 16 / f;
    char b[260]; wsprintfA(b, "pacing: round %u - %u frame intervals, average %u us, longest %u us, over 25 ms: %u, over 33 ms: %u, over 50 ms: %u", round, npPaceN, avg, npPaceMax / f, npPaceLate25, npPaceLate33, npPaceLate50); lgraw(b); np_pace_reset(); }
static unsigned qtick(void) { typedef BOOL (WINAPI *QP_t)(long long *); static QP_t q; static int init; long long v = 0;
    if (!init) { init = 1; HMODULE k = GetModuleHandleA("kernel32.dll"); q = (QP_t)GetProcAddress(k, "QueryPerformanceCounter"); QP_t f = (QP_t)GetProcAddress(k, "QueryPerformanceFrequency"); long long fr = 0; if (f && f(&fr)) npQFreq = (unsigned)fr; }
    if (q) q(&v); return (unsigned)v; }
static void np_trace_reset(void) { memset(npTr, 0, sizeof npTr); npRbN = 0; npSimF = 0; npTrTop = 0; memset(npDepthHist, 0, sizeof npDepthHist);
    npTSave = npTSaveMax = npTLoad = npTLoadMax = npTSim = npTSimMax = npNSave = npNLoad = npNSim = npTTick = npTTickMax = npNTick = 0; }
/* v48: which objects exist at the start of each of the first 2048 frames (type, class vtable, one data word) */
#define NPO_F 2048
#define NPO_N 64
typedef struct { unsigned vt, a; unsigned short typ, gen; } NpObjRec;
static NpObjRec npObjTr[NPO_F][NPO_N]; static unsigned char npObjCnt[NPO_F];
#define NPP_F 1500
static unsigned char npPcTr[NPP_F][10][0x2c0];   /* 0,1: the two PlayerControllers; 2,3: BattleProfile 0x283db60 +0..0x2c0, +0x2c0..0x354 */   /* both fighters' PlayerController +0x50..+0x164, raw, per frame */
static unsigned npBarSeq_fwd(void);
static void np_data_dump(int frame) {
    if (!cfgNetDump || frame <= 0 || ((unsigned)frame != cfgNetDump && (unsigned)frame != cfgNetDump * 2) || npBarSeq_fwd() != 1 || !inipathG[0]) return;
    char path[340]; int i = 0; DWORD wr; for (; inipathG[i]; i++) path[i] = inipathG[i]; if (i > 4) i -= 4; wsprintfA(path + i, "_data_f%d.bin", (unsigned)frame == cfgNetDump ? 1 : 2);
    HANDLE f = CreateFileA(path, 0x40000000, 1, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return;
    WriteFile(f, (void *)0x7ff000, 0x2841000 - 0x7ff000, &wr, 0); CloseHandle(f);
}
static void np_trace_state(int frame) {
    np_data_dump(frame);
    if (cfgNetTrace && frame >= 0 && frame < NPO_F) { int n = 0; rb_lock();
        for (int i = 0; i < rbNObj && n < NPO_N; i++) { NpObjRec *r = &npObjTr[frame][n++]; r->typ = (unsigned short)rbTyp[i]; r->vt = *(unsigned *)rbObj[i]; r->gen = 0;
            { unsigned h = rbTyp[i] == 0 ? *(unsigned *)(rbObj[i] + 0x54) : 0; r->a = h > 0x10000 ? *(unsigned *)h : h; } }   /* AnimObj: class of the controller object hanging at +0x54 */
        if (frame < NPP_F) { int k = 0; for (int i = 0; i < rbNObj && k < 2; i++) if (rbTyp[i] == 1) memcpy(npPcTr[frame][k++], rbObj[i], 0x2c0);
            memcpy(npPcTr[frame][2], (void *)0x283db60, 0x2c0); memcpy(npPcTr[frame][3], (void *)(0x283db60 + 0x2c0), 0x94);
            { int k2 = 0; for (int i = 0; i < rbNObj && k2 < 2; i++) if (rbTyp[i] == 0) { unsigned char *hk = *(unsigned char **)(rbObj[i] + 0x54); if (hk && *(DWORD *)hk == 0x7c88f4) { memcpy(npPcTr[frame][4 + k2], rbObj[i], 0x220); memcpy(npPcTr[frame][6 + k2], hk, 0x140); k2++; } } } 
            { int k3 = 0; memset(npPcTr[frame][8], 0, 0x2c0); memset(npPcTr[frame][9], 0, 0x2c0); for (int i = 0; i < rbNObj && k3 < 2; i++) if (rbTyp[i] == 0) { unsigned char *hk = *(unsigned char **)(rbObj[i] + 0x54); if (hk && *(DWORD *)hk == 0x7c5084) { memcpy(npPcTr[frame][8 + k3], rbObj[i], 0x220); memcpy(npPcTr[frame][8 + k3] + 0x220, hk, 0x40); k3++; } } } }
        rb_unlock(); npObjCnt[frame] = (unsigned char)n; }
    if (frame < 0 || frame >= NPT_MAX) return; NpTr *t = &npTr[frame];
    typedef unsigned char *(*GetPtd_t)(void); unsigned char *ptd = ((GetPtd_t)0x5298db)();
    static const DWORD gen[2] = {0x81f27c, 0x81f2a4}; unsigned h = 2166136261u;
    for (int k = 0; k < 2; k++) for (int i = 0; i < 40; i++) h = (h ^ ((unsigned char *)gen[k])[i]) * 16777619u;
    t->sum = np_state_sum(); t->rng = ptd ? *(DWORD *)(ptd + 0x14) : 0; t->gens = h; t->timer = *(volatile unsigned *)0x283de34; t->nobj = (unsigned short)rbNObj; t->saves++; memcpy(t->blk, (void *)0x283de30, 32); memcpy(t->blk + 32, (void *)0x81f63c, 16);
    if ((unsigned)frame >= npTrTop) npTrTop = (unsigned)frame + 1;
}
/* v60 debug (NetTrace=1): who draws from the two game generators, and in which simulated frame */
typedef struct { unsigned f; unsigned ret; unsigned char id, rep; } NpGenRec;
#define NPG_MAX 60000
static NpGenRec *npGenLog; static unsigned npGenN; static int npInSim; static int npGg_fwd(void);
void __cdecl np_gen_log(int id, unsigned ret) {
    if (!npGenLog || npGenN >= NPG_MAX || !npGg_fwd()) return;
    NpGenRec *r = &npGenLog[npGenN++]; r->f = npSimF ? npSimF - 1 : 0; r->ret = ret; r->id = (unsigned char)id; r->rep = (unsigned char)((rbGgReplay != 0) | (npInSim ? 0 : 2));   /* 1 = in a replayed frame, 2 = outside the simulation step */
}
void np_gen_stub_a(void); void np_gen_stub_b(void);
__asm__(".globl _np_gen_stub_a\n_np_gen_stub_a:\n pushal\n pushl 32(%esp)\n pushl $0\n calll _np_gen_log\n addl $8, %esp\n popal\n pushl %ebp\n movl %esp, %ebp\n subl $0xc, %esp\n movl $0x6f8a36, %eax\n jmp *%eax\n"
        ".globl _np_gen_stub_b\n_np_gen_stub_b:\n pushal\n pushl 32(%esp)\n pushl $1\n calll _np_gen_log\n addl $8, %esp\n popal\n pushl %ebp\n movl %esp, %ebp\n subl $0xc, %esp\n movl $0x6f8ad6, %eax\n jmp *%eax\n");
static void np_hook_gens(void) {
    typedef void *(WINAPI *VA_t)(void *, DWORD, DWORD, DWORD); VA_t va = (VA_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "VirtualAlloc");
    npGenLog = va ? (NpGenRec *)va(0, NPG_MAX * sizeof(NpGenRec), 0x3000, 4) : 0; if (!npGenLog) return;
    static const DWORD site[2] = {0x6f8a30, 0x6f8ad0}; void *stub[2] = {np_gen_stub_a, np_gen_stub_b}; int ok = 0;
    for (int k = 0; k < 2; k++) { unsigned char *p = (unsigned char *)site[k]; DWORD old; static const unsigned char e[6] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c};
        if (rb_mc(p, e, 6) || !VirtualProtect(p, 6, 0x40, &old)) continue;
        p[0] = 0xE9; *(LONG *)(p + 1) = (LONG)((unsigned char *)stub[k] - (p + 5)); p[5] = 0x90; VirtualProtect(p, 6, old, &old); ok++; }
    char b[80]; wsprintfA(b, "netplay: generator call log hooks %d/2", ok); lgraw(b);
}
static void np_gen_dump(unsigned round) {
    if (!npGenLog || !inipathG[0]) { npGenN = 0; return; }
    char path[340]; static char out[66000]; int o = 0, i = 0; DWORD wr; for (; inipathG[i]; i++) path[i] = inipathG[i]; if (i > 4) i -= 4; wsprintfA(path + i, "_gen_r%u.txt", round);
    HANDLE f = CreateFileA(path, 0x40000000, 1, 0, 2, 0x80, 0); if (f == (HANDLE)-1) { npGenN = 0; return; }
    for (unsigned k = 0; k < npGenN; k++) { NpGenRec *r = &npGenLog[k]; o += wsprintfA(out + o, "%u %u %u %06x\r\n", r->f, r->id, r->rep, r->ret); if (o > 65000) { WriteFile(f, out, (DWORD)o, &wr, 0); o = 0; } }
    if (o) WriteFile(f, out, (DWORD)o, &wr, 0); CloseHandle(f); npGenN = 0;
}
static void np_hp_dump(void);
static int np_round_bad(void);   /* NetTrace=2: write the trace files only for a round whose end state differs */
static void np_trace_dump(unsigned round) {
    int skip = cfgNetTraceBadOnly && !np_round_bad();
    if (cfgNetTrace && !skip) np_gen_dump(round); else npGenN = 0;
    np_hp_dump();
    char path[340]; static char out[66000]; int o = 0, i = 0; DWORD wr;
    { char b[300]; wsprintfA(b, "rollback timing (ticks, %u per second): save n %u total %u max %u; load n %u total %u max %u; replayed frame n %u total %u max %u; whole tick n %u total %u max %u", npQFreq, npNSave, npTSave, npTSaveMax, npNLoad, npTLoad, npTLoadMax, npNSim, npTSim, npTSimMax, npNTick, npTTick, npTTickMax); lgraw(b);
      char d[260]; int k = wsprintfA(d, "rollback depths (frames replayed per rollback, 1..16+):"); for (int j = 1; j <= 16; j++) k += wsprintfA(d + k, " %u", npDepthHist[j]); lgraw(d); }
    if (!cfgNetTrace || skip || !inipathG[0]) return;
    for (; inipathG[i]; i++) path[i] = inipathG[i]; if (i > 4) i -= 4; wsprintfA(path + i, "_trace_r%u.txt", round);   /* spicekof2x[_B]_trace_r1.txt */
    HANDLE f = CreateFileA(path, 0x40000000, 1, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return;
    o += wsprintfA(out + o, "# frame in0 in1 sum rng gens timer nobj saves   (state at the START of the frame, as last saved)\r\n");
    for (unsigned fr = 0; fr < npTrTop; fr++) { NpTr *t = &npTr[fr]; o += wsprintfA(out + o, "%u %08x %08x %08x %08x %08x %08x %u %u ", fr, t->in0, t->in1, t->sum, t->rng, t->gens, t->timer, t->nobj, t->saves);
        for (int k = 0; k < 48; k++) o += wsprintfA(out + o, "%02x", t->blk[k]); out[o++] = '\r'; out[o++] = '\n';
        if (o > 65000) { WriteFile(f, out, (DWORD)o, &wr, 0); o = 0; } }
    for (unsigned r = 0; r < npRbN; r++) { o += wsprintfA(out + o, "# rollback at %u back to %u, %u frames replayed\r\n", npRbLog[r].at, npRbLog[r].to, npRbLog[r].n); if (o > 65000) { WriteFile(f, out, (DWORD)o, &wr, 0); o = 0; } }
    if (o) WriteFile(f, out, (DWORD)o, &wr, 0);
    CloseHandle(f);
    wsprintfA(path + i, "_pc_r%u.txt", round); f = CreateFileA(path, 0x40000000, 1, 0, 2, 0x80, 0);
    if (f != (HANDLE)-1) { o = 0; for (unsigned fr = 0; fr < NPP_F && fr < npTrTop; fr++) for (int k = 0; k < 10; k++) { o += wsprintfA(out + o, "%u %d ", fr, k);
            for (int j = 0; j < 0x2c0; j++) { static const char hx[] = "0123456789abcdef"; out[o++] = hx[npPcTr[fr][k][j] >> 4]; out[o++] = hx[npPcTr[fr][k][j] & 15]; }
            out[o++] = '\r'; out[o++] = '\n'; if (o > 60000) { WriteFile(f, out, (DWORD)o, &wr, 0); o = 0; } }
        if (o) WriteFile(f, out, (DWORD)o, &wr, 0); CloseHandle(f); }
    wsprintfA(path + i, "_objs_r%u.txt", round); f = CreateFileA(path, 0x40000000, 1, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return; o = 0;
    for (unsigned fr = 0; fr < NPO_F && fr < npTrTop; fr++) { o += wsprintfA(out + o, "%u", fr);
        for (int k = 0; k < npObjCnt[fr]; k++) o += wsprintfA(out + o, " %u:%x:%x", npObjTr[fr][k].typ, npObjTr[fr][k].vt, npObjTr[fr][k].a);
        out[o++] = '\r'; out[o++] = '\n'; if (o > 62000) { WriteFile(f, out, (DWORD)o, &wr, 0); o = 0; } }
    if (o) WriteFile(f, out, (DWORD)o, &wr, 0);
    CloseHandle(f);
}
typedef struct { unsigned f; unsigned char rep; unsigned in0, in1; int hp0, hp1; unsigned a90, aa4, aac, b90; } NpHp;
static NpHp npHp[1024]; static unsigned npHpN;
static void np_hp_rec(unsigned f, int rep) {
    if (!cfgNetHpLo || f < cfgNetHpLo || f > cfgNetHpLo + 60 || npHpN >= 1024) return;
    NpHp *h = &npHp[npHpN++]; h->f = f; h->rep = (unsigned char)rep; h->in0 = rbGgIn[0]; h->in1 = rbGgIn[1]; h->hp0 = h->hp1 = 0;
    int k = 0; for (int i = 0; i < rbNObj && k < 2; i++) if (rbTyp[i] == 1) { unsigned char *o = rbObj[i]; if (k == 0) { h->hp0 = *(int *)(o + 0x60); h->a90 = *(unsigned *)(o + 0x90); h->aa4 = *(unsigned *)(o + 0xa4); h->aac = *(unsigned *)(o + 0xac); } else { h->hp1 = *(int *)(o + 0x60); h->b90 = *(unsigned *)(o + 0x90); } k++; }
}
static void np_hp_dump(void) { for (unsigned i = 0; i < npHpN; i++) { NpHp *h = &npHp[i]; char b[200]; wsprintfA(b, "hp: ran frame %u %s in %08x %08x -> hp0 %d hp1 %d a90 %08x aa4 %08x aac %08x b90 %08x", h->f, h->rep ? "REPLAY" : "live  ", h->in0, h->in1, h->hp0, h->hp1, h->a90, h->aa4, h->aac, h->b90); lgraw(b); } npHpN = 0; }
static bool __cdecl gg_save(unsigned char **buffer, int *len, int *checksum, int frame) {
    for (int i = 0; i < RB_POOL; i++) if (!rbGgPool[i].used) {
        RbGgSave *g = &rbGgPool[i];
        if (!g->buf) g->buf = rb_newbuf();
        if (!g->buf) return false;
        { unsigned t0 = qtick(); g->n = rb_take(g->buf, 0); t0 = qtick() - t0; npTSave += t0; npNSave++; if (t0 > npTSaveMax) npTSaveMax = t0; } g->used = 1; g->frame = frame; memcpy(g->dg, npDg, sizeof npDg); if (cfgNet) la_checkpoint(frame);
        if (cfgNet) np_trace_state(frame);
        if (cfgRbGgpo == 1) rb_hrec(g->buf, g->n, frame);
        *buffer = (unsigned char *)g; *len = sizeof(RbGgSave); *checksum = (int)rb_checksum(g->buf, g->n);
        rbGgSaves++;
        return true;
    }
    lgraw("rollback: GGPO save pool exhausted");
    return false;
}
static bool __cdecl gg_load(unsigned char *buffer, int len) { (void)len; RbGgSave *g = (RbGgSave *)buffer; int q = rbQuiet; rbQuiet = 1;
    unsigned t0 = qtick(); rb_load_buf(g->buf, g->n); t0 = qtick() - t0; npTLoad += t0; npNLoad++; if (t0 > npTLoadMax) npTLoadMax = t0;
    memcpy(npDg, g->dg, sizeof npDg); if (cfgNet) la_rewind(g->frame);
    if (cfgNet) { if (npRbN < 2048) { npRbLog[npRbN].at = npSimF; npRbLog[npRbN].to = (unsigned)g->frame; npRbLog[npRbN].n = 0; npRbN++; } npSimF = (unsigned)g->frame; }
    rbQuiet = q; rbGgLoads++; return true; }
static bool __cdecl gg_logstate(char *f, unsigned char *b, int l) { (void)f; (void)b; (void)l; return true; }
static void __cdecl gg_free(void *buffer) { RbGgSave *g = (RbGgSave *)buffer; g->used = 0; }
static int rbGgRunning, rbGgAhead, rbGgLost; static unsigned rbGgStall;
/* v1.0.5: how the "you are ahead of the other PC" advice of the rollback library is followed. One frame ahead means one
 * frame's worth of time to give back. A tick that returns early costs only a millisecond or two (the frame limiter absorbs
 * it), so the old code gave back almost nothing and a PC that got ahead stayed ahead, with the other one rolling back
 * for the rest of the round. Now each frame given back is a real frame-long wait, and they are spread out instead of
 * taken in one freeze. npTs* are per-round counters for the log. */
static int npHolding; static unsigned npHoldT0, npHoldF, npTsEvents, npTsAsked, npTsHeld;
static int fpsShift;   /* frames the 60 fps limiter must move its schedule back by: without this it would hurry the next frames and take the given-back time right back */
static bool __cdecl gg_event(GGPOEvent *e) {
    static const char *const nm[] = {"connected to peer", "synchronizing", "synchronized", "running", "disconnected", "timesync", "connection interrupted", "connection resumed"};
    int c = e->code - 1000;
    if (e->code == GGPO_EVENTCODE_RUNNING) rbGgRunning = 1;
    if (e->code == GGPO_EVENTCODE_TIMESYNC) { rbGgAhead = e->u.timesync.frames_ahead; npTsEvents++; npTsAsked += (unsigned)(rbGgAhead > 0 ? rbGgAhead : 0); }
    if (e->code == GGPO_EVENTCODE_DISCONNECTED_FROM_PEER) rbGgLost = 1;
    if (c >= 0 && c < 8 && c != 5 && !(c == 1 && e->u.synchronizing.count > 1)) { char b[96]; wsprintfA(b, "rollback: GGPO event: %s", nm[c]); lgraw(b); }
    return true;
}
/* loopback test peer (RollbackGGPO=2): a second GGPO session in this process that owns player 2 and simulates nothing */
static GGPOSession *rbGgB; static GGPOPlayerHandle rbGgBH[2]; static unsigned char rbGgBDummy[4];
static bool __cdecl ggb_save(unsigned char **buffer, int *len, int *checksum, int frame) { (void)frame; *buffer = rbGgBDummy; *len = 4; *checksum = 0; return true; }
static bool __cdecl ggb_load(unsigned char *b, int l) { (void)b; (void)l; return true; }
static void __cdecl ggb_free(void *b) { (void)b; }
static bool __cdecl ggb_event(GGPOEvent *e) { (void)e; return true; }
static bool __cdecl ggb_advance(int f) { (void)f; DWORD in[2]; int d = 0; ggpo_synchronize_input(rbGgB, in, sizeof(in), &d); ggpo_advance_frame(rbGgB); return true; }
extern unsigned long ggpo_bind_addr;
static void np_frame_seed(void);
static bool __cdecl gg_advance(int flags) {
    (void)flags;
    DWORD in[2] = {0, 0}; int disc = 0;
    ggpo_synchronize_input(rbGg, in, sizeof(in), &disc);
    rbGgIn[0] = in[0]; rbGgIn[1] = in[1];
    unsigned tsim0 = qtick();
    if (cfgNet) { if (npSimF < NPT_MAX) { npTr[npSimF].in0 = in[0]; npTr[npSimF].in1 = in[1]; } npSimF++; if (npRbN && npRbN <= 2048) npRbLog[npRbN - 1].n++; }
    npFrameConfirmed = 0;
    rbSilent = !cfgNetNoSilent; rbMute = !cfgNetNoMute; rbGgFeeding = 1; rbReplayFrame = rbFrame; rbGgReplay = 1;
    np_frame_seed();
    npInSim = 1; rb_node_update(); rb_call_frame(rbApp); npInSim = 0;
    np_hp_rec(npSimF - 1, 1);
    rbGgFeeding = 0; rbSilent = 0; rbMute = 0;
    ggpo_advance_frame(rbGg);
    rbGgReplay = 0;
    { unsigned t = qtick() - tsim0; npTSim += t; npNSim++; if (t > npTSimMax) npTSimMax = t; }
    rbGgAdv++;
    return true;
}
static void rb_gg_stop(void) {
    if (!rbGg) return;
    ggpo_close_session(rbGg); rbGg = 0; rbGgRunning = 0;
    if (rbGgB) { ggpo_close_session(rbGgB); rbGgB = 0; }
    for (int i = 0; i < RB_POOL; i++) rbGgPool[i].used = 0;
    char b[160]; wsprintfA(b, "rollback: GGPO session closed (saves %u, rollbacks %u, resim frames %u, sync errors %u, stalled frames %u)", rbGgSaves, rbGgLoads, rbGgAdv, rbGgErr, rbGgStall); lgraw(b);
}
static int rb_gg_start(void) {
    GGPOSessionCallbacks cb; memset(&cb, 0, sizeof(cb));
    cb.begin_game = gg_begin; cb.save_game_state = gg_save; cb.load_game_state = gg_load; cb.log_game_state = gg_logstate;
    cb.free_buffer = gg_free; cb.advance_frame = gg_advance; cb.on_event = gg_event;
    if (cfgRbGgpo == 2) {
        static int wsa; if (!wsa) { wsa = 1; HMODULE w = LoadLibraryA("ws2_32.dll"); typedef int (WINAPI *WS_t)(WORD, void *); WS_t f = (WS_t)GetProcAddress(w, "WSAStartup"); unsigned char wd[512]; if (f) f(0x202, wd);
            typedef BOOL (WINAPI *SE_t)(const char *, const char *); SE_t se = (SE_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetEnvironmentVariableA");
            char dl[16]; wsprintfA(dl, "%d", cfgRbGgCheck); if (se) se("ggpo.network.delay", dl); }
        ggpo_bind_addr = 0x7f000001;   /* loopback only: nothing leaves this PC */
        GGPOErrorCode ra = ggpo_start_session(&rbGg, &cb, "kof13climax", 2, sizeof(DWORD), 7000);
        GGPOSessionCallbacks cbb; memset(&cbb, 0, sizeof(cbb));
        cbb.begin_game = gg_begin; cbb.save_game_state = ggb_save; cbb.load_game_state = ggb_load; cbb.log_game_state = gg_logstate; cbb.free_buffer = ggb_free; cbb.advance_frame = ggb_advance; cbb.on_event = ggb_event;
        GGPOErrorCode rb2 = ggpo_start_session(&rbGgB, &cbb, "kof13climax", 2, sizeof(DWORD), 7001);
        if (ra != GGPO_OK || rb2 != GGPO_OK) { char b[96]; wsprintfA(b, "rollback: ggpo_start_session failed (%d, %d)", ra, rb2); lgraw(b); if (rbGg) ggpo_close_session(rbGg); if (rbGgB) ggpo_close_session(rbGgB); rbGg = rbGgB = 0; cfgRbGgpo = 0; return 0; }
        for (int p = 0; p < 2; p++) {
            GGPOPlayer pl; memset(&pl, 0, sizeof(pl)); pl.size = sizeof(pl); pl.player_num = p + 1;
            if (p == 0) pl.type = GGPO_PLAYERTYPE_LOCAL; else { pl.type = GGPO_PLAYERTYPE_REMOTE; memcpy(pl.u.remote.ip_address, "127.0.0.1", 10); pl.u.remote.port = 7001; }
            ggpo_add_player(rbGg, &pl, &rbGgH[p]);
            memset(&pl, 0, sizeof(pl)); pl.size = sizeof(pl); pl.player_num = p + 1;
            if (p == 1) pl.type = GGPO_PLAYERTYPE_LOCAL; else { pl.type = GGPO_PLAYERTYPE_REMOTE; memcpy(pl.u.remote.ip_address, "127.0.0.1", 10); pl.u.remote.port = 7000; }
            ggpo_add_player(rbGgB, &pl, &rbGgBH[p]);
        }
        { char b[120]; wsprintfA(b, "rollback: GGPO loopback P2P session started (ports 7000/7001 on 127.0.0.1, simulated latency %d ms)", cfgRbGgCheck); lgraw(b); }
        return 1;
    }
    GGPOErrorCode r = ggpo_start_synctest(&rbGg, &cb, (char *)"kof13climax", 2, sizeof(DWORD), cfgRbGgCheck);
    if (r != GGPO_OK) { char b[80]; wsprintfA(b, "rollback: ggpo_start_synctest failed %d", r); lgraw(b); rbGg = 0; return 0; }
    for (int p = 0; p < 2; p++) { GGPOPlayer pl; memset(&pl, 0, sizeof(pl)); pl.size = sizeof(pl); pl.type = GGPO_PLAYERTYPE_LOCAL; pl.player_num = p + 1; ggpo_add_player(rbGg, &pl, &rbGgH[p]); }
    lgraw("rollback: GGPO synctest session started");
    return 1;
}
/* one live frame under GGPO: local inputs in, synced inputs out, run the frame, advance (SyncTest rolls back inside) */
static void rb_gg_frame(void *app) {
    ggpo_idle(rbGg, 0);
    DWORD raw[2] = {0, 0};
    if (rbNode && oButtons) { raw[0] = oButtons(rbNode, 0); raw[1] = oButtons(rbNode, 1); }
    if (cfgRbGgpo == 2) {
        ggpo_idle(rbGgB, 0);
        /* the peer: sends player 2's keys, advances its own (empty) simulation */
        if (ggpo_add_local_input(rbGgB, rbGgBH[1], &raw[1], sizeof(DWORD)) == GGPO_OK) { DWORD bi[2]; int d = 0; if (ggpo_synchronize_input(rbGgB, bi, sizeof(bi), &d) == GGPO_OK) ggpo_advance_frame(rbGgB); }
        if (!rbGgRunning || ggpo_add_local_input(rbGg, rbGgH[0], &raw[0], sizeof(DWORD)) != GGPO_OK) { rbGgStall++; Sleep(1); return; }
        DWORD in2[2] = {0, 0}; int disc2 = 0;
        if (ggpo_synchronize_input(rbGg, in2, sizeof(in2), &disc2) != GGPO_OK) { rbGgStall++; Sleep(1); return; }
        rbGgIn[0] = in2[0]; rbGgIn[1] = in2[1];
        rbGgFeeding = 1; rb_node_update(); rbGgFeeding = 0;
        rb_call_frame(app);
        ggpo_advance_frame(rbGg);
        return;
    }
    for (int p = 0; p < 2; p++) ggpo_add_local_input(rbGg, rbGgH[p], &raw[p], sizeof(DWORD));
    DWORD in[2] = {0, 0}; int disc = 0;
    if (ggpo_synchronize_input(rbGg, in, sizeof(in), &disc) == GGPO_OK) { rbGgIn[0] = in[0]; rbGgIn[1] = in[1]; }
    rbGgFeeding = 1; rb_node_update(); rbGgFeeding = 0;
    rb_call_frame(app);
    ggpo_advance_frame(rbGg);
}

/* ---------- v26: no sound from re-simulated frames - AK::SoundEngine::PostEvent (id / char / wchar versions) returns 0 while replaying ---------- */
__asm__(".globl _rb_pe_id\n_rb_pe_id:\n cmpl $0, _rbMute\n jne 9f\n subl $0x10, %esp\n pushl %ebx\n pushl %edi\n movl $0x4aec65, %eax\n jmp *%eax\n9:\n xorl %eax, %eax\n ret\n"
        ".globl _rb_pe_a\n_rb_pe_a:\n cmpl $0, _rbMute\n jne 9f\n subl $0x10, %esp\n pushl %ebx\n pushl %esi\n movl $0x4ae365, %eax\n jmp *%eax\n9:\n xorl %eax, %eax\n ret\n"
        ".globl _rb_pe_w\n_rb_pe_w:\n cmpl $0, _rbMute\n jne 9f\n subl $0x10, %esp\n pushl %ebx\n pushl %esi\n movl $0x4ae2d5, %eax\n jmp *%eax\n9:\n xorl %eax, %eax\n ret\n");
extern void rb_pe_id(void); extern void rb_pe_a(void); extern void rb_pe_w(void);
static int rb_hook_sound(void) {
    static const struct { DWORD va; unsigned char b4; void (*stub)(void); } h[3] = {{0x4aec60, 0x57, rb_pe_id}, {0x4ae360, 0x56, rb_pe_a}, {0x4ae2d0, 0x56, rb_pe_w}};
    for (int i = 0; i < 3; i++) { unsigned char *p = (unsigned char *)h[i].va; if (!(p[0] == 0x83 && p[1] == 0xec && p[2] == 0x10 && p[3] == 0x53 && p[4] == h[i].b4)) return 0; }
    for (int i = 0; i < 3; i++) { unsigned char *p = (unsigned char *)h[i].va; DWORD old; VirtualProtect(p, 5, 0x40, &old); p[0] = 0xE9; *(LONG *)(p + 1) = (LONG)((unsigned char *)h[i].stub - (p + 5)); VirtualProtect(p, 5, old, &old); }
    return 1;
}
/* ---------- v28: two-PC netplay, step 1: lockstep (delay-based, no rollback yet) ----------
 * spicekof2x.ini [Netplay] Mode=host|join, Peer=<host ip> (join only), Port=7000, Delay=3.
 * Host's local controls drive player 1, joiner's local controls drive player 2, on both PCs.
 * A frame runs only when both players' inputs for it are known. At each round start both PCs
 * meet at a barrier so that loading-time differences cannot shift them apart. */
IMPORT unsigned WINAPI socket(int, int, int);
IMPORT int WINAPI bind(unsigned, const void *, int);
IMPORT int WINAPI ioctlsocket(unsigned, long, unsigned long *);
IMPORT int WINAPI sendto(unsigned, const char *, int, int, const void *, int);
IMPORT int WINAPI recvfrom(unsigned, char *, int, int, void *, int *);
IMPORT unsigned short WINAPI htons(unsigned short);
IMPORT int WINAPI setsockopt(unsigned, int, int, const char *, int);
typedef struct { short fam; unsigned short port; unsigned addr; char zero[8]; } NpAddr;
#define NP_MAGIC 0x4331464bu   /* v1.0.3 (protocol 3): lockstep packets travel inside the encrypted channel of spk_sec.h */   /* v57: 6 - builds before rb88 roll back differently, so they are reported as a different version */
#define NP_RING 2048
typedef struct { unsigned magic, cur, top, n; DWORD in[16]; unsigned barSeq, barFrame, csFrame, cs; DWORD seed; DWORD id; unsigned role; unsigned epoch, exitSeq, exitFrame, doneSeq, doneSum; char name[16]; } NpPkt;
/* v68: [Netplay] Secret (hex, from the join code). A host with a secret only accepts a player who sends it - or, with no secret sent, one on its own network (the empty-join-code way of finding a host). A joiner with a secret only listens to a host that sends it. Once a peer is chosen, packets from any other address or port are ignored. */
/* v1.0.3: the secure channel (spk_sec.h) over Windows CNG (secb_cng.h). Lockstep packets are channel 1, the rollback
 * library's packets channel 2 (it calls spk_net_seal / spk_net_open below from its own socket code). */
/* v1.0.4: load configuration with DependentLoadFlags = 0x800: the DLLs in this file's import table are taken from the
 * Windows system folder only. bcrypt.dll is in that table now instead of being looked up by name at run time. */
const struct { DWORD Size, TimeDateStamp; WORD Major, Minor; DWORD GlobalFlagsClear, GlobalFlagsSet, CsTimeout, DeCommitBlock, DeCommitTotal, LockPrefixTable, MaxAlloc, VmThreshold, HeapFlags, AffinityMask;
               WORD CSDVersion, DependentLoadFlags; DWORD EditList, SecurityCookie, SEHandlerTable, SEHandlerCount; } _load_config_used = { 72, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x800, 0, 0, 0, 0 };
static HMODULE secb_loadsys(const char *n) { typedef HMODULE (WINAPI *LLE_t)(const char *, HANDLE, DWORD); LLE_t f = (LLE_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryExA"); return f ? f(n, 0, 0x800) : 0; }
#define SECB_LOADSYS secb_loadsys
#include "secb_cng.h"
#include "spk_sec.h"
static Sec npSec; static int npSecOn; static DWORD npHelloAt; static unsigned npSecDrop;
int spk_net_seal(const char *in, int len, char *out) { return npSecOn ? sec_seal(&npSec, 2, (const unsigned char *)in, len, (unsigned char *)out) : -1; }
int spk_net_open(unsigned addr, unsigned short port, const char *in, int len, char *out) {
    int ol = 0; if (!npSecOn) return -1;
    return sec_recv(&npSec, 2, addr, port, GetTickCount(), (const unsigned char *)in, len, (unsigned char *)out, &ol, 0, 0) == SEC_DATA ? ol : -1;
}
static int np_is_lan(unsigned a) { unsigned b0 = a & 255, b1 = (a >> 8) & 255; return b0 == 10 || b0 == 127 || (b0 == 192 && b1 == 168) || (b0 == 172 && b1 >= 16 && b1 < 32) || (b0 == 169 && b1 == 254); }
static DWORD npId; static int npAuto;
static unsigned npSock = ~0u; static NpAddr npPeer; static int npHavePeer, npConn, npDead;
static DWORD npLoc[NP_RING], npRem[NP_RING]; static unsigned npCur, npLocTop, npRemTop, npPeerCur;
static unsigned npBarSeq, npBarFrame, npPeerBarSeq, npPeerBarFrame; static int npBarWait; static DWORD npBarT0; static unsigned npTagK, npTag, npPeerTagK, npPeerTag, npRoundNo; static int npBarKind;   /* 0 round start, 1 character select, 2 order select */
static unsigned npBarSeq_fwd(void) { return npBarSeq; }
static unsigned npCsFrame, npCsVal, npCsRing[64], npCsRingF[64], npDesync, npStallTicks, npVirt;
static HWND gameWnd;
static unsigned npPingPeerStamp, npPingPeerAt; static int npPingHave, npPingMs = -1;
/* v1.0.5: automatic input delay ([Netplay] AutoDelay=1 on the host). Once the two PCs are connected and the game runs at
 * speed, the host turns the measured ping into an input delay (and a rollback delay); both travel in every packet's role
 * field and the joiner uses them, so the two PCs never run different delays. Chosen once per connection.
 * The measurement is taken over windows of 64 replies. While the game loads, frames are long and every reply looks slow, so
 * a window only counts when most of its replies are close to its best one; replies far above the best (a hitch) are left out. */
static int npAutoDone, npPeerAuto, npAutoWins; static unsigned npPingN; static unsigned short npPw[64]; static int npPwN;
/* [Netplay] AutoDelayAdapt=1 (host): the measurement goes on after the first choice. When three steady windows in a row
 * call for other delays, the host announces them (npWantD / npWantR travel in the role field) and both PCs take them where
 * it cannot be felt: the rollback delay between rounds, the input delay at the next round start (at once in the menus
 * before the first round, and at once when rounds use rollback, because that delay then only acts outside rounds). */
static int npWantD, npWantR = -1, npCandD, npCandR, npCandRun;
static void np_auto_window(void); static void np_delay_take(int roundStart);
static char npPeerName[16]; static void np_names_set(void); static void np_hook_names(void);
static DWORD npSeed, npLastSend, npLastRecv; static int npPrevGate;
/* v59: parked deaths are timed in simulation frames during a rollback phase (the frame being simulated, replays included), so both PCs
 * really delete an object before the same frame. The tick counter used before also counted ticks spent waiting. */
static int npGg; static int npGg_fwd(void) { return npGg; } static unsigned rb_park_clock(void) { return (cfgNet && npGg) ? npSimF : rbFrame; }
static unsigned npRangeDrop;
static unsigned npEpoch, npGgF, npExitSeq, npExitFrame, npDoneSeq, npDoneSum, npPeerExitSeq, npPeerExitFrame, npPeerDoneSeq, npPeerDoneSum;
static unsigned np_parse_ip(const char *s) { unsigned a = 0, v = 0; int parts = 0; for (;; s++) { if (*s >= '0' && *s <= '9') v = v * 10 + (*s - '0'); else { a |= (v & 255) << (8 * parts); parts++; v = 0; if (!*s || parts == 4) break; } } return parts == 4 ? a : 0; }

static void np_init(void) {
    static int done; if (done) return; done = 1;
    HMODULE w = LoadLibraryA("ws2_32.dll"); typedef int (WINAPI *WS_t)(WORD, void *); WS_t f = (WS_t)GetProcAddress(w, "WSAStartup"); static unsigned char wd[512]; if (f) f(0x202, wd);
    if (!cfgNetEcho) {
#ifndef SPK_TEST
        if (!cfgNetSecret) { lgraw("netplay: no join code is set - netplay off (start the match from the launcher)"); np_status("nocode"); npDead = 1; return; }
#endif
#ifdef SPK_TEST
        if (GetPrivateProfileIntA("Debug", "NetPlain", 0, inipathG)) { lgraw("netplay: TEST - secure channel switched off (NetPlain=1), packets travel in the clear"); goto plain; }   /* to measure what the channel costs */
#endif
        if (!cng_init() || !sec_init(&npSec, cfgNetKey, cfgNet)) { lgraw("netplay: the Windows cryptography library is not available - netplay off"); np_status("nocrypto"); npDead = 1; return; }
        npSecOn = 1; spk_net_on = 1;
    }
#ifdef SPK_TEST
plain:
#endif
    np_hook_seed(1);
    { char b[96]; wsprintfA(b, "netplay: select-screen hooks %d/2 (character select, order select)", npMenuHooked); lgraw(b); }
    if (!cfgNetEcho) np_hook_names();
    if (!cfgNetEcho && cfgNetTrace) np_hook_gens();
    if (!cfgNetEcho && cfgNetRb) { npDecHooked = 1; np_hook_decisions(); }
    npSock = socket(2, 2, 17);
    NpAddr a; memset(&a, 0, sizeof a); a.fam = 2; a.port = htons((unsigned short)(cfgNetEcho ? cfgNetPort : cfgNetLocal)); if (cfgNetEcho) a.addr = 0x0100007f;
    if (npSock == ~0u || bind(npSock, &a, sizeof a) != 0) { lgraw("netplay: could not open the UDP port - netplay off"); npDead = 1; return; }
    unsigned long nb = 1; ioctlsocket(npSock, 0x8004667e, &nb);
    npSeed = GetTickCount() * 2654435761u | 1; npId = (npSeed ^ (DWORD)&npSeed ^ (GetTickCount() << 7)) | 1;
    if (cfgNet == 2) { memset(&npPeer, 0, sizeof npPeer); npPeer.fam = 2; npPeer.port = htons((unsigned short)cfgNetPort); npPeer.addr = np_parse_ip(cfgNetPeer); npHavePeer = 1;
        if (!npPeer.addr) { npPeer.addr = 0xffffffffu; npAuto = 1; int one = 1; setsockopt(npSock, 0xffff, 0x20, (const char *)&one, sizeof one); } }  /* no Peer: look for the host on the local network */
    npLocTop = npRemTop = (unsigned)cfgNetDelay;   /* frames 1..Delay have empty input on both sides */
    char b[160]; wsprintfA(b, "netplay: %s on UDP port %d, input delay %d frames%s%s", cfgNet == 1 ? "hosting" : "joining", cfgNetPort, cfgNetDelay, cfgNet == 2 ? ", host " : " - waiting for player 2", cfgNet == 2 ? (npAuto ? "(searching the local network)" : cfgNetPeer) : ""); lgraw(b);
}
/* Mode=test: an in-process stand-in for the other PC on 127.0.0.1 (port+1). It answers every packet with empty
 * player-2 input and mirrors the round-start line-up, so the host path can be exercised on one PC. */
static unsigned npEcho = ~0u;
static void np_echo_tick(void) {
    if (!cfgNetEcho) return;
    NpAddr host; memset(&host, 0, sizeof host); host.fam = 2; host.port = htons((unsigned short)cfgNetPort); host.addr = 0x0100007f;
    if (npEcho == ~0u) { npEcho = socket(2, 2, 17); NpAddr a; memset(&a, 0, sizeof a); a.fam = 2; a.port = htons((unsigned short)(cfgNetPort + 1)); a.addr = 0x0100007f; bind(npEcho, &a, sizeof a); unsigned long nb = 1; ioctlsocket(npEcho, 0x8004667e, &nb);
        NpPkt h; memset(&h, 0, sizeof h); h.magic = NP_MAGIC; h.top = (unsigned)cfgNetDelay; h.n = (unsigned)cfgNetDelay; h.id = 2; h.role = 2; sendto(npEcho, (const char *)&h, sizeof h, 0, &host, sizeof host); }
    for (int k = 0; k < 64; k++) {
        NpPkt p; NpAddr from; int fl = sizeof from;
        if (recvfrom(npEcho, (char *)&p, sizeof p, 0, &from, &fl) != (int)sizeof p) break;
        NpPkt r; memset(&r, 0, sizeof r); r.magic = NP_MAGIC; r.cur = p.top; r.top = p.top; r.n = p.top < 16 ? p.top : 16; r.barSeq = p.barSeq; r.barFrame = p.barFrame; r.csFrame = p.csFrame; r.cs = p.cs; r.id = npId + 2; r.role = 2; r.epoch = p.epoch;
        sendto(npEcho, (const char *)&r, sizeof r, 0, &host, sizeof host);
    }
}
/* one lockstep packet to the other PC: plain for the in-process stand-in of Mode=test (loopback only), sealed otherwise */
static void np_wire(const void *pkt, int len) {
    if (!npSecOn) { sendto(npSock, (const char *)pkt, len, 0, &npPeer, sizeof npPeer); return; }
    unsigned char w[sizeof(NpPkt) + SEC_OVERHEAD]; if (len < 0 || len > (int)sizeof(NpPkt)) return;
    int n = sec_seal(&npSec, 1, (const unsigned char *)pkt, len, w);
    if (n > 0) sendto(npSock, (const char *)w, n, 0, &npPeer, sizeof npPeer);
}
#ifdef SPK_TEST
static unsigned npLossRng = 0x7F4A7C15u; static unsigned npLossDropped;
static int np_lose(void) { if (cfgNetLoss <= 0) return 0; npLossRng ^= npLossRng << 13; npLossRng ^= npLossRng >> 17; npLossRng ^= npLossRng << 5; if ((int)(npLossRng % 100) < cfgNetLoss) { npLossDropped++; return 1; } return 0; }
#else
#define np_lose() 0
#endif
static void np_send(void) {
    if (!npHavePeer) return;
    if (npSecOn && !npSec.keyed) {   /* joiner, before the host has answered: say hello a few times a second (the host only ever answers) */
        DWORD now = GetTickCount();
        if (cfgNet == 2 && now - npHelloAt >= 150) { unsigned char h[SEC_HELLO_LEN]; npHelloAt = now; if (sec_hello_make(&npSec, 0, h)) sendto(npSock, (const char *)h, SEC_HELLO_LEN, 0, &npPeer, sizeof npPeer); }
        return;
    }
    NpPkt p; memset(&p, 0, sizeof p); p.magic = NP_MAGIC; p.cur = npCur; p.top = npLocTop;
    unsigned n = npLocTop < 16 ? npLocTop : 16; p.n = n;
    for (unsigned i = 0; i < n; i++) p.in[i] = npLoc[(npLocTop - n + 1 + i) % NP_RING];
    p.barSeq = npBarSeq; p.barFrame = npBarFrame; p.csFrame = npCsFrame; p.cs = npCsVal; p.seed = npSeed; p.id = npId; { int ar = cfgNet == 1 && npWantR >= 0 ? npWantR : cfgNetRbDelay, ad = cfgNet == 1 && npWantD > 0 ? npWantD : cfgNetDelay;   /* the host announces what it wants; that is what it uses, or will from the next round */
      p.role = (unsigned)cfgNet | (cfgNetRb ? 0x100u : 0) | ((unsigned)(ar & 15) << 12) | (cfgNetAuto && npAutoDone ? 0x200u : 0) | ((unsigned)(ad > 15 ? 15 : ad) << 16); }   /* v1.0.3: the rollback setting travels with every packet */
    memcpy(p.name, cfgNetName, 16);
    /* v1.0.3: ping for the on-screen line. The name is at most 12 characters, so its last three bytes are free: my clock
     * (4 ms units, 8 bits), the other PC's last clock value plus the time I held it, and a marker. Display only. */
    { DWORD now4 = GetTickCount() / 4; p.name[12] = 0; p.name[13] = (char)now4;
      if (npPingHave) { p.name[14] = (char)(npPingPeerStamp + (now4 - npPingPeerAt)); p.name[15] = (char)0xA5; } else { p.name[14] = 0; p.name[15] = (char)0x5A; } }
    p.epoch = npEpoch; p.exitSeq = npExitSeq; p.exitFrame = npExitFrame; p.doneSeq = npDoneSeq; p.doneSum = npDoneSum;
    npLastSend = GetTickCount();
    if (!np_lose()) np_wire(&p, sizeof p);
#ifdef SPK_TEST
    if (cfgNetFuzz > 0) {   /* test aid: [Debug] NetFuzz=N also sends damaged packets, about one per N real ones. Most are sealed properly, so they
                             * pass the channel and reach the parser behind it the way a hostile opponent's packets would */
        static unsigned fz = 0x9E3779B9u; fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5;
        if (fz % (unsigned)cfgNetFuzz == 0) { NpPkt q = p; unsigned char *b = (unsigned char *)&q; int mode = (int)((fz >> 8) % 5), len = (int)sizeof q;
            if (mode == 0) { for (int k = 0; k < 8; k++) { fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5; b[4 + fz % (sizeof q - 4)] = (unsigned char)(fz >> 9); } }
            else if (mode == 1) { for (unsigned i = 4; i < sizeof q; i++) { fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5; b[i] = (unsigned char)(fz >> 11); } q.id = p.id; q.role = p.role; if (fz & 0x10000) q.epoch = p.epoch; }
            else if (mode == 2) { q.cur = 0xfffffff0u + (fz & 15); q.top = fz; q.n = (fz >> 4) % 24; q.barFrame = ~0u; q.exitFrame = fz >> 3; q.csFrame = fz | 1; }
            else if (mode == 3) { len = (int)((fz >> 12) % sizeof q); }
            if (mode == 4) { unsigned char g[sizeof q + SEC_OVERHEAD]; int gl = 4 + (int)((fz >> 12) % (sizeof g - 4)); for (int i = 0; i < gl; i++) { fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5; g[i] = (unsigned char)(fz >> 7); }
                g[0] = 'S'; g[1] = (unsigned char)(1 + ((fz >> 3) & 1)); g[2] = 1; g[3] = (unsigned char)cfgNet; sendto(npSock, (const char *)g, gl, 0, &npPeer, sizeof npPeer); }   /* not sealed: must die at the channel */
            else np_wire(&q, len);
            npFuzzSent++;
            if (npFuzzSent % 500 == 1) { char lb[480]; wsprintfA(lb, "netfuzz: sent %u damaged lockstep and %u damaged rollback packets; this PC has dropped %u at the channel (bad tag %u, replay %u, stale %u, length %u) and %u after it", npFuzzSent, spk_ggpo_fuzz_sent, npSec.nBadTag + npSec.nReplay + npSec.nStale + npSec.nBadLen, npSec.nBadTag, npSec.nReplay, npSec.nStale, npSec.nBadLen, npSecDrop); lgraw(lb); } }
    }
#endif
}
static void np_pump(void) {
    np_echo_tick();
    for (int k = 0; k < 64; k++) {
        NpPkt p; NpAddr from; int fl = sizeof from; unsigned char raw[sizeof(NpPkt) + SEC_OVERHEAD + 16];
        int r = recvfrom(npSock, (char *)raw, sizeof raw, 0, &from, &fl);
        if (r <= 0) { if (r == 0) continue; break; }
        if (!npSecOn) { if (r != (int)sizeof p) continue; memcpy(&p, raw, sizeof p); }   /* Mode=test stand-in on 127.0.0.1 */
        else {
            /* builds before v1.0.3 sent their packet in the clear, starting "KF1": tell the player instead of timing out silently */
            if (r >= 4 && raw[0] == 'K' && raw[1] == 'F' && raw[2] == '1') { static int w; if (!w) { w = 1; lgraw("netplay: the other PC runs an older version of the mod - both players need the same version"); np_status("mismatch"); } continue; }
            unsigned char plain[sizeof raw], rep[SEC_HELLO_LEN]; int ol = 0, wantRep = 0;
            int t = sec_recv(&npSec, 1, from.addr, from.port, GetTickCount(), raw, r, plain, &ol, &wantRep, rep);
            if (t == SEC_VERSION) { static int w; if (!w) { w = 1; lgraw("netplay: the other PC runs a different version of the mod - both players need the same version"); np_status("mismatch"); } continue; }
            if (t == SEC_HELLO) { if (wantRep) sendto(npSock, (const char *)rep, SEC_HELLO_LEN, 0, &from, sizeof from);
                if (cfgNet == 2 && npAuto && !npConn) { npPeer = from; npAuto = 0; }
                continue; }
            if (t != SEC_DATA) { if (npSec.nHelloBad == 1 || npSec.nBadTag == 1) { static int w; if (!w && cfgNetFuzz <= 0) { w = 1; lgraw(cfgNet == 1 ? "netplay: ignored a player who did not have this match's join code" : "netplay: ignored a host that does not match the join code"); } } continue; }
            if (ol != (int)sizeof p) { npSecDrop++; continue; }
            memcpy(&p, plain, sizeof p);
        }
        if (p.magic != NP_MAGIC || p.n > 16 || p.id == npId) { npSecDrop++; continue; }
        /* v1.0.3: a verified packet still carries the other PC's word for every number in it. The counters and frame
         * numbers have to be ones an honest copy of the game could send: round counters at most a little ahead of ours, the
         * exit/done markers never ahead of the sender's own round counter, the newest input never behind the sender's frame
         * and at most the input delay ahead of it. Anything else is dropped whole (it used to be taken: a frame number of
         * 4 billion did no damage to memory - every index is reduced first - but it sat in the line-up logic). */
        if (p.barSeq > npBarSeq + 2 || p.exitSeq > p.barSeq || p.doneSeq > p.barSeq || p.top < p.cur || p.top - p.cur > 64) { npSecDrop++; npRangeDrop++; continue; }
        /* v1.0.3: the host's rollback setting is the match's setting. First real two-PC delay-mode match: rollback was on
         * on one PC and off on the other, so at round start one waited for a rollback session and the other for the next
         * lockstep frame - both frozen, both "connected". The joiner now takes the host's values (outside rounds only). */
        if (!cfgNetEcho && cfgNet == 2 && (p.role & 0xff) == 1 && !npGg && !npBarWait) {
            int hrb = (p.role >> 8) & 1, hd = (int)((p.role >> 12) & 15);
            if (hrb != cfgNetRb || (hrb && hd != cfgNetRbDelay)) { char b[160];
                wsprintfA(b, "netplay: using the host's setting - rollback %s%s (this PC was set to rollback %s)", hrb ? "on, input delay " : "off", hrb ? (hd == 0 ? "0" : hd == 1 ? "1" : hd == 2 ? "2" : hd == 3 ? "3" : "4+") : "", cfgNetRb ? "on" : "off"); lgraw(b);
                cfgNetRb = hrb; if (hrb) { cfgNetRbDelay = hd; static int hooked; if (!hooked && !npDecHooked) { hooked = 1; np_hook_decisions(); } } }
            { int hl = (int)((p.role >> 16) & 15);   /* v1.0.5: the host's input delay too (0 = an older host that does not send it) */
              npPeerAuto = (p.role >> 9) & 1;
              if (hl) { npWantD = hl; np_delay_take(0); } } }
        if (!cfgNetEcho && (p.role & 0xff) == (unsigned)cfgNet) { static int w; if (!w) { w = 1; lgraw(cfgNet == 1 ? "netplay: the other PC is also set to host - set one of them to Mode=join" : "netplay: the other PC is also set to join - set one of them to Mode=host"); } continue; }
        if (cfgNet == 1 && !npHavePeer) { npPeer = from; npHavePeer = 1; }
        if (npAuto && !npConn) { npPeer = from; npAuto = 0; }
        if (from.addr != npPeer.addr || (npConn && from.port != npPeer.port)) continue;
        if (!npConn) { npConn = 1; if (cfgNet == 2) npSeed = p.seed;
            char b[120]; wsprintfA(b, "netplay: connected to %u.%u.%u.%u - you are player %d", from.addr & 255, (from.addr >> 8) & 255, (from.addr >> 16) & 255, from.addr >> 24, cfgNet); lgraw(b); np_status("connected"); }
        npLastRecv = GetTickCount();
        if ((unsigned char)p.name[15] == 0xA5 || (unsigned char)p.name[15] == 0x5A) { DWORD now4 = GetTickCount() / 4;
            npPingPeerStamp = (unsigned char)p.name[13]; npPingPeerAt = now4; npPingHave = 1;
            if ((unsigned char)p.name[15] == 0xA5) { unsigned rtt = ((now4 - (unsigned char)p.name[14]) & 0xff) * 4 + (unsigned)cfgNetPingAdd; if (rtt > 1000) rtt = 1000;
                npPingMs = npPingMs < 0 ? (int)rtt : (npPingMs * 7 + (int)rtt + 4) / 8;
                npPingN++;
                if (cfgNetPingStep && npPingN > (unsigned)cfgNetPingStepAt) { rtt += (unsigned)cfgNetPingStep; if (rtt > 1000) rtt = 1000; }
                if (cfgNet == 1 && cfgNetAuto && (!npAutoDone || cfgNetAdapt) && !cfgNetEcho) { npPw[npPwN++] = (unsigned short)rtt; if (npPwN == 64) { np_auto_window(); npPwN = 0; } } } }
        if (!npPeerName[0] && p.name[0]) { char raw[17]; memcpy(raw, p.name, 16); raw[16] = 0; np_name_clean(npPeerName, raw); if (npPeerName[0]) { char b[80]; wsprintfA(b, "netplay: the other player is %s", npPeerName); lgraw(b); } np_names_set(); }
        if (p.exitSeq > npPeerExitSeq) { npPeerExitSeq = p.exitSeq; npPeerExitFrame = p.exitFrame; }
        if (p.doneSeq > npPeerDoneSeq) { npPeerDoneSeq = p.doneSeq; npPeerDoneSum = p.doneSum; }
        if (p.epoch != npEpoch) continue;   /* frame numbers restart after every rollback phase: ignore the other numbering */
        /* same numbering as ours: the other PC cannot have played a frame it had no input of ours for, and a new round-start
         * marker cannot name a frame the sender has not reached */
        if (p.cur > npLocTop + 32 || (p.barSeq > npPeerBarSeq && p.barFrame > p.cur)) { npSecDrop++; npRangeDrop++; continue; }
        if (p.cur > npPeerCur) npPeerCur = p.cur;
        if (p.top > npRemTop && p.top - p.n <= npRemTop) for (unsigned f = npRemTop + 1; f <= p.top; f++) npRem[f % NP_RING] = p.in[f - (p.top - p.n + 1)];
        if (p.top > npRemTop && p.top - p.n <= npRemTop) npRemTop = p.top;
        if (p.barSeq > npPeerBarSeq) { npPeerBarSeq = p.barSeq; npPeerBarFrame = p.barFrame; }
        if (p.csFrame & 0x40000000u) { npPeerTagK = p.csFrame; npPeerTag = p.cs; }   /* round-start team tag, see np_team_tag */
        else if (p.csFrame) { unsigned s = (p.csFrame / 32) % 64; if (npCsRingF[s] == p.csFrame && npCsRing[s] != p.cs) { npDesync++; if (npDesync <= 10) { char b[120]; wsprintfA(b, "netplay: DESYNC at frame %u (mine %08x, theirs %08x)", p.csFrame, npCsRing[s], p.cs); lgraw(b); } } }
    }
}
static void np_delay_take(int roundStart) {   /* both PCs: start using the delays the host announced, at a moment it cannot be felt */
    if (npGg || (npBarWait && !roundStart)) return;
    if (cfgNet == 1 && npWantR >= 0 && cfgNetRb && npWantR != cfgNetRbDelay) { char b[120]; wsprintfA(b, "netplay: rollback delay %d from the next round (was %d)", npWantR, cfgNetRbDelay); lgraw(b); cfgNetRbDelay = npWantR; }
    if (npWantD > 0 && npWantD != cfgNetDelay && (roundStart || npRoundNo == 0 || cfgNetRb)) {
        char b[140]; wsprintfA(b, cfgNet == 1 ? "netplay: input delay %d frames now in use (was %d)" : "netplay: using the host's input delay - %d frames (this PC was set to %d)", npWantD, cfgNetDelay); lgraw(b); cfgNetDelay = npWantD; }
}
static void np_auto_window(void) {
    unsigned mn = 0xffff, sum = 0, near = 0, used = 0; int ping, d, r, steady;
    for (int i = 0; i < 64; i++) if (npPw[i] < mn) mn = npPw[i];
    for (int i = 0; i < 64; i++) { if (npPw[i] <= mn + 34) near++; if (npPw[i] <= mn + 100) { sum += npPw[i]; used++; } }
    npAutoWins++; steady = near * 100 >= 60 * 64;
    ping = (int)(sum / (used ? used : 1));
    d = (ping / 2 + 4 + 16) / 17 + 1; if (d < 2) d = 2; if (d > 8) d = 8;                       /* delay mode: half the ping plus a margin, in frames */
    r = ping < 30 ? 1 : ping < 80 ? 2 : ping < 130 ? 3 : 4;                                     /* rollback: a small fixed delay, rollback covers the rest */
    if (npAutoDone) {                                                                           /* AutoDelayAdapt: watch for a lasting change */
        if (steady) { if (d == npWantD && r == npWantR) npCandRun = 0;
            else if (d == npCandD && r == npCandR) { if (++npCandRun >= 3) { char b[200];
                    wsprintfA(b, "netplay: automatic delay - ping is now %d ms (best %u): input delay %d frames (was %d)%s", ping, mn, d, npWantD, cfgNetRb ? (r == 1 ? ", rollback delay 1" : r == 2 ? ", rollback delay 2" : r == 3 ? ", rollback delay 3" : ", rollback delay 4") : ""); lgraw(b);
                    npWantD = d; npWantR = r; npCandRun = 0; } }
            else { npCandD = d; npCandR = r; npCandRun = 1; } }
        np_delay_take(0); return; }
    if (npAutoWins < 2 || (!steady && npAutoWins < 24) || npGg || npBarWait) return;             /* not yet: loading, or in the middle of a line-up */
    { char b[200]; wsprintfA(b, "netplay: automatic delay - ping %d ms (best %u, measured in window %d%s), input delay %d frames (was %d)%s", ping, mn, npAutoWins, steady ? "" : ", never steady", d, cfgNetDelay,
                             cfgNetRb ? (r == 1 ? ", rollback delay 1" : r == 2 ? ", rollback delay 2" : r == 3 ? ", rollback delay 3" : ", rollback delay 4") : ""); lgraw(b); }
    npWantD = d; npWantR = r; npAutoDone = 1; np_delay_take(0);
}
static unsigned np_state_sum(void) {
    unsigned h = *(volatile unsigned *)0x283de34;      /* round timer */
    rb_lock(); for (int i = 0; i < rbNObj; i++) if (rbTyp[i] == 1) { unsigned x = *(unsigned *)(rbObj[i] + 0xf4), y = *(unsigned *)(rbObj[i] + 0xf8); h += x * 31 + y * 131 + (x ^ (y >> 3)); } rb_unlock();
    return h;
}
/* every random source the game has: the C runtime rand (main thread) and the game's own three generators
 * (0x81f27c, 0x81f2a4, 0x814434: 8 words of state + index at +0x24, seeded by 0x558b40).
 * TODO rollback: these three are not in the snapshot yet (image offsets 0x41f27c-0x41f2cc, 0x414434-0x41445c) */
static void np_reseed(DWORD v) {
    typedef unsigned char *(*GetPtd_t)(void); unsigned char *ptd = ((GetPtd_t)0x5298db)(); if (ptd) *(DWORD *)(ptd + 0x14) = v;
    static const DWORD g[2] = {0x81f27c, 0x81f2a4};   /* v62: the third one (0x814434) only makes unique names for engine objects (0x5bee0c) - left alone, or everything made in one of the reseeded frames got the same name */
    typedef void (__fastcall *Seed_t)(void *, void *, DWORD);
    for (int i = 0; i < 2; i++) { DWORD sv = (v ^ (0x9e3779b9u * (i + 1))) | 1; ((Seed_t)0x558b40)((void *)g[i], 0, sv);
        *(DWORD *)(g[i] + 0x20) = (sv >> 4) % 0x2ab5245du;   /* v62: the generator (0x558c10) is multiply-with-carry: 8 words, carry at +0x20, index at +0x24. The game's seeder sets only the words, so without this the carry kept whatever the earlier draws left */
        *(DWORD *)(g[i] + 0x24) = 7; }
}
/* v61: inside a round the scripts' math.random (0x6a9090, generator 0x81f27c) and the C++ helper 0x6f8ad0 (generator 0x81f2a4)
 * start every simulated frame from a state that depends only on the shared seed, the round and the frame number. Reason: a
 * background script that draws numbers every few seconds runs on a timeline that began before the round and is one frame
 * off between the PCs whenever one of them reached the round start a frame later; with one running stream, everything
 * drawn after it would differ. Replayed frames get the same state again by construction. */
static void np_reseed_frame(DWORD base, DWORD frame) {
    DWORD v = (base ^ (frame * 0x9e3779b1u)) * 0x85ebca6bu; v ^= v >> 13; v *= 0xc2b2ae35u; v ^= v >> 16;
    static const DWORD g[2] = {0x81f27c, 0x81f2a4}; typedef void (__fastcall *Seed_t)(void *, void *, DWORD);
    for (int i = 0; i < 2; i++) { DWORD sv = (v ^ (0x9e3779b9u * (i + 1))) | 1; ((Seed_t)0x558b40)((void *)g[i], 0, sv); *(DWORD *)(g[i] + 0x20) = (sv >> 4) % 0x2ab5245du; *(DWORD *)(g[i] + 0x24) = 7; }
}
/* The game's scripts reseed the generators from the clock (script binding at 0x6c5cxx -> 0x6f8b20, and Lua
 * math.randomseed -> srand at 0x72df52). With two PCs that gives each its own numbers (different stage).
 * While connected, replace both with the shared value. */
static unsigned npSeedCalls, npInHash = 2166136261u;
static DWORD np_epoch_seed(void) { return (npSeed ^ ((npBarSeq + 1) * 0x85ebca6bu)) * 2654435761u; }
static DWORD np_epoch_seed_fwd(void) { return np_epoch_seed(); }
static void np_frame_seed(void) { np_reseed_frame(np_epoch_seed() ^ 0x5bd1e995u, npSimF); }
/* v37: a script can also reseed while the game is still held waiting for the other PC (loader threads keep
 * running). Those early reseeds get a fixed value and the thread is remembered, so that at lockstep frame 0
 * every such thread is given the shared seed too. */
static unsigned char *npEarlyPtd[8]; static int npEarlyN; static unsigned npEarlyCalls;
static void np_early(void) {
    typedef unsigned char *(*GetPtd_t)(void); unsigned char *ptd = ((GetPtd_t)0x5298db)(); npEarlyCalls++;
    if (!ptd) return; *(DWORD *)(ptd + 0x14) = 0x13572468u;
    for (int i = 0; i < npEarlyN; i++) if (npEarlyPtd[i] == ptd) return;
    if (npEarlyN < 8) npEarlyPtd[npEarlyN++] = ptd;
}
static void np_early_apply(void) { for (int i = 0; i < npEarlyN; i++) *(DWORD *)(npEarlyPtd[i] + 0x14) = npSeed ^ (0x7ed55d16u * (unsigned)(i + 1)); }
static void __cdecl np_seed_all(DWORD v) {
    if (npConn && !npDead) { npSeedCalls++; np_reseed(np_epoch_seed()); return; }
    if (cfgNet && !cfgNetEcho && !npDead) { np_early(); np_reseed(0x13572468u); return; }
    ((void (__cdecl *)(DWORD))0x6f8b20)(v);
}
static void __cdecl np_srand(DWORD v) {
    if (npConn && !npDead) { npSeedCalls++; typedef unsigned char *(*GetPtd_t)(void); unsigned char *ptd = ((GetPtd_t)0x5298db)(); if (ptd) *(DWORD *)(ptd + 0x14) = np_epoch_seed(); return; }
    if (cfgNet && !cfgNetEcho && !npDead) { np_early(); return; }
    ((void (__cdecl *)(DWORD))0x51ca66)(v);
}
static void np_hook_seed(int say) {   /* called at DLL load (so nothing is missed) and again at the first frame */
    static const DWORD site[2] = {0x6c5d33, 0x72df52}, tgt[2] = {0x6f8b20, 0x51ca66}; static int done[2]; void *fn[2] = {(void *)np_seed_all, (void *)np_srand};
    for (int k = 0; k < 2; k++) { unsigned char *p = (unsigned char *)site[k]; DWORD old;
        if (done[k] || !VirtualProtect(p, 5, 0x40, &old)) continue;        /* not mapped (some other process): leave it */
        if (p[0] == 0xE8 && (DWORD)(p + 5 + *(LONG *)(p + 1)) == tgt[k]) { *(LONG *)(p + 1) = (LONG)((unsigned char *)fn[k] - (p + 5)); done[k] = say ? 2 : 1; }
        VirtualProtect(p, 5, old, &old); }
    if (say) { char b[96]; wsprintfA(b, "netplay: shared random seed hooks %d/2 (%d of them already at load)", (done[0] != 0) + (done[1] != 0), (done[0] == 1) + (done[1] == 1)); lgraw(b); }
}
/* ---------- v1.0.3: the two PCs also meet when character select and order select open ----------
 * Menus run lockstep (both PCs feed the game the same buttons on the same frame numbers), but a screen opens when its data
 * has finished loading, and that takes a different number of frames on each PC. From then on the same press reached the
 * two games at different moments of the screen - first two-PC match: 16 frames apart, and the two PCs came out of order
 * select with a different fighter in front. The round-start barrier lined the frame numbers up again but could not undo that.
 *
 * Each of the two screens asks the game for its time limit once, when it opens (Lua: GetAvatarSelectUILimitTime 0x709170,
 * GetBattleOrderUILimitTime 0x708880). That call is the "screen is open" mark: the PC that gets there first holds its game
 * (the same barrier as at a round start) until the other one has made the same call, then both go on from the same frame
 * number at the same point of the screen. The two functions are swapped where the game registers them (the address
 * operands of two MOVs in its Lua registration code), at DLL load, before any Lua state exists. */
static volatile unsigned npMenuEv; static unsigned npMenuN[3], npMenuLast[3];
static void np_menu_event(int k);
static int __cdecl np_lua_avatar_limit(void *L) { int r = ((int (__cdecl *)(void *))0x709170)(L); np_menu_event(1); return r; }
static int __cdecl np_lua_order_limit(void *L) { int r = ((int (__cdecl *)(void *))0x708880)(L); np_menu_event(2); return r; }
static void np_hook_menu(void) {
    static const DWORD orig[2] = {0x709170, 0x708880}; void *fn[2] = {(void *)np_lua_avatar_limit, (void *)np_lua_order_limit};
    DWORD at[2] = {0x70e94d, 0x70e961};                    /* C7 85 disp32 imm32: mov dword [ebp+disp], imm */
    npMenuHooked = 0;
    for (int k = 0; k < 2; k++) { unsigned char *p = (unsigned char *)at[k]; DWORD old;
        if (p[0] != 0xC7 || p[1] != 0x85 || *(DWORD *)(p + 6) != orig[k]) continue;
        if (!VirtualProtect(p, 10, 0x40, &old)) continue;
        *(DWORD *)(p + 6) = (DWORD)fn[k]; VirtualProtect(p, 10, old, &old); npMenuHooked++; }
}
/* ---------- v33: rollback inside rounds ([Netplay] Rollback=1) ----------
 * Menus, loading and intros stay lockstep. When both PCs are lined up at a round start, a GGPO session takes over
 * (UDP port+1). The host picks the frame at which it ends (40 frames after its round gate drops) and tells the
 * joiner; both stop exactly there, wait until every input up to that frame has arrived (so the state is final),
 * confirm to each other, close the session and continue lockstep with frame numbers restarted (new epoch). */
extern int ggpo_last_confirmed;
static void np_park_hold(void) { for (int i = 0; i < rbParkN; i++) rbParkF[i]++; }   /* a tick without a game frame must not age parked deaths */
static void np_gg_abort(const char *why) { npGateOn = 0; la_end(); lgraw(why); np_trace_dump(npBarSeq); np_status("lost"); rb_gg_stop(); for (int i = 0; i < rbParkN; i++) rbParkF[i] = rbFrame; npGg = 0; npDead = 1; }
static void np_gg_begin(void) {
    GGPOSessionCallbacks cb; memset(&cb, 0, sizeof(cb));
    cb.begin_game = gg_begin; cb.save_game_state = gg_save; cb.load_game_state = gg_load; cb.log_game_state = gg_logstate;
    cb.free_buffer = gg_free; cb.advance_frame = gg_advance; cb.on_event = gg_event;
    la_begin();
    np_trace_reset(); npAddedF = ~0u; npDecF = 0; npDecWaits = 0; memset(npDg, 0, sizeof npDg); npGranted = 0; npGrantF = 0; npFrameConfirmed = 0; npGateOn = 1;
    { typedef BOOL (WINAPI *SE_t)(const char *, const char *); SE_t se = (SE_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetEnvironmentVariableA"); char dl[16]; wsprintfA(dl, "%d", cfgNetLat); if (se) se("ggpo.network.delay", cfgNetLat > 0 ? dl : 0); }
    ggpo_bind_addr = 0; ggpo_last_confirmed = -1; rbGgRunning = 0; rbGgAhead = 0; rbGgLost = 0; npGgF = 0; npHolding = 0; npHoldF = 0; npTsEvents = npTsAsked = npTsHeld = 0;
    GGPOErrorCode r = ggpo_start_session(&rbGg, &cb, "kof13climax", 2, sizeof(DWORD), (unsigned short)(cfgNetLocal + 1));
    if (r != GGPO_OK) { rbGg = 0; char b[96]; wsprintfA(b, "netplay: could not start the rollback session (%d) - back to local play", r); lgraw(b); npDead = 1; return; }
    for (int p = 0; p < 2; p++) {
        GGPOPlayer pl; memset(&pl, 0, sizeof(pl)); pl.size = sizeof(pl); pl.player_num = p + 1;
        if (p == cfgNet - 1) pl.type = GGPO_PLAYERTYPE_LOCAL;
        else { pl.type = GGPO_PLAYERTYPE_REMOTE; wsprintfA(pl.u.remote.ip_address, "%u.%u.%u.%u", npPeer.addr & 255, (npPeer.addr >> 8) & 255, (npPeer.addr >> 16) & 255, npPeer.addr >> 24); pl.u.remote.port = (unsigned short)(htons(npPeer.port) + 1); }
        ggpo_add_player(rbGg, &pl, &rbGgH[p]);
    }
    ggpo_set_frame_delay(rbGg, rbGgH[cfgNet - 1], cfgNetRbDelay);
    ggpo_set_disconnect_timeout(rbGg, 10000); ggpo_set_disconnect_notify_start(rbGg, 3000);
    for (int i = 0; i < rbParkN; i++) rbParkF[i] = 0;   /* v59: deaths parked before the phase: the park clock now starts at 0 */
    npGg = 1;
    char b[120]; wsprintfA(b, "netplay: round %u - rollback on (input delay %d)", npRoundNo, cfgNetRbDelay); lgraw(b);
}
static int np_round_bad(void) { return npDoneSum != npPeerDoneSum; }
static void np_gg_end(int gate) {
    np_pace_report(npBarSeq);
    { char b[160]; wsprintfA(b, "time sync: round %u - asked %u times to give back %u frames, gave back %u", npRoundNo, npTsEvents, npTsAsked, npTsHeld); lgraw(b); }
    { char b[520]; wsprintfA(b, "secure channel: %u packets verified, dropped %u bad tag, %u replayed, %u stale, %u wrong length, %u after decryption; receiver guards used %u times; test: %u lost on purpose (lockstep), %u (rollback), %u attack packets sent",
        npSec.nDataOk, npSec.nBadTag, npSec.nReplay, npSec.nStale, npSec.nBadLen, npSecDrop, spk_ggpo_guard_hits,
#ifdef SPK_TEST
        npLossDropped,
#else
        0u,
#endif
        spk_ggpo_loss_dropped, spk_ggpo_attack_sent); lgraw(b); }
    npGateOn = 0;
    if (laOn) { char b[240]; wsprintfA(b, "lua undo: %u saves, dirty pages per save avg %u max %u, save cost total %u max %u ticks, rewinds %u, failed %u, arena overflow allocs %u", laNCp, laNCp ? laSumDirty / laNCp : 0, laMaxDirty, laTCp, laTCpMax, laRewinds, laRewindFail, laFallback); lgraw(b); } la_end();
    np_trace_dump(npBarSeq);
    char b[280]; wsprintfA(b, "netplay: round %u - rollback off after %u frames: %u rollbacks so far, %u replayed frames, end state %s (mine %08x, theirs %08x), pending from %u, script told at %u, waits there %u", npRoundNo, npGgF, rbGgLoads, rbGgAdv, npDoneSum == npPeerDoneSum ? "matches" : "DIFFERS", npDoneSum, npPeerDoneSum, npDecF, npGrantF, npDecWaits); lgraw(b);
    if (npDoneSum != npPeerDoneSum) npDesync++;
    for (int i = 0; i < rbParkN; i++) rbParkF[i] = rbFrame;
    rb_gg_stop(); npGg = 0;
    np_reseed(npSeed ^ (npBarSeq * 0x51ed270bu) ^ 0x7f4a7c15u);
    /* lockstep starts over with fresh frame numbers */
    npEpoch++; npCur = 0; npPeerCur = 0; npLocTop = npRemTop = (unsigned)cfgNetDelay;
    for (unsigned i = 0; i <= (unsigned)cfgNetDelay; i++) npLoc[i % NP_RING] = npRem[i % NP_RING] = 0;
    npCsFrame = 0; npCsVal = 0; for (int i = 0; i < 64; i++) npCsRingF[i] = 0;
    npPrevGate = gate; npBarWait = 0;
}
static void np_gg_tick(void *app, int gate) {
    static DWORD lastKeep; DWORD now = GetTickCount();
    if (now - lastKeep > 50) { lastKeep = now; np_send(); }
    ggpo_idle(rbGg, 0);
    if (rbGgLost) { np_gg_abort("netplay: the rollback session lost the other player - back to local play"); return; }
    if (npGg == 2) {   /* stopped at the agreed frame: wait until it is final on both PCs */
        np_park_hold();
        if (npDoneSeq != npBarSeq && ggpo_last_confirmed >= (int)npExitFrame - 1) { npDoneSeq = npBarSeq; npDoneSum = np_state_sum(); np_send(); }
        if (npDoneSeq == npBarSeq && npPeerDoneSeq >= npBarSeq) np_gg_end(gate);
        else Sleep(1);
        return;
    }
    if (!rbGgRunning) { np_park_hold(); rbGgStall++; Sleep(1); return; }
    if (cfgNet == 1 && !gate && npExitSeq != npBarSeq && npGgF > 30) { npExitSeq = npBarSeq; npExitFrame = npGgF + 40; np_send(); }
    if (cfgNet == 2 && npPeerExitSeq == npBarSeq && npExitSeq != npBarSeq) { npExitSeq = npBarSeq; npExitFrame = npPeerExitFrame; }
    if (npExitSeq == npBarSeq && npGgF >= npExitFrame) {
        if (npGgF > npExitFrame) { np_gg_abort("netplay: ran past the agreed end of the rollback phase - back to local play"); return; }
        npGg = 2; np_park_hold(); return;
    }
    if (rbGgAhead > 0 && !npFixTs) { rbGgAhead--; np_park_hold(); rbGgStall++; Sleep(1); return; }   /* the old way (test builds can switch back to it to compare) */
    if (npHolding) {                                                                              /* giving one frame back: wait a frame's worth of time */
        if (qtick() - npHoldT0 < npQFreq / 60) { np_park_hold(); rbGgStall++; Sleep(1); return; }
        npHolding = 0; npHoldF = npGgF; npTsHeld++; fpsShift++; if (rbGgAhead > 0) rbGgAhead--; }
    else if (rbGgAhead > 0) { unsigned gap = rbGgAhead >= 6 ? 3 : rbGgAhead >= 3 ? 6 : 12;         /* far ahead: catch up sooner; a little ahead: hardly visible */
        if (npGgF - npHoldF >= gap) { npHolding = 1; npHoldT0 = qtick(); np_park_hold(); rbGgStall++; Sleep(1); return; } }
    DWORD raw = (rbNode && oButtons) ? oButtons(rbNode, 0) : 0;
    { static DWORD lastRaw; static int shown; if (raw != lastRaw && shown < 24) { shown++; char b[64]; wsprintfA(b, "netplay: my buttons now %08x", raw); lgraw(b); } lastRaw = raw; }
    if (cfgNetScript) raw = np_script(cfgNetScript, cfgNet, npGgF);   /* debug: P1 neutral, P2 taps the masked button every 2 s */
    unsigned ttick0 = qtick(), loads0 = rbGgLoads, adv0 = rbGgAdv;
    if (npAddedF != npGgF) { if (ggpo_add_local_input(rbGg, rbGgH[cfgNet - 1], &raw, sizeof(DWORD)) != GGPO_OK) { np_park_hold(); rbGgStall++; Sleep(1); return; } npAddedF = npGgF; }
    /* v46: while a round decision is pending or has been taken, simulate a frame only once every input for it is in
     * (see np_gate). The host ends the rollback phase 12 frames after the script was told yes. */
    npFrameConfirmed = 0;
    if (np_dec_pending()) { if (ggpo_last_confirmed < (int)npGgF) { np_park_hold(); npDecWaits++; Sleep(1); return; }
        npFrameConfirmed = 1; if (!npDecF) npDecF = npGgF;
        if (cfgNet == 1 && npGranted && npExitSeq != npBarSeq) { npExitSeq = npBarSeq; npExitFrame = npGgF + 12; np_send(); } }
    DWORD in[2] = {0, 0}; int disc = 0;
    if (ggpo_synchronize_input(rbGg, in, sizeof(in), &disc) != GGPO_OK) { np_park_hold(); rbGgStall++; Sleep(1); return; }
    rbGgIn[0] = in[0]; rbGgIn[1] = in[1];
    if (npSimF < NPT_MAX) { npTr[npSimF].in0 = in[0]; npTr[npSimF].in1 = in[1]; } npSimF++;
    np_frame_seed();
    npInSim = 1; rbGgFeeding = 1; rb_node_update(); rbGgFeeding = 0;
    rb_call_frame(app); npInSim = 0;
    np_hp_rec(npSimF - 1, 0);
    ggpo_advance_frame(rbGg);
    { unsigned t = qtick() - ttick0, d = rbGgAdv - adv0; npTTick += t; npNTick++; if (t > npTTickMax) npTTickMax = t; if (rbGgLoads != loads0) npDepthHist[d > 16 ? 16 : d ? d : 1]++; }
    npGgF++; np_pace_tick();
    if (cfgNetHitchMs > 0 && npGgF % 900 == 450) Sleep((DWORD)cfgNetHitchMs);   /* test build: this copy hangs for a moment every 15 seconds, like a PC with a background hiccup */
    if ((npGgF % 300) == 0 && luaHooked) { static unsigned la, lf, lg; char b[200]; wsprintfA(b, "lua: live %u KB in %u blocks (peak %u KB, biggest block %u KB); last 300 frames: %u allocs, %u frees, %u resizes", luaLive >> 10, luaBlocks, luaPeak >> 10, luaBigBlk >> 10, luaAllocs - la, luaFrees - lf, luaGrows - lg); lgraw(b); la = luaAllocs; lf = luaFrees; lg = luaGrows; }
    if ((npGgF % 600) == 0) { char b[160]; wsprintfA(b, "netplay: rollback frame %u, rollbacks %u, replayed frames %u, waits %u", npGgF, rbGgLoads, rbGgAdv, rbGgStall); lgraw(b); }
}
/* the game's status label ("CHALLENGER" above each life bar) is set in 0x706f00(this, side) by
 *   push "CHALLENGER" ... call 0x420ed0      at 0x707333 and 0x70734f
 * Those two calls go through this stub, which swaps in the player's name for that side when there is one. */
const char *npNamePtr[2] __attribute__((used));
void np_name_stub(void);
__asm__(".globl _np_name_stub\n_np_name_stub:\n movl 8(%ebp), %eax\n cmpl $1, %eax\n ja 1f\n movl _npNamePtr(,%eax,4), %eax\n testl %eax, %eax\n jz 1f\n movl %eax, 4(%esp)\n1: movl $0x420ed0, %eax\n jmp *%eax\n");
static void np_names_set(void) {
    const char *mine = cfgNetName[0] ? cfgNetName : 0, *theirs = npPeerName[0] ? npPeerName : 0;
    npNamePtr[0] = cfgNet == 1 ? mine : theirs; npNamePtr[1] = cfgNet == 1 ? theirs : mine;
}
/* v65: stage picker. The scripts tell the game which background to load through the binding MemoryBattleBgName (0x70b9c0),
 * which calls BattleProfile::setBgName (0x418aa0) at 0x70b9eb. [Game] Stage=bg0a forces that stage, Stage=cycle walks through
 * bg00, bg01 ... one per match (first one from StageFirst, hex), anything else leaves the game's own pick. Both PCs must use the same value. */
static unsigned stageMax = 0x1c; static char stageBuf[8];
/* v66: forcing the name at setBgName was wrong - the script keeps its own copy for the scenery and the music, and the game
 * stopped with a disc read error after the match. The script picks the stage with math.random(count) (binding 0x6a9090,
 * which first calls 0x6f8a30 at 0x6a9096). Stage=cycle answers that one draw with 1, 2, 3 ... instead, one step per match;
 * Stage=<number> always answers with that number. setBgName is only watched, to log which stage came out. */
static int stRing[8][3]; static unsigned stRingN;
static DWORD np_epoch_seed_fwd(void);
float npRandForceVal; static int stageLastN, stageLastK = -1; static int npGg_fwd(void);
int __cdecl np_rand_pick(void *L) {
    if (!cfgStage[0] || (cfgStage[0] | 32) == 'l' || npGg_fwd()) return -1;
    { int top = ((int (__cdecl *)(void *))0x6c30b0)(L); int a1 = top >= 1 ? ((int (__cdecl *)(void *, int))0x6c2870)(L, 1) : 0, a2 = top >= 2 ? ((int (__cdecl *)(void *, int))0x6c2870)(L, 2) : 0;
      stRing[stRingN % 8][0] = top; stRing[stRingN % 8][1] = a1; stRing[stRingN % 8][2] = a2; stRingN++; }
    if (((int (__cdecl *)(void *))0x6c30b0)(L) != 1) return -1;
    int n = ((int (__cdecl *)(void *, int))0x6c2870)(L, 1); if (n < 15 || n > 40) return -1;
    int k = (cfgStage[0] | 32) == 'c' ? (int)(stageIdx % (unsigned)n) : 0;
    if (cfgStage[0] >= '0' && cfgStage[0] <= '9') { k = 0; for (int i = 0; cfgStage[i] >= '0' && cfgStage[i] <= '9'; i++) k = k * 10 + (cfgStage[i] - '0'); k = k > 0 ? (k - 1) % n : 0; }
    npRandForceVal = ((float)k + 0.5f) / (float)n; stageLastN = n; stageLastK = k;
    return k;
}
const char *__cdecl np_stage_pick(const char *orig) {
    char b[260]; wsprintfA(b, "stage: \"%s\" (pick %d of %d%s)", orig ? orig : "(null)", stageLastK + 1, stageLastN, stageLastK >= 0 ? ", forced" : ", game's own"); lgraw(b);
    { int o = wsprintfA(b, "stage: last random calls (args, a1, a2), newest last:"); for (unsigned i = stRingN > 8 ? stRingN - 8 : 0; i < stRingN; i++) o += wsprintfA(b + o, " (%d,%d,%d)", stRing[i % 8][0], stRing[i % 8][1], stRing[i % 8][2]); lgraw(b); }
    { typedef unsigned char *(*GetPtd_t)(void); unsigned char *ptd = ((GetPtd_t)0x5298db)(); DWORD es = np_epoch_seed_fwd();
      wsprintfA(b, "stage: at the pick - C rand state %08x (frame started at %08x), generator positions %u %u %u (7 = untouched)", ptd ? *(DWORD *)(ptd + 0x14) : 0, es, *(DWORD *)(0x81f27c + 0x24), *(DWORD *)(0x81f2a4 + 0x24), *(DWORD *)(0x814434 + 0x24)); lgraw(b); }
    if (stageLastK >= 0) stageIdx++; stageLastK = -1;
    return orig;
}
/* the standard Lua math.random (0x72df60) draws from the C runtime rand() at 0x72df66 and scales by 1/32768 */
int __cdecl np_rand_pick2(void *L) { int k = np_rand_pick(L); return k < 0 ? -1 : (k * 32768 + 16384) / stageLastN; }
void np_rand_stub2(void);
__asm__(".globl _np_rand_stub2\n_np_rand_stub2:\n pushl 8(%ebp)\n calll _np_rand_pick2\n addl $4, %esp\n testl %eax, %eax\n js 1f\n ret\n1: movl $0x51ca78, %eax\n jmp *%eax\n");
/* third copy of random(n), the one the round-flow scripts use: binding 0x6c5d50, draw at 0x6c5d56 from generator 0x81f2a4 */
void np_rand_stub3(void);
__asm__(".globl _np_rand_stub3\n_np_rand_stub3:\n pushl 8(%ebp)\n calll _np_rand_pick\n addl $4, %esp\n testl %eax, %eax\n js 1f\n flds _npRandForceVal\n ret\n1: movl $0x6f8bd0, %eax\n jmp *%eax\n");
void np_rand_stub(void);
__asm__(".globl _np_rand_stub\n_np_rand_stub:\n pushl 8(%ebp)\n calll _np_rand_pick\n addl $4, %esp\n testl %eax, %eax\n js 1f\n flds _npRandForceVal\n ret\n1: movl $0x6f8a30, %eax\n jmp *%eax\n");
void np_stage_stub(void);
__asm__(".globl _np_stage_stub\n_np_stage_stub:\n pushl %ecx\n pushl 8(%esp)\n calll _np_stage_pick\n addl $4, %esp\n popl %ecx\n movl %eax, 4(%esp)\n movl $0x418aa0, %eax\n jmp *%eax\n");
static void np_hook_stage(void) {
    unsigned char *p = (unsigned char *)0x70b9eb; DWORD old; int ok = 0;
    if (VirtualProtect(p, 5, 0x40, &old)) { if (p[0] == 0xE8 && (DWORD)(p + 5 + *(LONG *)(p + 1)) == 0x418aa0) { *(LONG *)(p + 1) = (LONG)((unsigned char *)np_stage_stub - (p + 5)); ok = 1; } VirtualProtect(p, 5, old, &old); }
    p = (unsigned char *)0x6a9096;
    if (VirtualProtect(p, 5, 0x40, &old)) { if (p[0] == 0xE8 && (DWORD)(p + 5 + *(LONG *)(p + 1)) == 0x6f8a30) { *(LONG *)(p + 1) = (LONG)((unsigned char *)np_rand_stub - (p + 5)); ok++; } VirtualProtect(p, 5, old, &old); }
    p = (unsigned char *)0x6c5d56;
    if (VirtualProtect(p, 5, 0x40, &old)) { if (p[0] == 0xE8 && (DWORD)(p + 5 + *(LONG *)(p + 1)) == 0x6f8bd0) { *(LONG *)(p + 1) = (LONG)((unsigned char *)np_rand_stub3 - (p + 5)); ok++; } VirtualProtect(p, 5, old, &old); }
    p = (unsigned char *)0x72df66;
    if (VirtualProtect(p, 5, 0x40, &old)) { if (p[0] == 0xE8 && (DWORD)(p + 5 + *(LONG *)(p + 1)) == 0x51ca78) { *(LONG *)(p + 1) = (LONG)((unsigned char *)np_rand_stub2 - (p + 5)); ok++; } VirtualProtect(p, 5, old, &old); }
    char b[96]; wsprintfA(b, "stage: picker hooks %d/3, Stage=%s", ok, cfgStage[0] ? cfgStage : "(game's choice)"); lgraw(b);
}
static void np_hook_names(void) {
    static const DWORD site[2] = {0x707333, 0x70734f}; int ok = 0;
    for (int k = 0; k < 2; k++) { unsigned char *p = (unsigned char *)site[k]; DWORD old;
        if (!VirtualProtect(p, 5, 0x40, &old)) continue;
        if (p[0] == 0xE8 && (DWORD)(p + 5 + *(LONG *)(p + 1)) == 0x420ed0) { *(LONG *)(p + 1) = (LONG)((unsigned char *)np_name_stub - (p + 5)); ok++; }
        VirtualProtect(p, 5, old, &old); }
    char b[96]; wsprintfA(b, "netplay: name label hooks %d/2, my name \"%s\"", ok, cfgNetName); lgraw(b);
}
/* returns 1 when it handled this tick (ran the frame or stalled), 0 for normal local play */
/* v67: the two PCs reach a round start a few frames apart (loading). The one that is behind keeps simulating until it gets
 * there, and in those frames it is fed the other side's first in-round inputs - the other PC never simulates them. Game state
 * ends up the same, the fighters' command histories do not: with a 6-frame gap a held "forward" became forward, release,
 * forward = a dash on one PC and a walk on the other (round 3 on bg1c, twice). When the line-up completes both PCs now empty
 * the command history rings and the pressed/previous button words, so the round starts from the same input past. */
static void np_hist_clear(void) {
    int n4 = 0, n5 = 0;
    for (int i = 0; i < rbNObj; i++) {
        if (rbTyp[i] != 1) continue;                                           /* PlayerController: history at +0x4c, input object at +0x28 */
        unsigned char *h = *(unsigned char **)(rbObj[i] + 0x4c), *in = *(unsigned char **)(rbObj[i] + 0x28);
        if (h) { memset(h + 4, 0, 0x4000); n4++; }                             /* ring entries only; refcount and ring head stay */
        if (in) { memset(in + 0x10, 0, 9); n5++; }
    }
    char b[96]; wsprintfA(b, "netplay: round start - input history cleared (%d rings, %d input objects)", n4, n5); lgraw(b);
}
/* v1.0.3: which fighters each side has, in which order, as the game itself reports it (Lua TeamMemberSelectedNo(side, slot):
 * singleton 0x709700, getter 0x708260 with value -1). Both PCs send a hash of the six numbers with their round-start
 * (and of the six fighter numbers, GetPlayerSelectCharacter) with their round-start
 * line-up; if the two differ the PCs are about to play two different matches, and the match is stopped with a clear
 * message instead (the select-screen line-up above is what should keep that from happening). */
static unsigned np_team_tag(char *txt) {
    void *t = ((void *(__cdecl *)(void))0x709700)(); unsigned h = 2166136261u; int o = 0;
    for (int side = 0; side < 2; side++) for (int slot = 0; slot < 3; slot++) {
        int v = t ? ((int (__fastcall *)(void *, void *, int, int, int))0x708260)(t, 0, side, slot, -1) : -2;
        int c = t ? ((int (__fastcall *)(void *, void *, int, int))0x418580)(t, 0, side, slot) : -2;   /* Lua GetPlayerSelectCharacter(side, slot) */
        h = (h ^ (unsigned)v) * 16777619u; h = (h ^ (unsigned)c) * 16777619u;
        if (txt) o += wsprintfA(txt + o, "%s%d:%d", slot ? " " : side ? " / P2 " : "P1 ", v, c); }
    return h;
}
static void np_menu_event(int k) {
    if (!cfgNet || npDead || !npConn || npGg) return;
    unsigned f = npCur; int fresh = !npMenuN[k] || f - npMenuLast[k] > 300;   /* "opened": first call, or first after 5 s without one */
    npMenuLast[k] = f; npMenuN[k]++;
    if (fresh || npMenuN[k] <= 6) { char b[140]; wsprintfA(b, "netplay: %s select asked for its time limit at frame %u (call %u%s)", k == 1 ? "character" : "order", f, npMenuN[k], fresh ? ", screen opening" : ""); lgraw(b); }
    if (fresh && !cfgNetNoMenuBar) npMenuEv = (unsigned)k;   /* NetNoMenuBarrier=1 (test builds): the pre-fix behaviour, for comparison */
}
static int np_frame(void *app, int gate) {
    np_init();
    if (npDead) return 0;
    np_pump();
    /* v35: do not run a single game frame until the other PC is there. Before this the host played on alone
     * (title, coin, character select) and the joiner came in at a different point of the menus. */
    if (!npConn) { static int said; np_echo_tick(); if (GetTickCount() - npLastSend > 200) np_send();
        if (!said) { said = 1; lgraw("netplay: game held at its first frame until the other player connects"); np_status("waiting"); }
        { static DWORD lastDraw; DWORD now = GetTickCount();            /* v41: nothing is being presented while held, so plain GDI text on the window stays visible */
          if (gameWnd && now - lastDraw > 250) { lastDraw = now; void *dc = GetDC(gameWnd); RECT r; 
            if (dc && GetClientRect(gameWnd, &r)) { const char *l1 = cfgNet == 1 ? "Waiting for player 2..." : "Looking for the host...", *l2 = "Shift+F12 closes the game"; LONG sz[2];
                FillRect(dc, &r, GetStockObject(4)); SetBkColor(dc, 0); SelectObject(dc, GetStockObject(17));
                int n1 = 0, n2 = 0; while (l1[n1]) n1++; while (l2[n2]) n2++;
                SetTextColor(dc, 0xFFFFFF); sz[0] = sz[1] = 0; GetTextExtentPoint32A(dc, l1, n1, sz); TextOutA(dc, (r.right - sz[0]) / 2, r.bottom / 2 - 20, l1, n1);
                SetTextColor(dc, 0x909090); sz[0] = sz[1] = 0; GetTextExtentPoint32A(dc, l2, n2, sz); TextOutA(dc, (r.right - sz[0]) / 2, r.bottom / 2 + 8, l2, n2); }
            if (dc) ReleaseDC(gameWnd, dc); } }
        Sleep(5); return 1; }
    DWORD now = GetTickCount();
    if (now - npLastRecv > 45000) { lgraw("netplay: lost the other player (no data for 45 s) - back to local play"); np_status("lost"); npDead = 1; return 0; }
    if (npGg) { np_gg_tick(app, gate); return 1; }
    if (npCur == 0 && npEpoch == 0) { np_reseed(npSeed); np_early_apply(); }
    /* round-start barrier */
    if (gate && !npPrevGate && !npBarWait) { npBarSeq++; npBarFrame = npCur; npBarWait = 1; npBarT0 = now; npRoundF0 = npCur + 3; npBarKind = 0; npMenuEv = 0; npRoundNo++;
        { char t[96], b[160]; npTag = np_team_tag(t);
#ifdef SPK_TEST
          if (GetPrivateProfileIntA("Debug", "NetTeamFlip", 0, inipathG)) npTag ^= 1;   /* test: pretend this copy came out of order select differently */
#endif
          npTagK = 0x40000000u | (npBarSeq << 5); npCsFrame = npTagK; npCsVal = npTag; wsprintfA(b, "netplay: round %u teams as this PC has them (order:fighter): %s (tag %08x)", npRoundNo, t, npTag); lgraw(b); } }
    /* character select / order select has just opened on this PC: meet the other PC here too */
    if (npMenuEv && !gate && !npBarWait) { npBarKind = (int)npMenuEv; npMenuEv = 0; npBarSeq++; npBarFrame = npCur; npBarWait = 1; npBarT0 = now; }
    npPrevGate = gate;
    DWORD raw = (rbNode && oButtons && !npBarWait) ? oButtons(rbNode, 0) : 0;
    { static DWORD lastRaw; static int shown; if (raw != lastRaw && shown < 24) { shown++; char b[64]; wsprintfA(b, "netplay: my buttons now %08x", raw); lgraw(b); } lastRaw = raw; }
    if (cfgNetScript) {   /* debug: hands-free. Outside rounds tap Start and the action button to get through the menus; in rounds P2 taps it every 2 s */
        unsigned sf = npCur + 3; raw = 0;
        if (!gate) { if (sf > 600 && (sf % 90) < 3) raw |= cfgNetScriptStart; if (sf > 600 && ((sf + 40) % 45) < 3) raw |= cfgNetScriptMask; }
        else raw = np_script(cfgNetScript, cfgNet, sf - npRoundF0); }
    while (npLocTop < npCur + 1 + (unsigned)cfgNetDelay) { npLocTop++; npLoc[npLocTop % NP_RING] = raw; }
    np_send();
    if (npBarWait) {
        for (int spin = 0; spin < 12 && npBarWait; spin++) {
            if (npPeerBarSeq >= npBarSeq) {
                unsigned target = npPeerBarFrame > npBarFrame ? npPeerBarFrame : npBarFrame;
                if (npCur >= target && npBarKind) { npBarWait = 0;
                    char b[140]; wsprintfA(b, "netplay: %s select lined up at frame %u (I arrived at %u, other PC at %u)", npBarKind == 1 ? "character" : "order", npCur, npBarFrame, npPeerBarFrame); lgraw(b); break; }
                if (npCur >= target && npPeerTagK == npTagK && npPeerTag != npTag) { npBarWait = 0;
                    char b[200]; wsprintfA(b, "netplay: STOPPED - the two PCs have different teams or a different order for round %u (mine %08x, theirs %08x). Back to local play; start the match again.", npRoundNo, npTag, npPeerTag); lgraw(b);
                    np_status("teams"); npDead = 1; return 0; }
                if (npCur >= target) { npBarWait = 0;
                    np_reseed(npSeed ^ (npBarSeq * 0x9e3779b9u));
                    char b[120]; wsprintfA(b, "netplay: round start %u lined up at frame %u (I arrived at %u, other PC at %u)", npRoundNo, npCur, npBarFrame, npPeerBarFrame); lgraw(b); np_hist_clear(); np_delay_take(1); if (cfgNetRb) np_gg_begin(); break; }
                if (npRemTop >= npCur + 1) { npCur++; npVirt++; while (npLocTop < npCur + 1 + (unsigned)cfgNetDelay) { npLocTop++; npLoc[npLocTop % NP_RING] = 0; } np_send(); continue; }
            } else if (npPeerCur > npCur && npRemTop >= npCur + 1) { npCur++; npVirt++; while (npLocTop < npCur + 1 + (unsigned)cfgNetDelay) { npLocTop++; npLoc[npLocTop % NP_RING] = 0; } np_send(); continue; }
            if (GetTickCount() - npBarT0 > 20000) { lgraw(npBarKind ? "netplay: select-screen line-up timed out - continuing without it" : "netplay: round-start line-up timed out - continuing without it"); npBarWait = 0; break; }
            Sleep(1); np_pump();
        }
        if (npBarWait || npGg) return 1;
    }
    unsigned f = npCur + 1;
    for (int spin = 0; spin < 12 && npRemTop < f; spin++) { Sleep(1); np_pump(); if ((spin & 3) == 3) np_send(); }
    if (npRemTop < f) { npStallTicks++; return 1; }
    DWORD mine = npLoc[f % NP_RING], theirs = npRem[f % NP_RING];
    rbGgIn[0] = cfgNet == 1 ? mine : theirs; rbGgIn[1] = cfgNet == 1 ? theirs : mine;
    /* outside a round the two PCs are not frame-exact (menus, loading), so anything random picked there (the stage)
     * must not depend on history: start every such frame from the same rand state, changing once per round */
    if (!gate) np_reseed(np_epoch_seed()); else np_reseed_frame(np_epoch_seed(), f);
    npInHash = (npInHash ^ rbGgIn[0]) * 16777619u; npInHash = (npInHash ^ rbGgIn[1] ^ (gate ? 0x80000000u : 0)) * 16777619u;   /* v36 diagnostic: everything fed to the game so far */
#ifdef SPK_TEST
    /* [Debug] NetMenuSkew=N: this copy's game misses N lockstep frames twice in the menus (before character select and
     * before order select), which is what a slower-loading PC looks like: its screens open N frames later */
    if (cfgNetSkew > 0 && !gate && npEpoch == 0 && ((f >= 300 && f < 300 + (unsigned)cfgNetSkew) || (f >= 900 && f < 900 + (unsigned)cfgNetSkew))) { npCur = f; return 1; }
#endif
    rbGgFeeding = 1; rb_node_update(); rbGgFeeding = 0;
    rb_call_frame(app);
    npCur = f;
    if (gate && (f % 32) == 0) { unsigned s = (f / 32) % 64; npCsRing[s] = np_state_sum(); npCsRingF[s] = f; npCsFrame = f; npCsVal = npCsRing[s]; }
    if ((f % 600) == 0) { char b[160]; wsprintfA(b, "netplay: frame %u, other PC at %u, waits %u, line-up frames %u, desyncs %u, script reseeds %u (+%u early on %d threads), inputs %08x, seed %08x, objects %d", f, npPeerCur, npStallTicks, npVirt, npDesync, npSeedCalls, npEarlyCalls, npEarlyN, npInHash, npSeed, rbNObj); lgraw(b); }
    return 1;
}

/* frame entry: every call of the game's frame function (0x6d55e0) from the main loop comes here */
/* v38: the arcade "InputDelay" operator setting (GameConfig object at 0x28320d8, bool at +0xc; saved encrypted in
 * sv\). With it on, the command tables use their wider "ToVewlix" windows (loader at 0x704d07). Log what the
 * cabinet has, and force it when the ini asks. */
static void indelay_tick(void) {
    static int last = -2; static unsigned n; unsigned char *b = (unsigned char *)0x28320e4;
    if (!(*(DWORD *)0x283b680 & 1)) return;            /* config object not built yet */
    int saved = *b;
    if (cfgInDelay >= 0 && saved != cfgInDelay) *b = (unsigned char)cfgInDelay;
    if ((saved != last || n == 600) && (n < 100000)) { char t[120]; wsprintfA(t, "input delay setting: game has %d, ini asks %d, now %d (frame %u)", saved, cfgInDelay, *b, n); lgraw(t); last = saved; }
    n++;
}
void __cdecl rb_frame(void *app) {
    indelay_tick();
    rbApp = app;
    { static int ptdDone; if (!ptdDone) { ptdDone = 1; typedef unsigned char *(*GetPtd_t)(void); unsigned char *ptd = ((GetPtd_t)0x5298db)(); if (ptd) rb_add(ptd, 6);
        char b[64]; wsprintfA(b, "rollback: main-thread rand state at %08x", (DWORD)(ptd ? ptd + 0x14 : 0)); lgraw(b); } }
    rbFrame++; rbFrameG = rbFrame;
    int pcs = 0; rb_lock(); for (int i = 0; i < rbNObj; i++) pcs += rbTyp[i] == 1; rb_unlock();
    /* only during a running round: BattleProfile (0x283db60) +0x2ed = round timer counting down */
    { static unsigned offFor;
      int on = *(volatile unsigned char *)0x283de4d || *(volatile unsigned char *)0x81f63f || *(volatile unsigned *)0x81f644;  /* timer counting, or a weak pause (super freeze) */
      if (on) offFor = 0; else if (offFor < 100000) offFor++;
      if (offFor > 20) pcs = 0; }  /* timer pauses briefly during supers etc: keep battle mode through short pauses */
    if ((rbFrame % 600) == 0) { int c[RB_NT] = {0}; rb_lock(); for (int i = 0; i < rbNObj; i++) c[rbTyp[i]]++; rb_unlock(); char b[200]; wsprintfA(b, "rollback: f%u tracking %d AnimObj, %d PlayerController, %d CollisionProxy; input reads live %u, replay hit %u miss %u; P1 %08x P2 %08x", rbFrame, c[0], c[1], c[2], rbInLive, rbInHit, rbInMiss, rbIn[(rbFrame - 1) % RB_RING][0], rbIn[(rbFrame - 1) % RB_RING][1]); lgraw(b); rbInLive = rbInHit = rbInMiss = 0;
        wsprintfA(b, "rollback:   deaths parked %u, reaped %u, revived %u, zombies removed %u, parked now %d, lost %u", rbParked, rbReaped, rbRevived, rbZombies, rbParkN, rbParkLost); lgraw(b);
        if (cfgRbGgpo) { wsprintfA(b, "rollback:   GGPO %s: saves %u, loads %u, replayed frames %u, sync errors %u, container restores %u", rbGg ? "active" : "idle", rbGgSaves, rbGgLoads, rbGgAdv, rbGgErr, rbExtraFix); lgraw(b); } }
    rbParkOn = pcs >= 2 || (cfgNet && npGg);
    rb_park_reap(!rbParkOn);
    if (cfgNet && np_frame(app, pcs >= 2)) return;
    if (cfgRbGgpo) {
        if (pcs >= 2 && !rbGg) rb_gg_start();
        if (pcs < 2 && rbGg) rb_gg_stop();
        if (rbGg) { rb_gg_frame(app); return; }
    }
    int req = rbReq; rbReq = 0;
    if (req == 1) { rb_save(); rbSaveFrame = rbFrame; }
    else if (req == 2) { rb_load(); }
    else if (req == 3 && rbHave) rb_resim(0, 0, rbFrame - rbSaveFrame);
    else if (cfgRbSync > 0 && pcs >= 2) {
        unsigned ph = rbFrame % (unsigned)(cfgRbSync + 1);
        if (ph == 0) { rbQuiet = 1; rb_save(); rbQuiet = 0; rbSaveFrame = rbFrame; }
        else if (ph == (unsigned)cfgRbSync && rbHave && rbSaveFrame) rb_resim(0, 0, rbFrame - rbSaveFrame);
    } else if (cfgRbStress > 0) {
        unsigned ph = rbFrame % (unsigned)(2 * cfgRbStress);
        if (pcs >= 2) {
            rbQuiet = (rbStressLoads % 100) != 0;
            if (ph == 0) rb_save();
            else if (ph == (unsigned)cfgRbStress && rbHave) { rb_load(); rbStressLoads++; }
            rbQuiet = 0;
        } else rbHave = 0;
    }
    if (pcs < 2) { rbHave = 0; rbSaveFrame = 0; }
    rb_node_update();
    rb_call_frame(app);
}
__asm__(".globl _rb_frame_stub\n_rb_frame_stub:\n pushl %ecx\n calll _rb_frame\n addl $4, %esp\n ret\n");
extern void rb_frame_stub(void);
static int rb_hook_frame(void) {
    static const DWORD site[2] = {0x6d58b9, 0x6d58f5};
    for (int k = 0; k < 2; k++) { unsigned char *p = (unsigned char *)site[k]; if (p[0] != 0xE8 || (DWORD)(p + 5 + *(LONG *)(p + 1)) != 0x6d55e0) return 0; }
    for (int k = 0; k < 2; k++) { unsigned char *p = (unsigned char *)site[k]; DWORD old; VirtualProtect(p, 5, 0x40, &old); *(LONG *)(p + 1) = (LONG)((unsigned char *)rb_frame_stub - (p + 5)); VirtualProtect(p, 5, old, &old); }
    return 1;
}
static int rb_hook_update(void) {
    unsigned char *p = (unsigned char *)GetModuleHandleA(0) + (0x6d5615 - 0x400000);
    if (!(p[0] == 0x8b && p[1] == 0x42 && p[2] == 0x04 && p[3] == 0xff && p[4] == 0xd0)) return 0;
    DWORD old; VirtualProtect(p, 5, 0x40, &old);
    p[0] = 0xE8; *(LONG *)(p + 1) = (LONG)((unsigned char *)rb_upd_stub - (p + 5));
    VirtualProtect(p, 5, old, &old);
    rbUpdHooked = 1;
    return 1;
}

static void trace_hooks(void) {
    static int done; if (done) return; done = 1;
    oCFA = (CFA_t)iat_hook("kernel32.dll", "CreateFileA", (void *)hCFA);
    oCFW = (CFW_t)iat_hook("kernel32.dll", "CreateFileW", (void *)hCFW);
    oRF = (RF_t)iat_hook("kernel32.dll", "ReadFile", (void *)hRF);
    oWF = (WF_t)iat_hook("kernel32.dll", "WriteFile", (void *)hWF);
    oGDT = (GDT_t)iat_hook("kernel32.dll", "GetDriveTypeA", (void *)hGDT);
    oCAC = (CAC_t)iat_hook("advapi32.dll", "CryptAcquireContextA", (void *)hCAC);
    oCIK = (CIK_t)iat_hook("advapi32.dll", "CryptImportKey", (void *)hCIK);
    oCD = (CD_t)iat_hook("advapi32.dll", "CryptDecrypt", (void *)hCD);
    oCGK = (CGK_t)iat_hook("advapi32.dll", "CryptGenKey", (void *)hCGK);
    oCEK = (CEK_t)iat_hook("advapi32.dll", "CryptExportKey", (void *)hCEK);
    lg("file/pipe/crypto tracing on");
}

static void diag_hook(void **vt) {
    patch(vt, 23, (void *)hCT2, (void **)&oCT);
    patch(vt, 28, (void *)hCRT, (void **)&oCRT);
    patch(vt, 29, (void *)hCDS, (void **)&oCDS);
    patch(vt, 34, (void *)hSR2, (void **)&oSR);
    patch(vt, 37, (void *)hSRT2, (void **)&oSRT);
    patch(vt, 41, (void *)hBegin, (void **)&oBegin);
    patch(vt, 43, (void *)hClear, (void **)&oClear);
    patch(vt, 47, (void *)hSVP, (void **)&oSVP);
    if (cfgHiMode == 2 && cfgHudFilter) patch(vt, 69, (void *)hSSS, (void **)&oSSS);
    if (cfgHiMode == 2 && cfgHudFilter >= 2) patch(vt, 65, (void *)hSTX, (void **)&oSTX);
    patch(vt, 75, (void *)hSSR, (void **)&oSSR);
    patch(vt, 81, (void *)hDP2, (void **)&oDP);
    patch(vt, 82, (void *)hDIP2, (void **)&oDIP);
    patch(vt, 83, (void *)hDPUP2, (void **)&oDPUP);
    patch(vt, 84, (void *)hDIPUP2, (void **)&oDIPUP);
    patch(vt, 86, (void *)hCVD, (void **)&oCVD);
    patch(vt, 87, (void *)hSVD, (void **)&oSVD);
    patch(vt, 89, (void *)hSFVF, (void **)&oSFVF);
}

static void diag_report(void) {
    char x[300];
    wsprintfA(x, "  since last: scenes=%lu clears=%lu lastClear=%08lx draws=%lu drawsUP=%lu setRT=%lu tex ok/fail=%lu/%lu d3dx ok/fail=%lu/%lu decrypt ok/fail=%lu/%lu filekeys ok=%lu/%lu",
              nScene, nClear, lastClearColor, nDraw, nDrawUP, nSetRT, nTexOk, nTexFail, nXOk, nXFail, nDecOk, nDecFail, nFEok, nFE);
    lg(x);
    nScene = nClear = nDraw = nDrawUP = nSetRT = 0;
}


/* ---------- v7: controller mapping (kof13_pad.ini, made by kof13_pad_mapper.exe) ----------
 * Pad presses are turned into the arcade loader's default keyboard keys, so the
 * keyboard keeps working too. Only while the game window is in front. */
#include "padmap.h"
/* scan codes of the loader's default keys; 0x100 = extended key */
static WORD keys[2][NACT] = {
    {0x148, 0x150, 0x14B, 0x14D, 0x2C, 0x1F, 0x2D, 0x20, 0x02, 0x06},   /* P1: arrows, Z S X D, 1, 5 */
    {0x04C, 0x050, 0x04F, 0x051, 0x153, 0x152, 0x14F, 0x147, 0x0E, 0x2B} /* P2: Num5 Num2 Num1 Num3, Del Ins End Home, Backspace, \ */
};
static WORD shotkey[2][6] = {{0x2C, 0x1F, 0x2D, 0x20, 0x2E, 0x21},        /* P1 SHOT1-6: Z S X D C F */
                                   {0x153, 0x152, 0x14F, 0x147, 0x151, 0x149}}; /* P2: Del Ins End Home PgDn PgUp */
/* follow the keyboard keys set in typex_bindings.bin (next to the game), so pads keep working after a key remap.
 * File: "TYPX", version, count, then per action: id, n, and if n: 16-byte device GUID, (DIK code << 8 | 4), 1. */
static void load_typex_keys(const char *ini) {
    char path[300]; int n = 0; while (ini[n]) { path[n] = ini[n]; n++; } while (n > 0 && path[n - 1] != '\\' && path[n - 1] != '/') n--;
    const char *fn = "typex_bindings.bin"; int k = 0; while (fn[k]) path[n++] = fn[k++]; path[n] = 0;
    HANDLE h = CreateFileA(path, 0x80000000, 3, 0, 3, 0, 0); if (h == (HANDLE)-1) return;
    static unsigned char d[4096]; DWORD got = 0; ReadFile(h, d, sizeof d, &got, 0); CloseHandle(h);
    if (got < 12 || d[0] != 'T' || d[1] != 'Y' || d[2] != 'P' || d[3] != 'X') return;
    unsigned cnt = *(unsigned *)(d + 8), o = 12; int set = 0;
    for (unsigned e = 0; e < cnt && o + 8 <= got; e++) {
        unsigned id = *(unsigned *)(d + o), nb = *(unsigned *)(d + o + 4); o += 8;
        if (nb != 1) { o += nb * 24; continue; }
        if (o + 24 > got) break;
        unsigned v = *(unsigned *)(d + o + 16); o += 24;
        if ((v & 0xff) != 4) continue;                       /* keyboard keys only */
        unsigned dik = (v >> 8) & 0xff; WORD sc = (WORD)((dik & 0x7f) | (dik & 0x80 ? 0x100 : 0));
        int p = (id >> 28) & 1; unsigned grp = (id >> 24) & 0xf, idx = id & 0xffff;
        if ((id >> 28) > 1) continue;
        if (grp == 0 && idx < 4) { keys[p][idx] = sc; set++; }
        else if (grp == 1 && idx < 6) { shotkey[p][idx] = sc; set++; }
        else if (grp == 2 && idx < 2) { keys[p][8 + idx] = sc; set++; }
    }
    char b[96]; wsprintfA(b, "pad: keyboard layout read from typex_bindings.bin (%d keys)", set); lgraw(b);
}
static void load_arcade_layout(const char *ini) {
    load_typex_keys(ini);
    /* [Arcade] A=1 B=2 C=3 D=4 : which arcade SHOT button each KOF button is */
    static const char *nm[4] = {"A", "B", "C", "D"};
    for (int i = 0; i < 4; i++) {
        int n = (int)GetPrivateProfileIntA("Arcade", nm[i], i + 1, ini);
        if (n < 1 || n > 6) n = i + 1;
        keys[0][4 + i] = shotkey[0][n - 1];
        keys[1][4 + i] = shotkey[1][n - 1];
    }
}
/* Training mode: the arcade start handler sets each player's training flag from an
 * arcade-side object this standalone build never fills in. Patching its test to
 * "always 1" makes pressing START begin a training (practice) session. */
static const unsigned char trainOrig[8] = {0x25, 0xFF, 0x00, 0x00, 0x00, 0x0F, 0x95, 0xC0}; /* and eax,0xff / setne al */
static const unsigned char trainNew[8]  = {0xB0, 0x01, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90}; /* mov al,1 */
static int trainState = -1;
static void apply_training(int on) {
    if (on == trainState || trainState == -2) return;
    unsigned char *p = (unsigned char *)GetModuleHandleA(0) + (0x706CD7 - 0x400000);
    int isOrig = 1, isNew = 1;
    for (int i = 0; i < 8; i++) { if (p[i] != trainOrig[i]) isOrig = 0; if (p[i] != trainNew[i]) isNew = 0; }
    if (!isOrig && !isNew) { lgraw("training: start-handler bytes not recognised, option disabled"); trainState = -2; return; }
    if ((on && isNew) || (!on && isOrig)) { trainState = on; if (on) lgraw("start mode: TRAINING (press start to begin practice)"); return; }
    DWORD old;
    VirtualProtect(p, 8, 0x40, &old);
    for (int i = 0; i < 8; i++) p[i] = on ? trainNew[i] : trainOrig[i];
    VirtualProtect(p, 8, old, &old);
    trainState = on;
    lgraw(on ? "start mode: TRAINING (press start to begin practice)" : "start mode: arcade");
}

/* text language: the translator singleton (0x28320D8) keeps the language number at +0x24 (0..8) */
static int gameLang = -1, langLogged;
static void lang_tick(void) {
    volatile DWORD *lang = (volatile DWORD *)((unsigned char *)GetModuleHandleA(0) + (0x28320D8 + 0x24 - 0x400000));
    volatile DWORD *def = (volatile DWORD *)((unsigned char *)GetModuleHandleA(0) + (0x28320D8 + 0x95A0 - 0x400000));
    if (!langLogged) { char b[96]; wsprintfA(b, "lang: game language %u (default %u)", *lang, *def); lgraw(b); langLogged = 1; }
    if (gameLang >= 0 && gameLang < 9 && *lang != (DWORD)gameLang) {
        char b[96]; wsprintfA(b, "lang: switching text language %u -> %d", *lang, gameLang); lgraw(b);
        *lang = (DWORD)gameLang;
    }
}
static HWND gameWnd;
static Bind pmap[2][NACT];
static int pstick[2];
static int held[2][NACT];

typedef struct { DWORD type; WORD vk, scan; DWORD flags, time; void *extra; DWORD pad1, pad2; } INPUT_;

static void send_key(WORD sc, int down) {
    INPUT_ in = {0};
    in.type = 1; /* INPUT_KEYBOARD */
    in.scan = sc & 0xFF;
    in.flags = 0x0008 /*SCANCODE*/ | (sc & 0x100 ? 0x0001 /*EXTENDED*/ : 0) | (down ? 0 : 0x0002 /*KEYUP*/);
    SendInput(1, &in, sizeof in);
}


/* ---------- v17: game volume (the process's Windows audio session) and F1 config popup ---------- */
typedef struct { DWORD a; WORD b, c; unsigned char d[8]; } GUID_;
static const GUID_ CLSID_MMDE = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID_ IID_MMDE   = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const GUID_ IID_ASM    = {0xBFA971F1, 0x4D5E, 0x40BB, {0x93, 0x5E, 0x96, 0x70, 0x39, 0xBF, 0xBE, 0xE4}};
typedef HRESULT(WINAPI *CoInit_t)(void *, DWORD);
typedef HRESULT(WINAPI *CoCI_t)(const GUID_ *, void *, DWORD, const GUID_ *, void **);
typedef HRESULT(WINAPI *GDAE_t)(void *, int, int, void **);
typedef HRESULT(WINAPI *Act_t)(void *, const GUID_ *, DWORD, void *, void **);
typedef HRESULT(WINAPI *GSAV_t)(void *, const GUID_ *, DWORD, void **);
typedef HRESULT(WINAPI *SMV_t)(void *, float, const GUID_ *);
static int gameVol = 100, volApplied = -1;
static void *volSession;
static int vol_open(void) {
    if (volSession) return 1;
    static int tried; static DWORD lastTry;
    if (tried && GetTickCount() - lastTry < 5000) return 0;
    tried = 1; lastTry = GetTickCount();
    HMODULE ole = LoadLibraryA("ole32.dll");
    CoInit_t ci = ole ? (CoInit_t)GetProcAddress(ole, "CoInitializeEx") : 0;
    CoCI_t cc = ole ? (CoCI_t)GetProcAddress(ole, "CoCreateInstance") : 0;
    if (!ci || !cc) return 0;
    ci(0, 0 /*COINIT_MULTITHREADED*/);
    void *en = 0, *dev = 0, *mgr = 0;
    if (cc(&CLSID_MMDE, 0, 0x17, &IID_MMDE, &en) >= 0 && en &&
        ((GDAE_t)VT(en, 4))(en, 0 /*eRender*/, 0 /*eConsole*/, &dev) >= 0 && dev &&
        ((Act_t)VT(dev, 3))(dev, &IID_ASM, 0x17, 0, &mgr) >= 0 && mgr)
        ((GSAV_t)VT(mgr, 4))(mgr, 0, 0, &volSession);
    if (mgr) ((Rel_t)VT(mgr, 2))(mgr);
    if (dev) ((Rel_t)VT(dev, 2))(dev);
    if (en) ((Rel_t)VT(en, 2))(en);
    lgraw(volSession ? "sound: volume control ready" : "sound: couldn't open the game's audio session");
    return volSession != 0;
}
static void vol_tick(int force) {
    if (gameVol == volApplied && !force) return;
    if (!vol_open()) return;
    if (((SMV_t)VT(volSession, 3))(volSession, (float)gameVol / 100.0f, 0) >= 0) {
        if (gameVol != volApplied) { char b[64]; wsprintfA(b, "sound: game volume %d%%", gameVol); lgraw(b); }
        volApplied = gameVol;
    }
}
typedef HWND(WINAPI *FW_t)(const char *, const char *);
typedef BOOL(WINAPI *PM_t)(HWND, UINT, DWORD, DWORD);
typedef short(WINAPI *GAKS_t)(int);
typedef struct { DWORD cb; char *r, *desk, *title; DWORD x, y, xs, ys, xc, yc, fill, flags; WORD show, r2; void *r3; HANDLE in, out, err; } SI_;
typedef struct { HANDLE hp, ht; DWORD pid, tid; } PI_;
typedef BOOL(WINAPI *CPA_t)(const char *, char *, void *, void *, BOOL, DWORD, void *, const char *, SI_ *, PI_ *);
static void overlay_toggle(void) {
    HMODULE u = LoadLibraryA("user32.dll"), k = LoadLibraryA("kernel32.dll");
    FW_t fw = (FW_t)GetProcAddress(u, "FindWindowA");
    PM_t pm = (PM_t)GetProcAddress(u, "PostMessageA");
    HWND cw = fw ? fw("spicekof2xcfg", 0) : 0;
    if (cw) { if (pm) pm(cw, 0x0010 /*WM_CLOSE*/, 0, 0); return; }
    char dir[300], cmd[400]; pad_ini_path(dir);
    int n = 0; while (dir[n]) n++;
    while (n > 0 && dir[n - 1] != '\\' && dir[n - 1] != '/') n--;
    dir[n] = 0;
    wsprintfA(cmd, "\"%sspicekof2xcfg.exe\" /overlay", dir);
    CPA_t cp = (CPA_t)GetProcAddress(k, "CreateProcessA");
    SI_ si = {0}; si.cb = sizeof si; PI_ pi = {0};
    if (cp && cp(0, cmd, 0, 0, 0, 0, 0, dir, &si, &pi)) { CloseHandle(pi.hp); CloseHandle(pi.ht); lgraw("overlay: F1 -> config opened"); }
    else lgraw("overlay: couldn't start spicekof2xcfg.exe");
}

static DWORD WINAPI pad_thread(void *unused) {
    char ini[300]; pad_ini_path(ini);
    if (profileOn) { int i = 0; for (; inipath[i]; i++) ini[i] = inipath[i]; ini[i] = 0; }
    DWORD lastw[2] = {0, 0}, lastCheck = 0;
    PadState st[MAXPAD];
    int used[MAXPAD];
    int loaded = 0;
    timeBeginPeriod(1);
    for (;;) {
        DWORD now = GetTickCount();
        if (now - lastCheck > 1000 || !loaded) {
            lastCheck = now;
            DWORD fa[9] = {0};
            if (GetFileAttributesExA(ini, 0, fa) && (fa[5] != lastw[0] || fa[6] != lastw[1] || !loaded)) {
                lastw[0] = fa[5]; lastw[1] = fa[6];
                pad_load(ini, pmap, pstick);
                for (int p = 0; p < 2; p++) for (int i = 0; i < NBASE; i++) if (held[p][i]) { send_key(keys[p][i], 0); held[p][i] = 0; }
                load_arcade_layout(ini);
                { char sm[16]; GetPrivateProfileStringA("Game", "StartMode", "arcade", sm, sizeof sm, ini);
                  if (trainState != -2) apply_training((sm[0] | 32) == 't'); }
                gameLang = GetPrivateProfileIntA("Game", "Language", -1, ini);
                cfgInDelay = (int)GetPrivateProfileIntA("Game", "InputDelay", -1, ini); if (cfgInDelay > 1) cfgInDelay = 1;
                if (GetPrivateProfileIntA("Status", "Cancel", 0, ini) == 1) { lgraw("exit: cancelled from the launcher"); WritePrivateProfileStringA("Status", "Cancel", "0", ini); WritePrivateProfileStringA("Status", "Net", "closed", ini); kof_die(); }
                gameVol = GetPrivateProfileIntA("Sound", "Volume", 100, ini);
                cfgFps = GetPrivateProfileIntA("Display", "ShowFPS", 0, ini) != 0;
                if (gameVol < 0) gameVol = 0; if (gameVol > 100) gameVol = 100;
                int n = 0;
                for (int p = 0; p < 2; p++) for (int i = 0; i < NACT; i++) n += pmap[p][i].pad >= 0;
                char b[96]; wsprintfA(b, "pad: loaded settings (%d buttons mapped)", n); lgraw(b);
            }
            loaded = 1;
            lang_tick();
            { static DWORD t0; if (!t0) t0 = now; vol_tick(gameVol != 100 && now - t0 < 30000 && (now - t0) % 5000 < 1100); }
            for (int k = 0; k < MAXPAD; k++) used[k] = 0;
            for (int p = 0; p < 2; p++) {
                for (int i = 0; i < NACT; i++) if (pmap[p][i].pad >= 0) used[pmap[p][i].pad] = 1;
                if (pstick[p] >= 0) used[pstick[p]] = 1;
            }
        }
        for (int k = 0; k < MAXPAD; k++) { if (used[k]) pad_poll(k, &st[k]); else st[k].ok = 0; }
        { static int had, gone;   /* the game window is gone but the process is still here: do not linger */
          if (gameWnd && IsWindow(gameWnd)) { had = 1; gone = 0; }
          else if (had && ++gone == 2000) { lgraw("exit: game window closed but the process stayed - ending it"); kof_die(); } }
        int focus = gameWnd && GetForegroundWindow() == gameWnd;
        { static GAKS_t gk; static int f1prev;
          if (!gk) gk = (GAKS_t)GetProcAddress(LoadLibraryA("user32.dll"), "GetAsyncKeyState");
          int f1 = focus && gk && (gk(0x70) & 0x8000);
          if (f1 && !f1prev) overlay_toggle();
          f1prev = f1;
          if (cfgProbe && gk) {
              static int kp[4];
              int k9 = focus && (gk(0x78) & 0x8000), k10 = focus && (gk(0x79) & 0x8000), k11 = focus && (gk(0x7A) & 0x8000);
              int k12 = focus && (gk(0x7B) & 0x8000) && (gk(0x10) & 0x8000);
              if (k9 && !kp[0] && !cfgNet) prReq = 1;
              if (k10 && !kp[1] && !cfgNet) prReq = 2;
              if (k11 && !kp[2] && !cfgNet) prReq = 3;
              if (k12 && !kp[3]) { lgraw("probe: Shift+F12 -> quitting the game"); kof_die(); }
              kp[0] = k9; kp[1] = k10; kp[2] = k11; kp[3] = k12;
          } }
        for (int p = 0; p < 2; p++) {
            unsigned combo = 0;   /* v69: shortcut buttons (A+B, C+D, B+C, A+C, B+D, A+B+C+D) hold their buttons down together */
            if (focus) for (int i = NBASE; i < NACT; i++) if (bind_active(&pmap[p][i], st)) combo |= act_combo[i];
            for (int i = 0; i < NBASE; i++) {
                int want = focus && (bind_active(&pmap[p][i], st) || (i >= 4 && i < 8 && ((combo >> (i - 4)) & 1)));
                if (focus && !want && i < 4 && pstick[p] >= 0 && st[pstick[p]].ok) {
                    const PadState *s = &st[pstick[p]];
                    want = i == 0 ? axis_dir(s->ax[1], -1) : i == 1 ? axis_dir(s->ax[1], 1)
                         : i == 2 ? axis_dir(s->ax[0], -1) : axis_dir(s->ax[0], 1);
                }
                if (want != held[p][i]) { held[p][i] = want; send_key(keys[p][i], want); }
            }
        }
        Sleep(1);
    }
    return 0;
}
static void pad_start(HWND w) {
    static int started;
    gameWnd = w;
    if (started) return;
    started = 1;
    CreateThread(0, 0, pad_thread, 0, 0, 0);
}

/* IDirect3DDevice9 hooks */
typedef HRESULT(WINAPI *Reset_t)(void *, D3DPP *);
typedef HRESULT(WINAPI *Present_t)(void *, const void *, const void *, HWND, const void *);
static Reset_t oReset;
static Present_t oPresent;

static void scaler_release(void);
static void sharpen_release(void);
typedef HRESULT(WINAPI *TCL_t)(void *);
static unsigned long nResetLog;
static HRESULT WINAPI hReset(void *dev, D3DPP *pp) {
    int verbose = nResetLog++ < 30;
    if (verbose) logpp("Reset (game asked)", pp);
    if (!cfgWindowed) {
        HRESULT hr0 = oReset(dev, pp);
        if (verbose) { char b0[64]; wsprintfA(b0, "Reset -> %08x", hr0); lg(b0); }
        return hr0;
    }
    D3DPP c = *pp;
    make_windowed(&c, 0);
    /* only skip the reset when the device is healthy; a lost device must really be reset */
    HRESULT coop = ((TCL_t)(*(void ***)dev)[3])(dev);
    if (coop != 0) { scaler_release(); sharpen_release(); }   /* our D3D objects must go before a real reset */
    if (coop == 0 && c.BackBufferWidth == curW && c.BackBufferHeight == curH) {
        if (verbose) lg("Reset skipped (device fine, already at render size)");
        return 0;
    }
    scaler_release(); sharpen_release();
    HRESULT hr = oReset(dev, &c);
    if (verbose || hr >= 0) { char b[96]; wsprintfA(b, "Reset (device state %08x) -> %08x", coop, hr); lgraw(b); }
    if (hr >= 0) { curW = c.BackBufferWidth; curH = c.BackBufferHeight; }
    return hr;
}


/* ---------- v10: own scaler (sharp = 2x pixel-perfect then smooth, or plain smooth) ----------
 * The game always renders 1280x720. Instead of letting Windows point-stretch that
 * (uneven pixel doubling = "crunchy"), we present through our own swap chain the size
 * of the window and scale on the GPU. */
typedef HRESULT(WINAPI *Unk_t)(void *);
typedef HRESULT(WINAPI *CASC_t)(void *, D3DPP *, void **);
typedef HRESULT(WINAPI *GBB_t)(void *, UINT, UINT, UINT, void **);
typedef HRESULT(WINAPI *SRf_t)(void *, void *, const RECT *, void *, const RECT *, DWORD);
typedef HRESULT(WINAPI *CF_t)(void *, void *, const RECT *, DWORD);
typedef HRESULT(WINAPI *SCGBB_t)(void *, UINT, UINT, void **);
typedef HRESULT(WINAPI *SCP_t)(void *, const RECT *, const RECT *, HWND, const void *, DWORD);
static void *scChain, *scInter;
static int scW, scH, scIW, scIH, scFail;
static void com_release(void **p) { if (*p) { ((Unk_t)VT(*p, 2))(*p); *p = 0; } }
static void scaler_release(void) { com_release(&scInter); com_release(&scChain); scW = scH = scIW = scIH = 0; }

static HRESULT scaler_present(void *dev, HWND tw) {
    RECT cr;
    if (!GetClientRect(tw, &cr) || cr.right <= 0 || cr.bottom <= 0) return 1;
    int cw = cr.right, ch = cr.bottom;
    if (!scChain || cw != scW || ch != scH) {
        scaler_release();
        D3DPP pp = {0};
        pp.BackBufferWidth = cw; pp.BackBufferHeight = ch; pp.BackBufferFormat = 22; pp.BackBufferCount = 1;
        pp.SwapEffect = 1 /*DISCARD*/; pp.hDeviceWindow = tw; pp.Windowed = 1; pp.PresentationInterval = cfgVsync ? 1 : 0x80000000 /*IMMEDIATE*/;
        HRESULT hr = ((CASC_t)VT(dev, 13))(dev, &pp, &scChain);
        if (hr < 0) { scChain = 0; if (scFail++ < 3) { char b[80]; wsprintfA(b, "scaler: swap chain %dx%d failed %08x", cw, ch, hr); lgraw(b); } return 1; }
        scW = cw; scH = ch;
        char b[80]; wsprintfA(b, "scaler: %s, output %dx%d, vsync %d", cfgScale == 1 ? "sharp" : "smooth", cw, ch, cfgVsync); lgraw(b);
    }
    /* where the picture goes (keep 16:9 if asked) */
    RECT d = {0, 0, cw, ch};
    if (cfgKeepAspect && cw * cfgRH != ch * cfgRW) {
        if (cw * cfgRH > ch * cfgRW) { int dw = ch * cfgRW / cfgRH; d.left = (cw - dw) / 2; d.right = d.left + dw; }
        else { int dh = cw * cfgRH / cfgRW; d.top = (ch - dh) / 2; d.bottom = d.top + dh; }
    }
    int dw = d.right - d.left, dh = d.bottom - d.top;
    void *src = 0, *dst = 0;
    if (((GBB_t)VT(dev, 18))(dev, 0, 0, 0, &src) < 0) return 1;
    if (((SCGBB_t)VT(scChain, 5))(scChain, 0, 0, &dst) < 0) { com_release(&src); return 1; }
    SRf_t stretch = oSR ? (SRf_t)oSR : (SRf_t)VT(dev, 34);
    ((CF_t)VT(dev, 35))(dev, dst, 0, 0xFF000000u);
    HRESULT hr;
    int k = dw / cfgRW; if (dh / cfgRH < k) k = dh / cfgRH;
    if (cfgScale == 1 && k >= 1 && (dw != k * cfgRW || dh != k * cfgRH)) {
        /* sharp: integer pixel-perfect step, then one smooth step to the final size */
        int iw = cfgRW * (k + 1 <= 4 ? k + 1 : 4), ih = cfgRH * (k + 1 <= 4 ? k + 1 : 4);
        if (!scInter || iw != scIW || ih != scIH) {
            com_release(&scInter);
            if (((CRT_t)VT(dev, 28))(dev, iw, ih, 22, 0, 0, 0, &scInter, 0) < 0) scInter = 0;
            scIW = iw; scIH = ih;
        }
        if (scInter) {
            stretch(dev, src, 0, scInter, 0, 1 /*POINT*/);
            hr = stretch(dev, scInter, 0, dst, &d, 2 /*LINEAR*/);
        } else hr = stretch(dev, src, 0, dst, &d, 2);
    } else if (cfgScale == 1 && k >= 1) hr = stretch(dev, src, 0, dst, &d, 1); /* exact multiple: pure pixels */
    else hr = stretch(dev, src, 0, dst, &d, 2);
    com_release(&src); com_release(&dst);
    if (hr < 0) return 1;
    return ((SCP_t)VT(scChain, 3))(scChain, 0, 0, 0, 0, 0);
}


/* ---------- v16: sharpen pass (contrast-adaptive, after AMD FidelityFX CAS) on the finished frame ---------- */
static const char sharpHLSL[] =
"sampler s0 : register(s0); float4 p : register(c0);\n"
"float4 main(float2 uv : TEXCOORD0) : COLOR {\n"
" float3 c = tex2D(s0, uv).rgb;\n"
" float3 n = tex2D(s0, uv + float2(0, -p.y)).rgb; float3 s = tex2D(s0, uv + float2(0, p.y)).rgb;\n"
" float3 w = tex2D(s0, uv + float2(-p.x, 0)).rgb; float3 e = tex2D(s0, uv + float2(p.x, 0)).rgb;\n"
" float3 mn = min(c, min(min(n, s), min(w, e))); float3 mx = max(c, max(max(n, s), max(w, e)));\n"
" float3 amp = sqrt(saturate(min(mn, 2.0 - mx) / max(mx, 0.0001)));\n"
" float3 wt = amp * (-1.0 / lerp(8.0, 5.0, p.z));\n"
" float3 r = (c + (n + s + w + e) * wt) / (1.0 + 4.0 * wt);\n"
" return float4(saturate(r), 1.0); }\n";
typedef HRESULT(WINAPI *DXCS_t)(const char *, UINT, const void *, void *, const char *, const char *, DWORD, void **, void **, void **);
typedef HRESULT(WINAPI *CPS_t)(void *, const DWORD *, void **);
typedef HRESULT(WINAPI *CSB_t)(void *, DWORD, void **);
typedef HRESULT(WINAPI *SB_t)(void *);
typedef HRESULT(WINAPI *SetTex_t)(void *, DWORD, void *);
typedef HRESULT(WINAPI *SSS2_t)(void *, DWORD, DWORD, DWORD);
typedef HRESULT(WINAPI *SRS_t)(void *, DWORD, DWORD);
typedef HRESULT(WINAPI *SPS_t)(void *, void *);
typedef HRESULT(WINAPI *SPSC_t)(void *, UINT, const float *, UINT);
typedef HRESULT(WINAPI *GSL_t)(void *, UINT, void **);
typedef HRESULT(WINAPI *DPUPf_t)(void *, DWORD, DWORD, const void *, DWORD);
typedef void *(WINAPI *BufPtr_t)(void *);
static void *shPS, *shTex, *shSurf, *shSB; static int shW, shH, shFailed;
static void sharpen_release(void) {
    if (shSurf) { ((Rel_t)VT(shSurf, 2))(shSurf); shSurf = 0; }
    if (shTex) { ((Rel_t)VT(shTex, 2))(shTex); shTex = 0; }
    if (shSB) { ((Rel_t)VT(shSB, 2))(shSB); shSB = 0; }
    shW = shH = 0;
}
static int sharpen_init(void *dev) {
    if (shFailed) return 0;
    if (!shPS) {
        char dxp[340]; { DWORD n = GetModuleFileNameA(0, dxp, 300); while (n && dxp[n - 1] != '\\') n--; memcpy(dxp + n, "d3dx9_37.dll", 13); }   /* audit: the bundled copy next to game.exe, by full path */
        HMODULE dx = LoadLibraryA(dxp);
        DXCS_t cs = dx ? (DXCS_t)GetProcAddress(dx, "D3DXCompileShader") : 0;
        void *code = 0, *err = 0;
        if (!cs || cs(sharpHLSL, sizeof sharpHLSL - 1, 0, 0, "main", "ps_2_0", 0, &code, &err, 0) < 0 || !code) {
            lgraw("sharpen: shader compile failed, sharpening off"); shFailed = 1; return 0; }
        HRESULT hr = ((CPS_t)VT(dev, 106))(dev, (const DWORD *)((BufPtr_t)VT(code, 3))(code), &shPS);
        ((Rel_t)VT(code, 2))(code); if (err) ((Rel_t)VT(err, 2))(err);
        if (hr < 0) { lgraw("sharpen: CreatePixelShader failed, sharpening off"); shFailed = 1; return 0; }
        char b[64]; wsprintfA(b, "sharpen: on (strength %d)", cfgSharpen); lgraw(b);
    }
    return 1;
}
static void sharpen_apply(void *dev) {
    if (!cfgSharpen || !sharpen_init(dev)) return;
    void *bb = 0;
    if (((GBB_t)VT(dev, 18))(dev, 0, 0, 0, &bb) < 0 || !bb) return;
    SD9 d; ((SGD_t)VT(bb, 12))(bb, &d);
    if ((int)d.Width != shW || (int)d.Height != shH || !shTex) {
        sharpen_release();
        if (((CT_t)oCT)(dev, d.Width, d.Height, 1, 1 /*RENDERTARGET*/, d.Format, 0, &shTex, 0) < 0) { shTex = 0; ((Rel_t)VT(bb, 2))(bb); return; }
        ((GSL_t)VT(shTex, 18))(shTex, 0, &shSurf);
        shW = d.Width; shH = d.Height;
    }
    if (!shSB && ((CSB_t)VT(dev, 59))(dev, 1 /*D3DSBT_ALL*/, &shSB) < 0) shSB = 0;
    if (shSB) ((SB_t)VT(shSB, 4))(shSB);                         /* Capture the game's state */
    void *rt0 = 0, *rt1 = 0;                                     /* state blocks don't cover render targets */
    ((GSL_t)VT(dev, 38))(dev, 0, &rt0); ((GSL_t)VT(dev, 38))(dev, 1, &rt1);
    ((SRf_t)oSR)(dev, bb, 0, shSurf, 0, 1 /*POINT*/);
    ((SRT_t)oSRT)(dev, 0, bb);
    ((SRT_t)oSRT)(dev, 1, 0);
    VP9 vp = {0, 0, d.Width, d.Height, 0.0f, 1.0f}; oSVP(dev, &vp);
    static const DWORD rs[][2] = {{7, 0}, {14, 0}, {27, 0}, {15, 0}, {22, 1}, {174, 0}, {194, 0}, {168, 0xF}, {52, 0}, {28, 0}, {8, 3}};
    for (int i = 0; i < (int)(sizeof rs / sizeof rs[0]); i++) ((SRS_t)VT(dev, 57))(dev, rs[i][0], rs[i][1]);
    ((SetTex_t)VT(dev, 65))(dev, 0, shTex);
    ((SSS2_t)VT(dev, 69))(dev, 0, 1, 3); ((SSS2_t)VT(dev, 69))(dev, 0, 2, 3);   /* clamp */
    ((SSS2_t)VT(dev, 69))(dev, 0, 5, 1); ((SSS2_t)VT(dev, 69))(dev, 0, 6, 1); ((SSS2_t)VT(dev, 69))(dev, 0, 7, 0);   /* point */
    ((SSS2_t)VT(dev, 69))(dev, 0, 11, 0);   /* no sRGB read */
    ((SPS_t)VT(dev, 92))(dev, 0);           /* SetVertexShader(NULL) */
    ((SPS_t)VT(dev, 107))(dev, shPS);
    float c0[4] = {1.0f / (float)d.Width, 1.0f / (float)d.Height, (float)cfgSharpen / 100.0f, 0.0f};
    ((SPSC_t)VT(dev, 109))(dev, 0, c0, 1);
    oSFVF(dev, 0x104);   /* XYZRHW | TEX1 */
    float W = (float)d.Width - 0.5f, H = (float)d.Height - 0.5f;
    float q[4][6] = {{-0.5f, -0.5f, 0, 1, 0, 0}, {W, -0.5f, 0, 1, 1, 0}, {-0.5f, H, 0, 1, 0, 1}, {W, H, 0, 1, 1, 1}};
    ((Begin_t)VT(dev, 41))(dev);
    ((DPUPf_t)oDPUP)(dev, 5 /*TRISTRIP*/, 2, q, sizeof q[0]);
    ((Begin_t)VT(dev, 42))(dev);
    ((SetTex_t)VT(dev, 65))(dev, 0, 0);
    if (rt0) { ((SRT_t)oSRT)(dev, 0, rt0); ((Rel_t)VT(rt0, 2))(rt0); }
    if (rt1) { ((SRT_t)oSRT)(dev, 1, rt1); ((Rel_t)VT(rt1, 2))(rt1); }
    if (shSB) ((SB_t)VT(shSB, 5))(shSB);                         /* Apply = restore */
    ((Rel_t)VT(bb, 2))(bb);
}

/* ---------- v1.0.3: online status line ([Netplay] ShowStats=1, on by default) ----------
 * Bottom centre between the power gauges ([Netplay] StatsPosition=top: under the guard gauges), in the style of the Steam
 * version's network line: white bold serif text with a dark
 * outline and no box, e.g.  "73ms   RF:0   Delay:2F   Sync:OK".
 *   ms             round trip to the other PC
 *   RF (rollback frames) average frames replayed per rollback over the last second (Off when rollback is off)
 *   Delay          input delay in use right now, in frames
 *   Sync           OK, or "Desync:n" (line turns red) once the two PCs' game states have been found different
 * The text is drawn by Windows (GDI, Georgia Bold) into a small off-screen bitmap, only when it changes; the bitmap is
 * turned into two lists of rectangles (outline, letters) that are painted with Clear() like the FPS counter, so the
 * game's own render state is never touched. */
#define HUD_W 1024
#define HUD_H 80
#define HUD_MAXR 20000
#define HUD_LV 8                                   /* 0 = outline, 1..7 = letter edge shades up to full white */
static LONG hudR[HUD_MAXR][4]; static int hudLvStart[HUD_LV + 1], hudTW, hudTH; static char hudLast[96]; static int hudLastPx, hudLastRed;
/* The letters are drawn smooth (antialiased) by Windows. Clear() cannot blend with the picture, but every partly covered
 * letter pixel lies on the dark outline, so it is painted as the right mix of white and outline colour instead: smooth
 * letter edges, eight shades, one list of rectangles per shade. Rebuilt only when the text changes (twice a second at most). */
static void hud_build(const char *t, int px, int red) {
    static unsigned char cov[HUD_H][HUD_W], lvl[HUD_H][HUD_W];
    for (int k = 0; k <= HUD_LV; k++) hudLvStart[k] = 0; hudTW = hudTH = 0;
    struct { DWORD size; LONG w, h; unsigned short planes, bpp; DWORD comp, isz; LONG xp, yp; DWORD used, imp; } bi = { 40, HUD_W, -HUD_H, 1, 32, 0, 0, 0, 0, 0, 0 };
    void *bits = 0, *dc = CreateCompatibleDC(0); if (!dc) return;
    void *bm = CreateDIBSection(dc, &bi, 0, &bits, 0, 0);
    void *font = CreateFontA(-px, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4 /*ANTIALIASED_QUALITY: grey levels, no colour fringes*/, 0, "Georgia");
    if (bm && bits && font) {
        void *ob = SelectObject(dc, bm), *of = SelectObject(dc, font); LONG sz[2] = {0, 0}; int n = 0; while (t[n]) n++;
        memset(bits, 0, HUD_W * HUD_H * 4); SetBkColor(dc, 0); SetTextColor(dc, 0xFFFFFF);
        int r = px >= 34 ? 3 : 2;                                                  /* outline thickness */
        GetTextExtentPoint32A(dc, t, n, sz); TextOutA(dc, r + 2, r + 1, t, n);
        int w = sz[0] + 2 * r + 4, h = sz[1] + 2 * r + 2; if (w > HUD_W) w = HUD_W; if (h > HUD_H) h = HUD_H;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) cov[y][x] = (unsigned char)((((DWORD *)bits)[y * HUD_W + x] >> 8) & 0xFF);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int k = (cov[y][x] * (HUD_LV - 1) + 127) / 255;     /* 0..7 */
            if (!k) { int e = 0;                                                    /* outline: within r of a mostly covered pixel */
                for (int dy = -r; dy <= r && !e; dy++) for (int dx = -r; dx <= r; dx++) { int yy = y + dy, xx = x + dx;
                    if (yy >= 0 && yy < h && xx >= 0 && xx < w && cov[yy][xx] >= 96 && dx * dx + dy * dy <= r * r + 1) { e = 1; break; } }
                lvl[y][x] = e ? 1 : 0; }
            else lvl[y][x] = (unsigned char)(k + 1); }                              /* stored +1: 0 = nothing, 1 = outline, 2..8 = shades */
        int x0 = (cfgRW - w) / 2, y0 = cfgNetHudTop ? cfgRH * 141 / 720 : cfgRH - h - cfgRH * 8 / 720, nr = 0; if (x0 < 0) x0 = 0;
        for (int k = 0; k < HUD_LV; k++) { hudLvStart[k] = nr;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { if (lvl[y][x] != k + 1 || nr >= HUD_MAXR) continue;
                int e = x; while (e + 1 < w && lvl[y][e + 1] == k + 1) e++;
                hudR[nr][0] = x0 + x; hudR[nr][1] = y0 + y; hudR[nr][2] = x0 + e + 1; hudR[nr][3] = y0 + y + 1; nr++; x = e; } }
        hudLvStart[HUD_LV] = nr; hudTW = w; hudTH = h;
        SelectObject(dc, of); SelectObject(dc, ob);
    }
    if (font) DeleteObject(font); if (bm) DeleteObject(bm); DeleteDC(dc); (void)red;
}
static void net_hud_draw(void *dev, Clear_t clr, int u) {
    static DWORD t0, tText; static unsigned adv0, loads0, depth; static char t[96];
    DWORD now = GetTickCount(); (void)u;
    if (now - t0 >= 1000) { unsigned a = rbGgAdv - adv0, l = rbGgLoads - loads0; depth = l ? (a + l - 1) / l : 0; adv0 = rbGgAdv; loads0 = rbGgLoads; t0 = now; }
    if (!t[0] || now - tText >= 500) { int o = 0; tText = now;                     /* numbers change twice a second: readable, and cheap */
        if (npPingMs >= 0) o += wsprintfA(t + o, "%dms", npPingMs); else o += wsprintfA(t + o, "--ms");
        if (!cfgNetRb) o += wsprintfA(t + o, "    RF:Off"); else o += wsprintfA(t + o, "    RF:%u", npGg ? (depth > 99 ? 99 : depth) : 0);
        o += wsprintfA(t + o, "    Delay:%dF%s", npGg ? cfgNetRbDelay : cfgNetDelay, (cfgNet == 1 ? cfgNetAuto && npAutoDone : npPeerAuto) ? " (auto)" : "");
        if (npDesync) o += wsprintfA(t + o, "    Desync:%u", npDesync > 999 ? 999 : npDesync); else o += wsprintfA(t + o, "    Sync:OK"); }
    int px = cfgRH * 21 / 720; if (px < 13) px = 13; if (px > 56) px = 56;
    int red = npDesync != 0;
    { int same = px == hudLastPx && red == hudLastRed; for (int i = 0; same && i < 96; i++) { if (t[i] != hudLast[i]) same = 0; if (!t[i]) break; }
      if (!same) { hud_build(t, px, red); hudLastPx = px; hudLastRed = red; for (int i = 0; i < 96; i++) { hudLast[i] = t[i]; if (!t[i]) break; } } }
    for (int k = 0; k < HUD_LV; k++) { int n = hudLvStart[k + 1] - hudLvStart[k]; if (n <= 0) continue;
        /* k = 0: outline (near black). k = 1..7: outline colour mixed with the text colour, k/7 of the way */
        unsigned tr = 0xFF, tg = red ? 0x60 : 0xFF, tb = red ? 0x60 : 0xFF, o0 = 0x10;
        unsigned cr = o0 + (tr - o0) * (unsigned)k / (HUD_LV - 1), cg = o0 + (tg - o0) * (unsigned)k / (HUD_LV - 1), cb = o0 + (tb - o0) * (unsigned)k / (HUD_LV - 1);
        clr(dev, (DWORD)n, hudR[hudLvStart[k]], 1, 0xFF000000u | (cr << 16) | (cg << 8) | cb, 1.0f, 0); }
}
/* ---------- v34: FPS counter ([Display] ShowFPS=1) ----------
 * Counts the frames actually shown and draws the number as 7-segment digits with Clear() rectangles on the
 * back buffer, so it needs no font, texture or shader and leaves the game's render state alone. */
static void fps_draw(void *dev) {
    static DWORD t0; static unsigned cnt, shown;
    DWORD now = GetTickCount(); cnt++;
    if (!t0) t0 = now;
    if (now - t0 >= 500) { shown = (cnt * 1000 + (now - t0) / 2) / (now - t0); cnt = 0; t0 = now; }
    int hud = cfgNet && cfgNetHud && npConn && !npDead;
    if (!cfgFps && !hud) return;
    typedef HRESULT (WINAPI *GBB_t)(void *, UINT, UINT, int, void **); typedef HRESULT (WINAPI *GRT_t)(void *, DWORD, void **); typedef HRESULT (WINAPI *SRT_t)(void *, DWORD, void *);
    typedef HRESULT (WINAPI *VP_t)(void *, void *); typedef HRESULT (WINAPI *GRS_t)(void *, DWORD, DWORD *); typedef HRESULT (WINAPI *SRS_t)(void *, DWORD, DWORD); typedef unsigned long (WINAPI *Rel_t)(void *);
    void *bb = 0, *rt = 0;
    if (((GBB_t)VT(dev, 18))(dev, 0, 0, 0, &bb) < 0 || !bb) return;
    ((GRT_t)VT(dev, 38))(dev, 0, &rt);
    int swap = rt != bb; DWORD vp[6], sc = 0; int haveVp = 0;
    if (swap) ((SRT_t)VT(dev, 37))(dev, 0, bb);                       /* also resets the viewport to the whole surface */
    else { haveVp = ((VP_t)VT(dev, 48))(dev, vp) >= 0; if (haveVp) { DWORD full[6] = {0, 0, (DWORD)cfgRW, (DWORD)cfgRH, 0, 0x3f800000}; ((VP_t)VT(dev, 47))(dev, full); } }
    ((GRS_t)VT(dev, 58))(dev, 174, &sc); if (sc) ((SRS_t)VT(dev, 57))(dev, 174, 0);
    Clear_t clr = (Clear_t)VT(dev, 43);
    static const unsigned char seg[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    int u = cfgRH / 720; if (u < 1) u = 1; int t = 2 * u, dw = 8 * u, dh = 14 * u, gap = 3 * u, x0 = 8 * u, y0 = 8 * u;
    if (hud) net_hud_draw(dev, clr, u);
    if (cfgFps) {
    unsigned v = shown > 999 ? 999 : shown; int nd = v >= 100 ? 3 : v >= 10 ? 2 : 1;
    LONG box[4] = {x0 - 3 * u, y0 - 3 * u, x0 + nd * dw + (nd - 1) * gap + 3 * u, y0 + dh + 3 * u};
    clr(dev, 1, box, 1, 0xFF000000u, 1.0f, 0);
    LONG r[21][4]; int n = 0; unsigned div = nd == 3 ? 100 : nd == 2 ? 10 : 1;
    for (int d = 0; d < nd; d++, div /= 10) { unsigned m = seg[(v / div) % 10]; int x = x0 + d * (dw + gap), y = y0, hh = dh / 2;
        if (m & 1)  { r[n][0] = x; r[n][1] = y; r[n][2] = x + dw; r[n][3] = y + t; n++; }
        if (m & 2)  { r[n][0] = x + dw - t; r[n][1] = y; r[n][2] = x + dw; r[n][3] = y + hh + t / 2; n++; }
        if (m & 4)  { r[n][0] = x + dw - t; r[n][1] = y + hh - t / 2; r[n][2] = x + dw; r[n][3] = y + dh; n++; }
        if (m & 8)  { r[n][0] = x; r[n][1] = y + dh - t; r[n][2] = x + dw; r[n][3] = y + dh; n++; }
        if (m & 16) { r[n][0] = x; r[n][1] = y + hh - t / 2; r[n][2] = x + t; r[n][3] = y + dh; n++; }
        if (m & 32) { r[n][0] = x; r[n][1] = y; r[n][2] = x + t; r[n][3] = y + hh + t / 2; n++; }
        if (m & 64) { r[n][0] = x; r[n][1] = y + hh - t / 2; r[n][2] = x + dw; r[n][3] = y + hh + t / 2; n++; } }
    if (n) clr(dev, (DWORD)n, r, 1, v >= 58 ? 0xFF40E060u : v >= 50 ? 0xFFE8D040u : 0xFFFF5050u, 1.0f, 0);
    }
    if (sc) ((SRS_t)VT(dev, 57))(dev, 174, sc);
    if (swap) { if (rt) ((SRT_t)VT(dev, 37))(dev, 0, rt); } else if (haveVp) ((VP_t)VT(dev, 47))(dev, vp);
    if (rt) ((Rel_t)VT(rt, 2))(rt);
    ((Rel_t)VT(bb, 2))(bb);
}
/* v39: frame limiter. KOF XIII advances one game frame per screen refresh, so on a 120/144 Hz screen it runs
 * at double speed. After each shown frame, wait until 1/60 s has passed since the previous one. On a 60 Hz
 * screen vsync already takes that long and this never waits. */
static void fps_limit(void) {
    typedef BOOL (WINAPI *QP_t)(long long *); static QP_t qpc; static long long freq, next; static int init, said;
    if (cfgFpsLimit <= 0) return;
    if (!init) { init = 1; HMODULE k = GetModuleHandleA("kernel32.dll"); qpc = (QP_t)GetProcAddress(k, "QueryPerformanceCounter"); QP_t qf = (QP_t)GetProcAddress(k, "QueryPerformanceFrequency"); if (!qpc || !qf || !qf(&freq) || freq <= 0 || freq > 0xF0000000LL) qpc = 0; }
    if (!qpc) return;
    unsigned f32 = (unsigned)freq; long long now, step = (long long)(f32 / (unsigned)cfgFpsLimit), far = (long long)(f32 / 15u), ms2 = (long long)(f32 / 500u); qpc(&now);
    if (!next || now - next > far) next = now;          /* first frame, or we fell far behind: start over */
    next += step; if (fpsShift > 0) { next += step * fpsShift; fpsShift = 0; if (next > now + 2 * step) next = now + step; }
    if (next > now) { if (!said && frames > 300) { said = 1; lgraw("fps limit: this screen is faster than 60 Hz - holding the game to 60"); }
        for (;;) { qpc(&now); long long left = next - now; if (left <= 0) break; if (left > ms2) Sleep(1); } }
}
static HRESULT WINAPI hPresent(void *dev, const void *a, const void *b2, HWND w, const void *c) {
    HRESULT hr;
    RECT cr;
    HWND tw = w ? w : fixedWnd;
    if (rbSilent) return 0;
    if (cfgProbe == 2) { static int n; int pcs = 0; for (int i = 0; i < rbNObj; i++) pcs += rbTyp[i] == 1;
        if (pcs >= 2 && ++n == 300) { DWORD *fp; __asm__ volatile("movl %%ebp, %0" : "=r"(fp)); char t[300]; int k = wsprintfA(t, "rollback: present stack (thread %u):", pGCTI ? pGCTI() : 0);
            for (int i = 0; i < 16 && fp && (DWORD)fp > 0x10000 && k < 280; i++) { k += wsprintfA(t + k, " %06x", fp[1]); DWORD *nx = (DWORD *)fp[0]; if (nx <= fp) break; fp = nx; }
            lgraw(t); } }
    if (cfgProbe) probe_frame();
    sharpen_apply(dev);
    fps_draw(dev);
    if (cfgWindowed && cfgScale && !a && !b2 && tw) {
        hr = scaler_present(dev, tw);
        if (hr != 1) goto counted;          /* 1 = scaler unavailable, fall back below */
    }
    if (cfgWindowed && cfgKeepAspect && !a && !b2 && tw && GetClientRect(tw, &cr) && cr.right > 0 && cr.bottom > 0 &&
        cr.right * cfgRH != cr.bottom * cfgRW) {
        /* keep the game's 16:9 shape: draw into a centred box, black bars around it */
        RECT d;
        if (cr.right * cfgRH > cr.bottom * cfgRW) { int dw = cr.bottom * cfgRW / cfgRH; d.left = (cr.right - dw) / 2; d.right = d.left + dw; d.top = 0; d.bottom = cr.bottom; }
        else { int dh = cr.right * cfgRH / cfgRW; d.top = (cr.bottom - dh) / 2; d.bottom = d.top + dh; d.left = 0; d.right = cr.right; }
        hr = oPresent(dev, 0, &d, w, c);
        void *dc = GetDC(tw);
        if (dc) {
            void *black = GetStockObject(4 /*BLACK_BRUSH*/);
            RECT b1, b2r;
            if (d.left > 0) { b1.left = 0; b1.top = 0; b1.right = d.left; b1.bottom = cr.bottom; b2r.left = d.right; b2r.top = 0; b2r.right = cr.right; b2r.bottom = cr.bottom; }
            else { b1.left = 0; b1.top = 0; b1.right = cr.right; b1.bottom = d.top; b2r.left = 0; b2r.top = d.bottom; b2r.right = cr.right; b2r.bottom = cr.bottom; }
            FillRect(dc, &b1, black); FillRect(dc, &b2r, black);
            ReleaseDC(tw, dc);
        }
    } else hr = oPresent(dev, a, b2, w, c);
counted:
    fps_limit();
    frames++;
    static unsigned long nPresFail;
    if (hr < 0) nPresFail++;
    if (frames == 1 || frames == 60 || frames == 120 || frames == 300 || frames == 600 || frames % 18000 == 0 || (hr < 0 && nPresFail <= 5)) {
        static int errs;
        if (hr >= 0 || errs++ < 20) {
            char b[96];
            wsprintfA(b, "Present #%lu -> %08x (%lu ms since device)", frames, hr, GetTickCount() - t0);
            lg(b);
            diag_report();
        }
    }
    return hr;
}

/* IDirect3D9::CreateDevice hook */
typedef HRESULT(WINAPI *CreateDevice_t)(void *, UINT, UINT, HWND, DWORD, D3DPP *, void **);
static CreateDevice_t oCreateDevice;

static HRESULT WINAPI hCreateDevice(void *d3d, UINT adapter, UINT type, HWND focus, DWORD flags,
                                    D3DPP *pp, void **out) {
    char b[200];
    wsprintfA(b, "CreateDevice adapter=%u type=%u focus=%p behavior=%x", adapter, type, focus, flags);
    lg(b);
    logpp("  game asked", pp);
    D3DPP c = *pp;
    make_windowed(&c, focus);
    logpp("  using", &c);
    HRESULT hr = oCreateDevice(d3d, adapter, type, focus, flags, cfgWindowed ? &c : pp, out);
    if (hr >= 0) { curW = c.BackBufferWidth; curH = c.BackBufferHeight; }
    wsprintfA(b, "CreateDevice -> %08x", hr); lgraw(b);
    if (hr >= 0 && out && *out) {
        void **vt = *(void ***)*out;
        patch(vt, 16, (void *)hReset, (void **)&oReset);
        patch(vt, 17, (void *)hPresent, (void **)&oPresent);
        diag_hook(vt);
        t0 = GetTickCount();
        pad_start(pp->hDeviceWindow ? pp->hDeviceWindow : focus);
    }
    return hr;
}

void *WINAPI Direct3DCreate9(UINT sdk) {
    setup();
    typedef void *(WINAPI * f_t)(UINT);
    f_t f = real ? (f_t)GetProcAddress(real, "Direct3DCreate9") : 0;
    void *d3d = f ? f(sdk) : 0;
    char b[96]; wsprintfA(b, "Direct3DCreate9(%u) -> %p", sdk, d3d); lg(b);
    if (d3d) patch(*(void ***)d3d, 16, (void *)hCreateDevice, (void **)&oCreateDevice);
    if (!oDXT) hook_d3dx_iat();
    return d3d;
}

/* pass-through exports, so anything else that loads d3d9 keeps working */
static const char *fwd_names[] = {"Direct3DCreate9Ex","D3DPERF_BeginEvent","D3DPERF_EndEvent","D3DPERF_SetMarker","D3DPERF_SetRegion","D3DPERF_QueryRepeatFrame","D3DPERF_SetOptions","D3DPERF_GetStatus"};
void *fwd_ptrs[8];
void __cdecl fwd_resolve(int i) {
    setup();
    if (!fwd_ptrs[i]) fwd_ptrs[i] = real ? GetProcAddress(real, fwd_names[i]) : 0;
}
__asm__(".text\n"
".globl _Direct3DCreate9Ex\n_Direct3DCreate9Ex:\n pushal\n pushl $0\n call _fwd_resolve\n addl $4, %esp\n popal\n jmp *_fwd_ptrs+0\n"
".globl _D3DPERF_BeginEvent\n_D3DPERF_BeginEvent:\n pushal\n pushl $1\n call _fwd_resolve\n addl $4, %esp\n popal\n jmp *_fwd_ptrs+4\n"
".globl _D3DPERF_EndEvent\n_D3DPERF_EndEvent:\n pushal\n pushl $2\n call _fwd_resolve\n addl $4, %esp\n popal\n jmp *_fwd_ptrs+8\n"
".globl _D3DPERF_SetMarker\n_D3DPERF_SetMarker:\n pushal\n pushl $3\n call _fwd_resolve\n addl $4, %esp\n popal\n jmp *_fwd_ptrs+12\n"
".globl _D3DPERF_SetRegion\n_D3DPERF_SetRegion:\n pushal\n pushl $4\n call _fwd_resolve\n addl $4, %esp\n popal\n jmp *_fwd_ptrs+16\n"
".globl _D3DPERF_QueryRepeatFrame\n_D3DPERF_QueryRepeatFrame:\n pushal\n pushl $5\n call _fwd_resolve\n addl $4, %esp\n popal\n jmp *_fwd_ptrs+20\n"
".globl _D3DPERF_SetOptions\n_D3DPERF_SetOptions:\n pushal\n pushl $6\n call _fwd_resolve\n addl $4, %esp\n popal\n jmp *_fwd_ptrs+24\n"
".globl _D3DPERF_GetStatus\n_D3DPERF_GetStatus:\n pushal\n pushl $7\n call _fwd_resolve\n addl $4, %esp\n popal\n jmp *_fwd_ptrs+28\n"
);



static int patch_imm32(DWORD va, const unsigned char *op, int oplen, DWORD want, DWORD val);
/* HiRes mode 3: Flash (Scaleform) screens render natively too.
   - every movie viewport becomes the full screen
   - ActionScript's Stage.scaleMode = "noScale" is turned into showAll, so each 1280x720 movie scales to fit
     and its text is rasterized at the real size */
typedef void(__thiscall *MVP_t)(void *, int, int, int, int, int, int, int);
static void __fastcall hMovieVP(void *self, void *edx_, int bw, int bh, int l, int t, int w, int h, int fl) {
    (void)edx_;
    MVP_t orig = (MVP_t)(0x46E430 - 0x400000 + (unsigned char *)GetModuleHandleA(0));
    static int n;
    if (n++ < 8) { char b[128]; wsprintfA(b, "hires: movie viewport buf %dx%d at %d,%d size %dx%d", bw, bh, l, t, w, h); lgraw(b); }
    if (w <= 1280 && h <= 720) { l = l * cfgRW / 1280; t = t * cfgRH / 720; w = w * cfgRW / 1280; h = h * cfgRH / 720; }
    orig(self, cfgRW, cfgRH, l, t, w, h, fl);
}
static int apply_flash_native(void) {
    int t = 0;
    static const unsigned char push[] = {0x68};
    t += patch_imm32(0x6831BB, push, 1, 720, cfgRH) + patch_imm32(0x6831C0, push, 1, 1280, cfgRW)
       + patch_imm32(0x6831C9, push, 1, 720, cfgRH) + patch_imm32(0x6831CE, push, 1, 1280, cfgRW);
    unsigned char *c = (unsigned char *)GetModuleHandleA(0) + (0x69B758 - 0x400000);
    if (c[0] == 0xE8 && (DWORD)(0x69B758 + 5 + *(LONG *)(c + 1)) == 0x46E430) {
        DWORD old; VirtualProtect(c + 1, 4, 0x40, &old);
        *(LONG *)(c + 1) = (LONG)((unsigned char *)hMovieVP - (c + 5));
        VirtualProtect(c + 1, 4, old, &old); t++;
    }
    unsigned char *ns = (unsigned char *)GetModuleHandleA(0) + (0x7B7E98 - 0x400000);
    if (seq((char *)ns, "noScale")) { DWORD old; VirtualProtect(ns, 8, 0x40, &old); ns[6] = '_'; VirtualProtect(ns, 8, old, &old); t++; }
    return t;
}

/* HiRes mode 2: the game's own screen setup (two 1280x720 pairs in its config constructors) */
static int patch_imm32(DWORD va, const unsigned char *op, int oplen, DWORD want, DWORD val) {
    unsigned char *p = (unsigned char *)GetModuleHandleA(0) + (va - 0x400000);
    for (int i = 0; i < oplen; i++) if (p[i] != op[i]) return 0;
    if (*(DWORD *)(p + oplen) != want) return 0;
    DWORD old; VirtualProtect(p + oplen, 4, 0x40, &old); *(DWORD *)(p + oplen) = val; VirtualProtect(p + oplen, 4, old, &old);
    return 1;
}
static void apply_native_res(void) {
    static const unsigned char m0[] = {0xC7, 0x00}, m1[] = {0xC7, 0x41, 0x04};
    int n = patch_imm32(0x721C4A, m0, 2, 1280, cfgRW) + patch_imm32(0x721C53, m1, 3, 720, cfgRH)
          + patch_imm32(0x49C5EA, m0, 2, 1280, cfgRW) + patch_imm32(0x49C5F3, m1, 3, 720, cfgRH);
    int t = cfgHiMode == 3 ? apply_flash_native() : 0;
    char b[120]; wsprintfA(b, "hires: game screen setup set to %dx%d (%d/4 patched, flash-native %d/6)", cfgRW, cfgRH, n, t); lgraw(b);
}

/* ---------- v1.0.5: log folder ----------
 * spicekof2x.log is started fresh every time the game starts. Before that happens, the log of the previous run is moved
 * to logs\spicekof2x_<date>_<time>.log (the time it was last written), so a match that went wrong can still be looked at
 * after the game was started again. The 30 newest are kept. Only files this code names itself are ever deleted. */
typedef struct { DWORD attr; DWORD ct[2], at[2], wt[2]; DWORD sizeHi, sizeLo, r0, r1; char name[260]; char alt[14]; WORD pad; } LogFind;
typedef struct { WORD y, mo, dow, d, h, mi, s, ms; } LogTime;
IMPORT HANDLE WINAPI FindFirstFileA(const char *, LogFind *); IMPORT BOOL WINAPI FindNextFileA(HANDLE, LogFind *); IMPORT BOOL WINAPI FindClose(HANDLE);
IMPORT BOOL WINAPI FileTimeToLocalFileTime(const DWORD *, DWORD *); IMPORT BOOL WINAPI FileTimeToSystemTime(const DWORD *, LogTime *);
IMPORT BOOL WINAPI CreateDirectoryA(const char *, void *); IMPORT BOOL WINAPI MoveFileExA(const char *, const char *, DWORD); IMPORT BOOL WINAPI DeleteFileA(const char *);
static void log_archive(void) {
    static LogFind fd; LogTime st; DWORD lt[2]; char dir[300], stem[40], dst[400], pat[340]; int i, slash = 0, dot = 0, n = 0;
    HANDLE f = FindFirstFileA(logpath, &fd); if (f == (HANDLE)-1) return; FindClose(f);
    if (!fd.sizeLo && !fd.sizeHi) return;                                             /* nothing was written last time */
    for (i = 0; logpath[i]; i++) { if (logpath[i] == '\\') slash = i; if (logpath[i] == '.') dot = i; }
    if (dot <= slash || dot - slash - 1 >= (int)sizeof stem) return;
    for (i = 0; i <= slash; i++) dir[i] = logpath[i]; dir[i] = 0;
    for (i = 0; i < dot - slash - 1; i++) stem[i] = logpath[slash + 1 + i]; stem[i] = 0;
    if (!FileTimeToLocalFileTime(fd.wt, lt) || !FileTimeToSystemTime(lt, &st)) return;
    wsprintfA(dst, "%slogs", dir); CreateDirectoryA(dst, 0);
    wsprintfA(dst, "%slogs\\%s_%04u-%02u-%02u_%02u-%02u-%02u.log", dir, stem, st.y, st.mo, st.d, st.h, st.mi, st.s);
    if (!MoveFileExA(logpath, dst, 1 /*replace*/)) return;                            /* could not be moved: it is simply overwritten as before */
    /* keep the 30 newest of this profile: the names sort by time, so the smallest name is the oldest */
    wsprintfA(pat, "%slogs\\%s_20??-??-??_??-??-??.log", dir, stem);
    for (int pass = 0; pass < 40; pass++) { char oldest[260]; oldest[0] = 0; n = 0;
        f = FindFirstFileA(pat, &fd); if (f == (HANDLE)-1) break;
        do { int k = 0, less = 0; n++; if (!oldest[0]) less = 1; else { while (fd.name[k] && fd.name[k] == oldest[k]) k++; less = (unsigned char)fd.name[k] < (unsigned char)oldest[k]; }
             if (less) { for (k = 0; k < 259 && fd.name[k]; k++) oldest[k] = fd.name[k]; oldest[k] = 0; } } while (FindNextFileA(f, &fd));
        FindClose(f);
        if (n <= 30 || !oldest[0]) break;
        wsprintfA(dst, "%slogs\\%s", dir, oldest); if (!DeleteFileA(dst)) break; }
}

BOOL WINAPI _DllMainCRTStartup(HMODULE h, DWORD reason, void *r) {
    if (reason == 0 && !r) { /* FreeLibrary only */ } else if (reason == 0) kof_die();   /* process exit: skip the rest of the teardown */
    if (reason == 1) {
        init_paths();
        log_archive();
        { HANDLE h = CreateFileA(logpath, 0x40000000, 3, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0); if (h != (HANDLE)-1) CloseHandle(h); }
        SetProcessDPIAware();
        lgraw("---- spicekof2x v1.0.5 (protocol 3, KOF XIII Climax) ----");
        trace_hooks();
        hook_d3dx_iat();
        if (cfgProbe) probe_hooks();
        if (cfgProbe == 2) rb_install();
        if (cfgHiMode >= 2) apply_native_res();
    }
    return 1;
}
