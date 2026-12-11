#ifndef MINI_CRT_H
#define MINI_CRT_H
/* tiny CRT helpers the compiler may call for struct copies / zeroing */
__attribute__((no_builtin)) void *__cdecl memcpy(void *d, const void *s, unsigned int n) {
    unsigned char *a = (unsigned char *)d; const unsigned char *b = (const unsigned char *)s;
    while (n--) *a++ = *b++;
    return d;
}
__attribute__((no_builtin)) void *__cdecl memset(void *d, int c, unsigned int n) {
    unsigned char *a = (unsigned char *)d;
    while (n--) *a++ = (unsigned char)c;
    return d;
}
#endif
int _fltused = 0;
