/* Minimal C runtime for GGPO inside spicekof2x's d3d9.dll (no MSVC CRT available). */
#include <stddef.h>
#include <stdarg.h>
typedef unsigned long DWORD; typedef void *HANDLE;
__declspec(dllimport) HANDLE __stdcall GetProcessHeap(void);
__declspec(dllimport) void *__stdcall HeapAlloc(HANDLE, DWORD, size_t);
__declspec(dllimport) void *__stdcall HeapReAlloc(HANDLE, DWORD, void *, size_t);
__declspec(dllimport) int __stdcall HeapFree(HANDLE, DWORD, void *);
__declspec(dllimport) void __stdcall ExitProcess(unsigned);
__declspec(dllimport) void __stdcall OutputDebugStringA(const char *);

void *malloc(size_t n) { return HeapAlloc(GetProcessHeap(), 0, n ? n : 1); }
void *calloc(size_t a, size_t b) { return HeapAlloc(GetProcessHeap(), 8 /*ZERO*/, a * b ? a * b : 1); }
void *realloc(void *p, size_t n) { return p ? HeapReAlloc(GetProcessHeap(), 0, p, n ? n : 1) : malloc(n); }
void free(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
void exit(int c) { OutputDebugStringA("GGPO: fatal assertion\n"); ExitProcess((unsigned)c); }
static unsigned long rseed = 1;
void srand(unsigned s) { rseed = s; }
int rand(void) { rseed = rseed * 214013 + 2531011; return (rseed >> 16) & 0x7fff; }
int abs(int x) { return x < 0 ? -x : x; }
int atoi(const char *s) { int n = 0, neg = 0; while (*s == ' ') s++; if (*s == '-') { neg = 1; s++; } while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0'); return neg ? -n : n; }
__attribute__((no_builtin)) int memcmp(const void *a, const void *b, size_t n) { const unsigned char *x = a, *y = b; for (; n; n--, x++, y++) if (*x != *y) return *x - *y; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { if (*a != *b) return (unsigned char)*a - (unsigned char)*b; if (!*a) return 0; } return 0; }
int _stricmp(const char *a, const char *b) { for (;; a++, b++) { int x = *a | (*a >= 'A' && *a <= 'Z' ? 32 : 0), y = *b | (*b >= 'A' && *b <= 'Z' ? 32 : 0); if (x != y || !x) return x - y; } }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++) != 0) {} return r; }
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
int strcpy_s(char *d, size_t n, const char *s) { size_t i = 0; if (!n) return 22; for (; i + 1 < n && s[i]; i++) d[i] = s[i]; d[i] = 0; return 0; }
int strncat_s(char *d, size_t n, const char *s, size_t c) { size_t l = strlen(d), i = 0; for (; l + 1 < n && i < c && s[i]; i++) d[l++] = s[i]; if (n) d[l < n ? l : n - 1] = 0; return 0; }
__attribute__((no_builtin)) void *memmove(void *d, const void *s, size_t n) { unsigned char *a = d; const unsigned char *b = s; if (a < b) while (n--) *a++ = *b++; else { a += n; b += n; while (n--) *--a = *--b; } return d; }

/* 64-bit divide by a small base without the compiler's __aulldiv helper */
static unsigned div64(unsigned long long *u, unsigned base) {
    unsigned parts[4] = {(unsigned)(*u >> 48) & 0xffff, (unsigned)(*u >> 32) & 0xffff, (unsigned)(*u >> 16) & 0xffff, (unsigned)*u & 0xffff};
    unsigned r = 0; unsigned long long q = 0;
    for (int i = 0; i < 4; i++) { unsigned cur = (r << 16) | parts[i]; q = (q << 16) | (cur / base); r = cur % base; }
    *u = q; return r;
}
/* small vsnprintf: %d %i %u %x %X %p %s %c %%, flags - 0, width, .precision, l/ll/h/z */
static void put(char **p, char *end, char c) { if (*p < end) **p = c; (*p)++; }
int vsnprintf(char *buf, size_t size, const char *f, va_list ap) {
    char *p = buf, *end = size ? buf + size - 1 : buf;
    for (; *f; f++) {
        if (*f != '%') { put(&p, end, *f); continue; }
        f++;
        int left = 0, zero = 0, width = 0, prec = -1, ll = 0;
        for (;; f++) { if (*f == '-') left = 1; else if (*f == '0') zero = 1; else break; }
        if (*f == '*') { width = va_arg(ap, int); f++; } else while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        if (*f == '.') { f++; prec = 0; if (*f == '*') { prec = va_arg(ap, int); f++; } else while (*f >= '0' && *f <= '9') prec = prec * 10 + (*f++ - '0'); }
        while (*f == 'l' || *f == 'h' || *f == 'z' || *f == 'I') { if (*f == 'l' && f[1] == 'l') { ll = 1; f++; } f++; }
        char tmp[24]; const char *s = tmp; int len = 0, neg = 0;
        switch (*f) {
        case 'd': case 'i': { long long v = ll ? va_arg(ap, long long) : va_arg(ap, int); unsigned long long u = v < 0 ? (neg = 1, -(unsigned long long)v) : (unsigned long long)v;
            do { tmp[sizeof tmp - 1 - len++] = '0' + (char)div64(&u, 10); } while (u); s = tmp + sizeof tmp - len; break; }
        case 'u': case 'x': case 'X': case 'p': { unsigned long long u = ll ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned); unsigned base = *f == 'u' ? 10 : 16;
            const char *dg = *f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            do { tmp[sizeof tmp - 1 - len++] = dg[div64(&u, base)]; } while (u); s = tmp + sizeof tmp - len; break; }
        case 's': s = va_arg(ap, const char *); if (!s) s = "(null)"; while (s[len] && (prec < 0 || len < prec)) len++; zero = 0; break;
        case 'c': tmp[0] = (char)va_arg(ap, int); len = 1; s = tmp; break;
        case 'f': case 'g': case 'e': { (void)va_arg(ap, double); s = "?"; len = 1; break; }
        case '%': tmp[0] = '%'; len = 1; s = tmp; break;
        default: tmp[0] = *f; len = 1; s = tmp; if (!*f) f--; break;
        }
        int pad = width - len - neg;
        if (!left && !zero) while (pad-- > 0) put(&p, end, ' ');
        if (neg) put(&p, end, '-');
        if (!left && zero) while (pad-- > 0) put(&p, end, '0');
        for (int i = 0; i < len; i++) put(&p, end, s[i]);
        if (left) while (pad-- > 0) put(&p, end, ' ');
    }
    if (size) *(p < end ? p : end) = 0;
    return (int)(p - buf);
}
int snprintf(char *b, size_t n, const char *f, ...) { va_list a; va_start(a, f); int r = vsnprintf(b, n, f, a); va_end(a); return r; }
int sprintf_s(char *b, size_t n, const char *f, ...) { va_list a; va_start(a, f); int r = vsnprintf(b, n, f, a); va_end(a); return r; }
int vsprintf_s(char *b, size_t n, const char *f, va_list a) { return vsnprintf(b, n, f, a); }
int sprintf(char *b, const char *f, ...) { va_list a; va_start(a, f); int r = vsnprintf(b, 4096, f, a); va_end(a); return r; }
/* GGPO file logging is off in spicekof2x */
typedef struct _spk_FILE FILE;
FILE *fopen(const char *a, const char *b) { (void)a; (void)b; return 0; }
int fopen_s(FILE **f, const char *a, const char *b) { (void)a; (void)b; *f = 0; return 2; }
int fclose(FILE *f) { (void)f; return 0; }
int fflush(FILE *f) { (void)f; return 0; }
int fprintf(FILE *f, const char *x, ...) { (void)f; (void)x; return 0; }
int vfprintf(FILE *f, const char *x, va_list a) { (void)f; (void)x; (void)a; return 0; }
int printf(const char *x, ...) { (void)x; return 0; }
int puts(const char *x) { (void)x; return 0; }
int _purecall(void) { ExitProcess(3); return 0; }
/* C++ operator new/delete (MSVC mangled names) */
void *__cdecl op_new(size_t n) __asm__("??2@YAPAXI@Z");
void *__cdecl op_new(size_t n) { return malloc(n); }
void *__cdecl op_newa(size_t n) __asm__("??_U@YAPAXI@Z");
void *__cdecl op_newa(size_t n) { return malloc(n); }
void __cdecl op_del(void *p) __asm__("??3@YAXPAX@Z");
void __cdecl op_del(void *p) { free(p); }
void __cdecl op_dela(void *p) __asm__("??_V@YAXPAX@Z");
void __cdecl op_dela(void *p) { free(p); }
void __cdecl op_dels(void *p, size_t n) __asm__("??3@YAXPAXI@Z");
void __cdecl op_dels(void *p, size_t n) { (void)n; free(p); }
/* MSVC x86 stack probe (from compiler-rt) */
__asm__(".globl __chkstk\n__chkstk:\n"
        " push %ecx\n cmp $0x1000,%eax\n lea 8(%esp),%ecx\n jb 1f\n"
        "2: sub $0x1000,%ecx\n test %ecx,(%ecx)\n sub $0x1000,%eax\n cmp $0x1000,%eax\n ja 2b\n"
        "1: sub %eax,%ecx\n test %ecx,(%ecx)\n lea 4(%esp),%eax\n mov %ecx,%esp\n mov -4(%eax),%ecx\n push (%eax)\n sub %esp,%eax\n ret\n");
