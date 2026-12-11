/* first-run setup of spicekof2x.ini, carrying over the earlier kof13_pad.ini mapping */
#ifndef MIGRATE_H
#define MIGRATE_H
IMPORT BOOL WINAPI CopyFileA(const char *, const char *, BOOL);
IMPORT DWORD WINAPI GetFileAttributesA(const char *);
static void spk_dir(char *out) {
    char p[300]; int i, slash = 0;
    DWORD n = GetModuleFileNameA(0, p, 260);
    for (i = 0; i < (int)n; i++) if (p[i] == '\\') slash = i;
    p[slash + 1] = 0;
    for (i = 0; p[i]; i++) out[i] = p[i];
    out[i] = 0;
}
static void spk_migrate(void) {
    char dir[300], ini[320], old[320], v[16];
    spk_dir(dir);
    wsprintfA(ini, "%sspicekof2x.ini", dir);
    if (GetFileAttributesA(ini) == 0xFFFFFFFFu) {
        wsprintfA(old, "%skof13_pad.ini", dir);
        if (GetFileAttributesA(old) != 0xFFFFFFFFu) CopyFileA(old, ini, 1);
    }
    /* defaults for anything missing */
    if (!GetPrivateProfileStringA("Arcade", "A", "", v, sizeof v, ini)) {
        WritePrivateProfileStringA("Arcade", "A", "1", ini);
        WritePrivateProfileStringA("Arcade", "B", "4", ini);
        WritePrivateProfileStringA("Arcade", "C", "2", ini);
        WritePrivateProfileStringA("Arcade", "D", "5", ini);
    }
    if (!GetPrivateProfileStringA("Display", "Mode", "", v, sizeof v, ini)) {
        WritePrivateProfileStringA("Display", "Mode", "window", ini);
        WritePrivateProfileStringA("Display", "Width", "1920", ini);
        WritePrivateProfileStringA("Display", "Height", "1080", ini);
        WritePrivateProfileStringA("Display", "Monitor", "1", ini);
        WritePrivateProfileStringA("Display", "KeepAspect", "1", ini);
    }
    if (!GetPrivateProfileStringA("Debug", "Verbose", "", v, sizeof v, ini))
        WritePrivateProfileStringA("Debug", "Verbose", "0", ini);
    WritePrivateProfileStringA(0, 0, 0, ini);
}
#endif
