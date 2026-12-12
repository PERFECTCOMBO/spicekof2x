/* spicekof2x launcher - a Windows 11 style front end for KOF XIII Climax (Type X2) + the spicekof2x mod.
 * Custom drawn (GDI text + GDI+ shapes), follows the system light/dark theme and accent colour, per-monitor DPI.
 * Everything is stored in spicekof2x.ini next to game.exe. */
typedef unsigned int UINT, DWORD, BOOL;
typedef unsigned short WORD;
typedef unsigned char BYTE;
typedef long LONG, LRESULT;
typedef void *HANDLE, *HWND, *HMODULE, *HINSTANCE, *HMENU, *HFONT, *HBRUSH, *HICON, *HCURSOR, *HDC, *HGDIOBJ, *HBITMAP;
typedef unsigned int WPARAM; typedef long LPARAM; typedef long LPARAM_;
#define WINAPI __stdcall
#define IMPORT __declspec(dllimport)
typedef LRESULT(WINAPI *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct { UINT style; WNDPROC proc; int cls, wnd; HINSTANCE inst; HICON icon; HCURSOR cur; HBRUSH bg; const char *menu, *name; } WNDCLASSA;
typedef struct { HWND hwnd; UINT msg; WPARAM w; LPARAM l; DWORD t; LONG x, y; } MSG;
typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { LONG x, y; } POINT;
typedef struct { LONG cx, cy; } SIZE;
typedef struct { HDC hdc; BOOL erase; RECT rc; BOOL r1, r2; BYTE res[32]; } PAINTSTRUCT;
IMPORT HMODULE WINAPI GetModuleHandleA(const char *);
IMPORT DWORD WINAPI GetModuleFileNameA(HMODULE, char *, DWORD);
IMPORT UINT WINAPI GetPrivateProfileIntA(const char *, const char *, int, const char *);
IMPORT DWORD WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, DWORD, const char *);
IMPORT BOOL WINAPI WritePrivateProfileStringA(const char *, const char *, const char *, const char *);
IMPORT DWORD WINAPI GetTickCount(void);
IMPORT void WINAPI ExitProcess(UINT);
IMPORT HMODULE WINAPI LoadLibraryA(const char *);
IMPORT void *WINAPI GetProcAddress(HMODULE, const char *);
IMPORT int __cdecl wsprintfA(char *, const char *, ...);
IMPORT WORD WINAPI RegisterClassA(const WNDCLASSA *);
IMPORT HWND WINAPI CreateWindowExA(DWORD, const char *, const char *, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void *);
IMPORT LRESULT WINAPI DefWindowProcA(HWND, UINT, WPARAM, LPARAM);
IMPORT BOOL WINAPI GetMessageA(MSG *, HWND, UINT, UINT);
IMPORT BOOL WINAPI TranslateMessage(const MSG *);
IMPORT LRESULT WINAPI DispatchMessageA(const MSG *);
IMPORT void WINAPI PostQuitMessage(int);
IMPORT UINT WINAPI SetTimer(HWND, UINT, UINT, void *);
IMPORT HCURSOR WINAPI LoadCursorA(HINSTANCE, const char *);
IMPORT HICON WINAPI LoadIconA(HINSTANCE, const char *);
IMPORT HWND WINAPI FindWindowA(const char *, const char *);
IMPORT BOOL WINAPI SetForegroundWindow(HWND);
IMPORT BOOL WINAPI GetWindowRect(HWND, RECT *);
IMPORT BOOL WINAPI ReleaseCapture(void);
IMPORT BOOL WINAPI SetWindowPos(HWND, HWND, int, int, int, int, UINT);
IMPORT const char *WINAPI GetCommandLineA(void);
IMPORT int WINAPI MessageBoxA(HWND, const char *, const char *, UINT);
IMPORT BOOL WINAPI AdjustWindowRect(RECT *, DWORD, BOOL);
IMPORT int WINAPI GetSystemMetrics(int);
IMPORT BOOL WINAPI InvalidateRect(HWND, const RECT *, BOOL);
IMPORT HDC WINAPI BeginPaint(HWND, PAINTSTRUCT *);
IMPORT BOOL WINAPI EndPaint(HWND, const PAINTSTRUCT *);
IMPORT BOOL WINAPI GetClientRect(HWND, RECT *);
IMPORT int WINAPI FillRect(HDC, const RECT *, HBRUSH);
IMPORT HDC WINAPI GetDC(HWND);
IMPORT int WINAPI ReleaseDC(HWND, HDC);
IMPORT BOOL WINAPI SetProcessDPIAware(void);
IMPORT BOOL WINAPI DestroyWindow(HWND);
IMPORT HWND WINAPI SetCapture(HWND);
IMPORT BOOL WINAPI EnumDisplayMonitors(void *, const RECT *, BOOL(WINAPI *)(void *, void *, RECT *, LPARAM_), LPARAM_);
IMPORT BOOL WINAPI GetMonitorInfoA(void *, void *);
IMPORT HFONT WINAPI CreateFontA(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, const char *);
IMPORT HGDIOBJ WINAPI SelectObject(HDC, HGDIOBJ);
IMPORT BOOL WINAPI DeleteObject(HGDIOBJ);
IMPORT HDC WINAPI CreateCompatibleDC(HDC);
IMPORT BOOL WINAPI DeleteDC(HDC);
IMPORT HBITMAP WINAPI CreateCompatibleBitmap(HDC, int, int);
IMPORT BOOL WINAPI BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD);
IMPORT int WINAPI SetBkMode(HDC, int);
IMPORT DWORD WINAPI SetTextColor(HDC, DWORD);
IMPORT BOOL WINAPI TextOutA(HDC, int, int, const char *, int);
IMPORT BOOL WINAPI GetTextExtentPoint32A(HDC, const char *, int, SIZE *);
IMPORT int WINAPI GetDeviceCaps(HDC, int);
IMPORT HGDIOBJ WINAPI GetStockObject(int);
IMPORT DWORD WINAPI SetDCBrushColor(HDC, DWORD);
IMPORT HINSTANCE WINAPI ShellExecuteA(HWND, const char *, const char *, const char *, const char *, int);
typedef struct { DWORD cb; char *r, *desk, *title; DWORD x, y, xs, ys, xc, yc, fill, flags; WORD show, r2; void *r3; HANDLE in, out, err; } SI_;
typedef struct { HANDLE hp, ht; DWORD pid, tid; } PI_;
IMPORT BOOL WINAPI CreateProcessA(const char *, char *, void *, void *, BOOL, DWORD, void *, const char *, SI_ *, PI_ *);
IMPORT BOOL WINAPI CloseHandle(HANDLE);
/* winmm is loaded from the system folder at start (dll_lockdown below), not imported */
#define PADMAP_NO_IMPORTS
static UINT (WINAPI *p_joyGetPosEx)(UINT, void *);
static UINT (WINAPI *p_joyGetNumDevs)(void);
#define joyGetPosEx(a, b) p_joyGetPosEx((a), (b))
#define joyGetNumDevs() p_joyGetNumDevs()
#include "padmap.h"
#include "mini_crt.h"
#include "migrate.h"

/* ---- APIs looked up at run time (keeps the import libraries small) ---- */
/* audit (v1.0.3): every library the launcher loads by name comes from the Windows system folder (0x800 =
 * LOAD_LIBRARY_SEARCH_SYSTEM32), never from the game folder or the current directory. The statically imported ones
 * (kernel32, user32, gdi32, shell32) are "known DLLs", which Windows always takes from its own folder; winmm is not one of
 * those, so its functions are loaded here as well instead of being imported. */
IMPORT HMODULE WINAPI LoadLibraryExA(const char *, HANDLE, DWORD);
/* v1.0.4: Windows functions come from the import table like in any ordinary program (SIMP = the import-table slot of a
 * function). dyn() is left for the two functions that do not exist on older Windows. */
/* The load configuration Windows reads before it resolves the import table. Its DependentLoadFlags = 0x800
 * (LOAD_LIBRARY_SEARCH_SYSTEM32): every DLL in the import table is taken from the Windows system folder, never from the
 * folder the launcher sits in. (Programs built with the usual runtime get this structure from it; this one has none.) */
const struct { DWORD Size, TimeDateStamp; WORD Major, Minor; DWORD GlobalFlagsClear, GlobalFlagsSet, CsTimeout, DeCommitBlock, DeCommitTotal, LockPrefixTable, MaxAlloc, VmThreshold, HeapFlags, AffinityMask;
               WORD CSDVersion, DependentLoadFlags; DWORD EditList, SecurityCookie, SEHandlerTable, SEHandlerCount; } _load_config_used = { 72, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x800, 0, 0, 0, 0 };
#define SIMP(n) ({ extern void *_imp__##n; _imp__##n; })
static void *dyn(const char *dll, const char *fn) { HMODULE m = LoadLibraryExA(dll, 0, 0x800); return m ? GetProcAddress(m, fn) : 0; }
static HMODULE secb_loadsys(const char *n) { return LoadLibraryExA(n, 0, 0x800); }
#define SECB_LOADSYS secb_loadsys
#include "secb_cng.h"
static UINT (WINAPI *joyGetDevCapsA)(UINT, void *, UINT);
static UINT (WINAPI *timeBeginPeriod)(UINT);
static UINT WINAPI joy_none3(UINT a, void *b, UINT c) { (void)a; (void)b; (void)c; return 1; }
static UINT WINAPI joy_none2(UINT a, void *b) { (void)a; (void)b; return 1; }
static UINT WINAPI joy_none0(void) { return 0; }
static UINT WINAPI time_none(UINT a) { (void)a; return 0; }
static void dll_lockdown(void) {
    BOOL (WINAPI *sdd)(DWORD) = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetDefaultDllDirectories");
    BOOL (WINAPI *sd)(const char *) = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetDllDirectoryA");
    if (sdd) sdd(0x800); if (sd) sd("");
    joyGetDevCapsA = SIMP(joyGetDevCapsA); timeBeginPeriod = SIMP(timeBeginPeriod);
    p_joyGetPosEx = SIMP(joyGetPosEx); p_joyGetNumDevs = SIMP(joyGetNumDevs);
    if (!joyGetDevCapsA) joyGetDevCapsA = joy_none3; if (!timeBeginPeriod) timeBeginPeriod = time_none; if (!p_joyGetPosEx) p_joyGetPosEx = joy_none2; if (!p_joyGetNumDevs) p_joyGetNumDevs = joy_none0;
}

static BOOL (WINAPI *pTextOutW)(HDC, int, int, const WORD *, int);
static BOOL (WINAPI *pGetTextExtentPoint32W)(HDC, const WORD *, int, SIZE *);
static int (WINAPI *pDrawTextA)(HDC, const char *, int, RECT *, UINT);
static int (WINAPI *pDrawTextW)(HDC, const WORD *, int, RECT *, UINT);
static int (WINAPI *pMessageBoxW)(HWND, const WORD *, const WORD *, UINT);
static WORD (WINAPI *pGetUserDefaultUILanguage)(void);
static int (WINAPI *pGetTextFaceA)(HDC, int, char *);
static int (WINAPI *pIntersectClipRect)(HDC, int, int, int, int);
static int (WINAPI *pSelectClipRgn)(HDC, void *);
static BOOL (WINAPI *pOpenClipboard)(HWND); static BOOL (WINAPI *pCloseClipboard)(void); static BOOL (WINAPI *pEmptyClipboard)(void);
static HANDLE (WINAPI *pGetClipboardData)(UINT); static HANDLE (WINAPI *pSetClipboardData)(UINT, HANDLE);
static HANDLE (WINAPI *pGlobalAlloc)(UINT, DWORD); static void *(WINAPI *pGlobalLock)(HANDLE); static BOOL (WINAPI *pGlobalUnlock)(HANDLE);
static BOOL (WINAPI *pSetCurrentDirectoryA)(const char *);
static short (WINAPI *pGetKeyState)(int);
static UINT (WINAPI *pGetDpiForWindow)(HWND);
static long (WINAPI *pDwmSetWindowAttribute)(HWND, DWORD, const void *, DWORD);
static long (WINAPI *pRegGetValueA)(HANDLE, const char *, const char *, DWORD, DWORD *, void *, DWORD *);
/* GDI+ flat API */
static int (WINAPI *gpStartup)(DWORD *, const void *, void *);
static int (WINAPI *gpFromHDC)(HDC, void **); static int (WINAPI *gpDelG)(void *);
static int (WINAPI *gpSmooth)(void *, int); static int (WINAPI *gpPixOff)(void *, int);
static int (WINAPI *gpBrush)(DWORD, void **); static int (WINAPI *gpDelBrush)(void *);
static int (WINAPI *gpPen)(DWORD, float, int, void **); static int (WINAPI *gpDelPen)(void *);
static int (WINAPI *gpPath)(int, void **); static int (WINAPI *gpDelPath)(void *);
static int (WINAPI *gpArc)(void *, float, float, float, float, float, float); static int (WINAPI *gpClose)(void *);
static int (WINAPI *gpFillPath)(void *, void *, void *); static int (WINAPI *gpDrawPath)(void *, void *, void *);
static int (WINAPI *gpFillEllipse)(void *, void *, float, float, float, float);
static int (WINAPI *gpLine)(void *, void *, float, float, float, float);
static int (WINAPI *gpSetClipI)(void *, int, int, int, int, int); static int (WINAPI *gpResetClip)(void *);
static int gpOK;
static void load_apis(void) {
    pTextOutW = SIMP(TextOutW); pGetTextExtentPoint32W = SIMP(GetTextExtentPoint32W);
    pGetTextFaceA = SIMP(GetTextFaceA); pIntersectClipRect = SIMP(IntersectClipRect); pSelectClipRgn = SIMP(SelectClipRgn);
    pDrawTextA = SIMP(DrawTextA); pDrawTextW = SIMP(DrawTextW); pMessageBoxW = SIMP(MessageBoxW); pGetUserDefaultUILanguage = SIMP(GetUserDefaultUILanguage);
    pOpenClipboard = SIMP(OpenClipboard); pCloseClipboard = SIMP(CloseClipboard); pEmptyClipboard = SIMP(EmptyClipboard);
    pGetClipboardData = SIMP(GetClipboardData); pSetClipboardData = SIMP(SetClipboardData);
    pGlobalAlloc = SIMP(GlobalAlloc); pGlobalLock = SIMP(GlobalLock); pGlobalUnlock = SIMP(GlobalUnlock);
    pSetCurrentDirectoryA = SIMP(SetCurrentDirectoryA);
    pGetKeyState = SIMP(GetKeyState); pGetDpiForWindow = dyn("user32.dll", "GetDpiForWindow");
    pDwmSetWindowAttribute = SIMP(DwmSetWindowAttribute);
    pRegGetValueA = SIMP(RegGetValueA);
    gpStartup = SIMP(GdiplusStartup); gpFromHDC = SIMP(GdipCreateFromHDC); gpDelG = SIMP(GdipDeleteGraphics);
    gpSmooth = SIMP(GdipSetSmoothingMode); gpPixOff = SIMP(GdipSetPixelOffsetMode);
    gpBrush = SIMP(GdipCreateSolidFill); gpDelBrush = SIMP(GdipDeleteBrush); gpPen = SIMP(GdipCreatePen1); gpDelPen = SIMP(GdipDeletePen);
    gpPath = SIMP(GdipCreatePath); gpDelPath = SIMP(GdipDeletePath); gpArc = SIMP(GdipAddPathArc); gpClose = SIMP(GdipClosePathFigure);
    gpFillPath = SIMP(GdipFillPath); gpDrawPath = SIMP(GdipDrawPath); gpFillEllipse = SIMP(GdipFillEllipse); gpLine = SIMP(GdipDrawLine);
    gpSetClipI = SIMP(GdipSetClipRectI); gpResetClip = SIMP(GdipResetClip);
    if (gpStartup && gpFromHDC && gpDelG && gpSmooth && gpPixOff && gpBrush && gpDelBrush && gpPen && gpDelPen && gpPath && gpDelPath && gpArc && gpClose && gpFillPath && gpDrawPath && gpFillEllipse && gpLine) {
        DWORD tok = 0; DWORD in[4] = {1, 0, 0, 0};
        gpOK = gpStartup(&tok, in, 0) == 0;
    }
}

/* ---- theme: colours are 0xRRGGBB ---- */
typedef struct { DWORD bg, card, cardB, cardH, ctl, ctlH, ctlB, text, text2, text3, line, navSel, navH, pop, popB, accent, accentH, onAccent, good, bad; int dark; } Theme;
static Theme T;
static DWORD mixc(DWORD a, DWORD b, int pct) {   /* pct of b */
    int r = ((a >> 16) & 255) * (100 - pct) + ((b >> 16) & 255) * pct, g = ((a >> 8) & 255) * (100 - pct) + ((b >> 8) & 255) * pct, bl = (a & 255) * (100 - pct) + (b & 255) * pct;
    return ((DWORD)(r / 100) << 16) | ((DWORD)(g / 100) << 8) | (DWORD)(bl / 100);
}
static void load_theme(void) {
    DWORD light = 0, acc = 0, sz = 4; int haveAcc = 0;
    if (pRegGetValueA) {
        if (pRegGetValueA((HANDLE)0x80000001u, "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", "AppsUseLightTheme", 0x10, 0, &light, &sz) != 0) light = 0;
        sz = 4; haveAcc = pRegGetValueA((HANDLE)0x80000001u, "Software\\Microsoft\\Windows\\DWM", "AccentColor", 0x10, 0, &acc, &sz) == 0;
    }
    DWORD a = haveAcc ? (((acc & 255) << 16) | (acc & 0xff00) | ((acc >> 16) & 255)) : 0x0078D4;
    T.dark = !light;
    if (T.dark) { T.bg = 0x202020; T.card = 0x2B2B2B; T.cardB = 0x1D1D1D; T.cardH = 0x323232; T.ctl = 0x373737; T.ctlH = 0x414141; T.ctlB = 0x454545;
        T.text = 0xFFFFFF; T.text2 = 0xC8C8C8; T.text3 = 0x7C7C7C; T.line = 0x3A3A3A; T.navSel = 0x2F2F2F; T.navH = 0x292929; T.pop = 0x2C2C2C; T.popB = 0x484848;
        T.accent = mixc(a, 0xFFFFFF, 42); T.accentH = mixc(a, 0xFFFFFF, 34); T.onAccent = 0x000000; T.good = 0x6CCB5F; T.bad = 0xFF99A4; }
    else { T.bg = 0xF3F3F3; T.card = 0xFBFBFB; T.cardB = 0xE5E5E5; T.cardH = 0xF6F6F6; T.ctl = 0xFFFFFF; T.ctlH = 0xF7F7F7; T.ctlB = 0xCFCFCF;
        T.text = 0x1B1B1B; T.text2 = 0x5D5D5D; T.text3 = 0xA3A3A3; T.line = 0xE2E2E2; T.navSel = 0xE9E9E9; T.navH = 0xEDEDED; T.pop = 0xF9F9F9; T.popB = 0xD2D2D2;
        T.accent = mixc(a, 0x000000, 18); T.accentH = mixc(a, 0x000000, 8); T.onAccent = 0xFFFFFF; T.good = 0x0F7B0F; T.bad = 0xC42B1C; }
}
#define CR(c) ((((c) >> 16) & 255) | ((c) & 0xff00) | (((c) & 255) << 16))

/* ---- drawing ---- */
static HWND hwnd; static HDC g; static void *gg;
static int S100 = 100;
#define SC(x) ((x) * S100 / 100)
static HFONT fBody, fBold, fCap, fTitle, fSub, fIcon, fIconSm, fCode;
static void fill(int x, int y, int w, int h, DWORD c) { RECT r = {x, y, x + w, y + h}; SetDCBrushColor(g, CR(c)); FillRect(g, &r, (HBRUSH)GetStockObject(18)); }
static void *rpath(float x, float y, float w, float h, float r) {
    void *p = 0; if (gpPath(0, &p) != 0) return 0; float d = r * 2;
    if (d > w) d = w; if (d > h) d = h;
    gpArc(p, x, y, d, d, 180, 90); gpArc(p, x + w - d, y, d, d, 270, 90); gpArc(p, x + w - d, y + h - d, d, d, 0, 90); gpArc(p, x, y + h - d, d, d, 90, 90); gpClose(p);
    return p;
}
/* rounded rectangle: fill colour, optional 1px border (pass 0x1000000 for none) */
#define NOC 0x1000000u
static void rrect(int x, int y, int w, int h, int r, DWORD fillc, DWORD border) {
    if (w <= 0 || h <= 0) return;
    if (!gpOK || !gg) { if (border != NOC) { fill(x, y, w, h, border); fill(x + 1, y + 1, w - 2, h - 2, fillc == NOC ? T.bg : fillc); } else if (fillc != NOC) fill(x, y, w, h, fillc); return; }
    if (fillc != NOC) { void *p = rpath((float)x, (float)y, (float)w, (float)h, (float)r), *b = 0;
        if (p && gpBrush(0xFF000000u | fillc, &b) == 0) { gpFillPath(gg, b, p); gpDelBrush(b); } if (p) gpDelPath(p); }
    if (border != NOC) { void *p = rpath((float)x + 0.5f, (float)y + 0.5f, (float)(w - 1), (float)(h - 1), (float)r), *pn = 0;
        if (p && gpPen(0xFF000000u | border, 1.0f, 2, &pn) == 0) { gpDrawPath(gg, pn, p); gpDelPen(pn); } if (p) gpDelPath(p); }
}
static void circle(int x, int y, int d, DWORD c) {
    if (!gpOK || !gg) { fill(x, y, d, d, c); return; }
    void *b = 0; if (gpBrush(0xFF000000u | c, &b) == 0) { gpFillEllipse(gg, b, (float)x, (float)y, (float)d, (float)d); gpDelBrush(b); }
}
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, const char *s, int cap) { int i = 0; for (; s[i] && i < cap - 1; i++) d[i] = s[i]; d[i] = 0; }
#include "lang.h"
/* v1.0.5: every piece of text goes through TR() (lang.h) and is drawn as Unicode; the source keeps the English text as the key */
static WORD tbuf[1200];
static int t16(const char *s) { return u8w(TR(s), tbuf, 1200); }
static int textw(const char *s, HFONT f) { SIZE z = {0, 0}; int n = t16(s); SelectObject(g, f); pGetTextExtentPoint32W(g, tbuf, n, &z); return z.cx; }
static int texth(HFONT f) { SIZE z = {0, 0}; SelectObject(g, f); GetTextExtentPoint32A(g, "Ag", 2, &z); return z.cy; }
static void text(int x, int y, const char *s, DWORD c, HFONT f) { int n = t16(s); SelectObject(g, f); SetTextColor(g, CR(c)); pTextOutW(g, x, y, tbuf, n); }
static void textv(int x, int y, int h, const char *s, DWORD c, HFONT f) { text(x, y + (h - texth(f)) / 2, s, c, f); }
static HFONT fCapF(void);
static void textc(int x, int y, int w, int h, const char *s, DWORD c, HFONT f) { if (textw(s, f) > w - 4) f = fCapF(); text(x + (w - textw(s, f)) / 2, y + (h - texth(f)) / 2, s, c, f); }
/* one line, cut with "..." when it does not fit */
static void textclip(int x, int y, int w, const char *s, DWORD c, HFONT f) {
    if (w <= 0) return;
    int n = t16(s); SelectObject(g, f); SetTextColor(g, CR(c));
    RECT r = {x, y, x + w, y + texth(f) + 2}; pDrawTextW(g, tbuf, n, &r, 0x20 | 0x8000 | 0x800);
}
/* up to maxLines lines, broken at words; returns the number of lines used */
static int textwrap(int x, int y, int w, int maxLines, const char *s, DWORD c, HFONT f) {
    if (w <= 0) return 1;
    int n = t16(s), lh = texth(f), lines; SelectObject(g, f); SetTextColor(g, CR(c));
    RECT m = {x, y, x + w, y + lh}; pDrawTextW(g, tbuf, n, &m, 0x10 | 0x400 | 0x800);
    lines = (m.bottom - m.top + lh / 2) / (lh > 0 ? lh : 1); if (lines < 1) lines = 1; if (lines > maxLines) lines = maxLines;
    if (lines == 1) { RECT r = {x, y, x + w, y + lh + 2}; pDrawTextW(g, tbuf, n, &r, 0x20 | 0x8000 | 0x800); }
    else { RECT r = {x, y, x + w, y + lines * lh + 1}; pDrawTextW(g, tbuf, n, &r, 0x10 | 0x2000 | 0x8000 | 0x800); }
    return lines;
}
static WORD mbA[2600], mbB[120];
static int msgbox(const char *body, const char *title, UINT fl) { u8w(TR(body), mbA, 2600); u8w(TR(title), mbB, 120); return pMessageBoxW(hwnd, mbA, mbB, fl); }
static void icon(int x, int y, int w, int h, WORD cp, DWORD c, HFONT f) {
    if (!pTextOutW || !pGetTextExtentPoint32W) return;
    SIZE z = {0, 0}; SelectObject(g, f); pGetTextExtentPoint32W(g, &cp, 1, &z); SetTextColor(g, CR(c));
    pTextOutW(g, x + (w - z.cx) / 2, y + (h - z.cy) / 2, &cp, 1);
}
enum { I_HOME = 0xE80F, I_GLOBE = 0xE774, I_GAME = 0xE7FC, I_TV = 0xE7F4, I_GEAR = 0xE713, I_INFO = 0xE946, I_PLAY = 0xE768, I_COPY = 0xE8C8, I_PASTE = 0xE77F,
       I_CHEV = 0xE70D, I_VOL = 0xE767, I_FOLDER = 0xE8B7, I_KEYB = 0xE765, I_PEOPLE = 0xE716, I_CLOCK = 0xE823, I_SYNC = 0xE895, I_LANG = 0xE775, I_ZOOM = 0xE71E, I_DOC = 0xE8A5, I_STICK = 0xE7FC };
static HFONT mkfont(int px, int weight, const char *face, const char *fallback) {
    HFONT f = CreateFontA(-SC(px), 0, 0, 0, weight, 0, 0, 0, 1, 0, 0, 5 /*CLEARTYPE*/, 0, face);
    if (pGetTextFaceA) { HDC dc = GetDC(0); HGDIOBJ o = SelectObject(dc, f); char got[64] = ""; pGetTextFaceA(dc, 64, got); SelectObject(dc, o); ReleaseDC(0, dc);
        int same = 1; for (int i = 0; face[i] || got[i]; i++) if ((face[i] | 32) != (got[i] | 32)) { same = 0; break; }
        if (!same) { DeleteObject(f); f = CreateFontA(-SC(px), 0, 0, 0, weight, 0, 0, 0, 1, 0, 0, 5, 0, fallback); } }
    return f;
}
static HFONT fKo, fZh;   /* for the names of Korean and Chinese in the language list, whatever the current language is */
static void make_fonts(void) {
    HFONT *all[] = {&fBody, &fBold, &fCap, &fTitle, &fSub, &fIcon, &fIconSm, &fCode, &fKo, &fZh};
    for (int i = 0; i < 10; i++) if (*all[i]) { DeleteObject(*all[i]); *all[i] = 0; }
    const char *t1 = "Segoe UI Variable Text", *t2 = "Segoe UI Variable Small", *t3 = "Segoe UI Variable Display", *fb = "Segoe UI";
    if (uiLang == LANG_KO) { t1 = t2 = t3 = "Malgun Gothic"; } else if (uiLang == LANG_ZH) { t1 = t2 = t3 = "Microsoft YaHei UI"; }
    fBody = mkfont(14, 400, t1, fb); fBold = mkfont(14, 600, t1, fb);
    fCap = mkfont(12, 400, t2, fb); fTitle = mkfont(28, 600, t3, fb);
    fSub = mkfont(20, 600, t3, fb); fIcon = mkfont(16, 400, "Segoe Fluent Icons", "Segoe MDL2 Assets");
    fIconSm = mkfont(10, 400, "Segoe Fluent Icons", "Segoe MDL2 Assets"); fCode = mkfont(26, 600, "Cascadia Mono", "Consolas");
    fKo = mkfont(14, 400, "Malgun Gothic", fb); fZh = mkfont(14, 400, "Microsoft YaHei UI", fb);
}
static HFONT fCapF(void) { return fCap; }
