/* Linux stand-in for the few Windows names GGPO uses, for the parser harness (tests/test_ggpo.cpp). Time is a fake clock
 * the harness advances; a failed ASSERT (MessageBoxA in the real build) aborts so the test fails loudly. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <unistd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#ifdef __cplusplus
extern "C"
#endif
void __sanitizer_print_stack_trace(void);
typedef unsigned int DWORD; typedef int BOOL; typedef unsigned char BYTE; typedef unsigned short WORD;
typedef unsigned int UINT; typedef void *HANDLE; typedef void *HWND; typedef int LONG;
typedef void *HINSTANCE; typedef void *LPVOID; typedef char CHAR; typedef const char *LPCSTR; typedef char *LPSTR;
typedef int SOCKET; typedef struct sockaddr SOCKADDR;
#define MAX_PATH 260
#define TRUE 1
#define FALSE 0
#define INFINITE 0xFFFFFFFF
#define WAIT_TIMEOUT 258L
#define WAIT_OBJECT_0 0
#define MB_OK 0
#define MB_ICONEXCLAMATION 0x30
#define WINAPI
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#define sprintf_s snprintf
#define vsprintf_s vsnprintf
#ifdef __cplusplus
template <size_t N> static inline void strcpy_s(char (&d)[N], const char *s) { strncpy(d, s, N); d[N - 1] = 0; }
static inline void strcpy_s(char *d, size_t n, const char *s) { strncpy(d, s, n); d[n - 1] = 0; }
#endif
#define strncat_s(d, n, s, c) strncat((d), (s), (n) - strlen(d) - 1)
#define _stricmp strcasecmp
#include <strings.h>
static inline int fopen_s(FILE **f, const char *p, const char *m) { *f = fopen(p, m); return *f ? 0 : 1; }
#define _snprintf snprintf
#define _vsnprintf vsnprintf
#define __cdecl
#define MAX(a,b) ((a) > (b) ? (a) : (b))
extern unsigned spk_fake_clock; extern const char *spk_last_assert;
static inline DWORD GetCurrentProcessId(void) { return 1; }
static inline int MessageBoxA(HWND, const char *m, const char *, UINT) { fprintf(stderr, "ASSERT REACHED: %s\n", m); __sanitizer_print_stack_trace(); abort(); return 0; }
static inline DWORD timeGetTime(void) { return spk_fake_clock; }
static inline void Sleep(DWORD) { }
static inline HANDLE CreateEventA(void *, BOOL, BOOL, const char *) { return (HANDLE)1; }
static inline BOOL SetEvent(HANDLE) { return 1; }
static inline BOOL ResetEvent(HANDLE) { return 1; }
static inline BOOL CloseHandle(HANDLE) { return 1; }
static inline DWORD WaitForMultipleObjects(DWORD, const HANDLE *, BOOL, DWORD) { return WAIT_TIMEOUT; }
static inline DWORD GetEnvironmentVariableA(const char *, char *, DWORD) { return 0; }
static inline void OutputDebugStringA(const char *) { }
static inline void DebugBreak(void) { abort(); }
static inline BOOL CreateDirectoryA(const char *, void *) { return 1; }
static inline int WSAGetLastError(void) { return 0; }
#define CreateEvent CreateEventA
#define GetEnvironmentVariable GetEnvironmentVariableA
