#include <stdio.h>
#include <string.h>
#include "../src/launcher/report_core.h"
static int fails, checks;
static void t(const char *in, const char *want, const char *name) { char out[600]; report_scrub(in, (int)strlen(in), "C:\\Users\\Player One\\Games\\KOF XIII Climax\\", out, sizeof out); checks++; if (strcmp(out, want)) { fails++; printf("FAIL %s\n  got : %s\n  want: %s\n", name, out, want); } }
int main(void) {
    t("netplay: connected to 203.0.113.25 - you are player 1", "netplay: connected to [ip] - you are player 1", "ip in a sentence");
    t("host 192.168.1.20:7000, peer 10.0.0.7", "host [ip], peer [ip]", "ip with port, two on a line");
    t("joining on UDP port 7000, input delay 3 frames", "joining on UDP port 7000, input delay 3 frames", "plain numbers stay");
    t("version 1.0.3 build", "version 1.0.3 build", "a version number is not an address");
    t("render=1920x1080 size 1600x900 fps 59.94", "render=1920x1080 size 1600x900 fps 59.94", "sizes stay");
    t("x 1.2.3.4.5 y", "x 1.2.3.4.5 y", "five dotted numbers are not an address");
    t("999.1.1.1", "999.1.1.1", "out of range octet");
    t("code SC07-26AR-3FQW-VAW9-CX2J-60CW-AAAA-BBBB-CCCC-DDDD end", "code [join code] end", "v1.0.3 code");
    t("code R2MF-W2TR-3FJQ-W8R4 end", "code [join code] end", "v1.0.1 code");
    t("code r2mf-w2tr-3fjq end", "code [join code] end", "12 character code, lower case");
    t("Secret=0123456789abcdef0123456789ABCDEF", "Secret=[hex]", "32 hex secret");
    t("sha256 bb50d9755df41e033b6846721d54c783e834f2c024eabb0937953648de457510.", "sha256 [hex].", "hash");
    t("state mine 1a2b3c4d, theirs 1a2b3c4d", "state mine 1a2b3c4d, theirs 1a2b3c4d", "short checksums stay");
    t("real d3d9 = C:\\Windows\\system32\\d3d9.dll (5f3a0000)", "real d3d9 = C:\\Windows\\system32\\d3d9.dll (5f3a0000)", "system path stays");
    t("ini C:\\Users\\Player One\\Games\\KOF XIII Climax\\spicekof2x.ini", "ini [game folder]\\spicekof2x.ini", "game folder");
    t("log c:\\users\\player one\\games\\kof xiii climax\\x.log", "log [game folder]\\x.log", "game folder, other case");
    t("font C:\\Users\\Some One\\AppData\\Local\\x.ttf", "font C:\\Users\\[user]\\AppData\\Local\\x.ttf", "user name in another path");
    t("stage: \"bg0c\" (pick 3 of 15)", "stage: \"bg0c\" (pick 3 of 15)", "stage line stays");
    t("ABCD-EFGH", "ABCD-EFGH", "two groups are not a code");
    t("netplay: the other player is RIVAL-2", "netplay: the other player is RIVAL-2", "player name stays");
    { char big[5000], out[300]; memset(big, '7', sizeof big); int n = report_scrub(big, sizeof big, 0, out, sizeof out); checks++; if (n >= (int)sizeof out || out[n]) { fails++; printf("FAIL bounded output\n"); } }
    { char z[] = "a\0b 8.8.8.8"; char out[100]; report_scrub(z, 11, 0, out, sizeof out); checks++; if (strcmp(out, "ab [ip]")) { fails++; printf("FAIL NUL bytes dropped: %s\n", out); } }
    printf("report scrubbing: %d checks, %d failed\n", checks, fails); return fails != 0;
}
