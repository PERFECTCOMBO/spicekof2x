#include "app1.h"
#include "app2.h"

/* ---------------- pages (each returns the y below its last element) ---------------- */
static const char *net_summary(char *t) {
    unsigned char ip[4]; unsigned port; int pub; char code[56];
    if (netMode == 1) { if (host_code(code, &pub)) sfmt(t, 400, TR("Hosting as player 1 - join code %s"), code); else scpy(t, TR("Hosting as player 1"), 400); }
    else if (netMode == 2) { if (blank(joinCode)) scpy(t, TR("Joining as player 2 - looking for a host on your network"), 400);
        else if (code_read(joinCode, ip, &port)) sfmt(t, 400, TR("Joining as player 2 - host %u.%u.%u.%u"), ip[0], ip[1], ip[2], ip[3]); else scpy(t, TR("Joining as player 2 - the join code is not valid"), 400); }
    else scpy(t, TR("Offline - both players on this PC"), 400);
    return t;
}
static int page_home(int x, int y, int w) {
    char t[400];
    y = header(x, y, "The King of Fighters XIII Climax", "Taito Type X2 arcade build with the spicekof2x mod");
    int hh = SC(112); rrect(x, y, w, hh, SC(7), T.card, T.cardB);
    int st = !gameRunning ? 0 : netStatus[0] == 'w' ? 1 : netStatus[0] == 'c' && netStatus[1] == 'o' ? 2 : netStatus[0] == 'm' ? 3 : netStatus[0] == 'l' ? 4 : netStatus[0] == 't' ? 7 : netStatus[0] == 'n' ? 6 : 5;
    const char *big = st == 1 ? (netMode == 2 ? "Looking for the host..." : "Waiting for player 2...") : st == 2 ? "Connected - match in progress" : st == 3 ? "Version mismatch" : st == 4 ? "Connection lost" : st == 7 ? "Match stopped" : st == 6 ? "Online play is off" : st == 5 ? "The game is running"
                    : missing[0] ? "Game files not found" : netMode == 1 ? "Ready to host" : netMode == 2 ? "Ready to join" : "Ready to play";
    text(x + SC(24), y + SC(24), big, T.text, fSub);
    if (missing[0] && !gameRunning) { sfmt(t, sizeof t, TR("%s is missing. Put this launcher next to game.exe."), missing); textwrap(x + SC(24), y + SC(58), w - SC(230), 2, t, T.bad, fBody); }
    else if (st == 3) textwrap(x + SC(24), y + SC(58), w - SC(230), 2, "The other PC has a different version of the mod. Both players need the same version (About > Check now).", T.bad, fBody);
    else if (st == 6) textwrap(x + SC(24), y + SC(58), w - SC(230), 2, netStatus[2] == 'c' && netStatus[3] == 'r' ? "Windows' cryptography library could not be used, so the game started without online play." : "No join code was set, so the game started without online play. Start the match from this launcher.", T.bad, fBody);
    else if (st == 7) textwrap(x + SC(24), y + SC(58), w - SC(230), 2, "The two PCs came out of the select screens with different teams or a different order, so online play was stopped. Close the game on both PCs and start the match again.", T.bad, fBody);
    else if (st == 4) textwrap(x + SC(24), y + SC(58), w - SC(230), 2, "The other player stopped responding. Close the game and start again.", T.bad, fBody);
    else textwrap(x + SC(24), y + SC(58), w - SC(230), 2, net_summary(t), T.text2, fBody);
    if (gameRunning && netMode) { if (button(x + w - SC(24) - SC(150), y + (hh - SC(46)) / 2, SC(150), SC(46), st == 1 ? "Cancel" : "Close game", 0, 0, 0)) { WritePrivateProfileStringA("Status", "Cancel", "1", ini); WritePrivateProfileStringA(0, 0, 0, ini); set_status("Closing the game..."); } }
    else if (button(x + w - SC(24) - SC(150), y + (hh - SC(46)) / 2, SC(150), SC(46), gameRunning ? "Running" : "Play", 1, gameRunning || missing[0], I_PLAY)) launch_game();
    y += hh; section(x, &y, "Setup");
    row(x, y, w, I_GLOBE, "Online", netMode == 1 ? "Host a match" : netMode == 2 ? "Join a match" : "Off", SC(100));
    if (button(x + w - SC(16) - SC(96), y + (ROWH - SC(32)) / 2, SC(96), SC(32), "Change", 0, 0, 0)) { page = 1; scrollY = 0; }
    y += ROWH + SC(4);
    { int p0 = -1; for (int i = 0; i < NACT; i++) if (map[0][i].pad >= 0) { p0 = map[0][i].pad; break; }
      if (p0 >= 0 && cur[p0].ok) sfmt(t, sizeof t, TR("Player 1: %s (Pad %d) and keyboard"), TR(padName[p0]), p0 + 1); else scpy(t, TR(p0 >= 0 ? "Player 1: keyboard (bound controller not connected)" : "Player 1: keyboard"), sizeof t);
      row(x, y, w, I_GAME, "Controls", t, SC(100)); }
    if (button(x + w - SC(16) - SC(96), y + (ROWH - SC(32)) / 2, SC(96), SC(32), "Set up", 0, 0, 0)) { page = 2; scrollY = 0; }
    y += ROWH + SC(4);
    if (optMode) sfmt(t, sizeof t, TR("Borderless fullscreen on monitor %d"), optMon + 1); else sfmt(t, sizeof t, TR("Window, %d x %d"), sizes[optSize][0], sizes[optSize][1]);
    row(x, y, w, I_TV, "Display", t, SC(100));
    if (button(x + w - SC(16) - SC(96), y + (ROWH - SC(32)) / 2, SC(96), SC(32), "Change", 0, 0, 0)) { page = 3; scrollY = 0; }
    return y + ROWH;
}
static int page_online(int x, int y, int w) {
    static const char *modes[3] = {"Offline", "Host", "Join"}; char t[500]; int rx = x + w - SC(16);
    y = header(x, y, "Online", "Play against someone on another PC. The host is player 1, the joiner is player 2.");
    row(x, y, w, I_PEOPLE, "Play mode", "Offline, host a match, or join one", SC(270));
    if (seg(rx - SC(264), y + (ROWH - SC(36)) / 2, SC(264), SC(36), modes, 3, &netMode)) { save_net(); set_status(NEXT); focusId = 0; }
    y += ROWH + SC(4);
    row(x, y, w, I_PEOPLE, "Your name", "Shown above your health bar in online matches. Capitals and numbers, up to 12.", SC(230));
    textbox(rx - SC(220), y + (ROWH - SC(34)) / 2, SC(220), SC(34), netName, 13, 3, "e.g. PLAYER1", fBody);
    y += ROWH + SC(4);
    if (netMode == 1) {
        char code[56]; int pub, have = host_code(code, &pub), hh = SC(124);
        rrect(x, y, w, hh, SC(5), T.card, T.cardB);
        text(x + SC(24), y + SC(18), "Your join code", T.text2, fBody);
        text(x + SC(24), y + SC(42), have ? code : hostSecretOk ? "No network found" : "Can't make a code", have ? T.text : T.bad, have ? fBold : fCode);
        textwrap(x + SC(24), y + SC(84), w - SC(190), 2, !hostSecretOk ? "Windows did not provide secure random numbers, so no join code can be made on this PC." : !have ? "Connect this PC to a network, or enter your public IP address below." : pub ? "Made from your public IP address. Send it to player 2." : "Works for a PC on your own network only. For internet play, fill in the box below.", T.text2, fCap);
        if (button(rx - SC(110), y + SC(34), SC(110), SC(36), "Copy", 1, !have, I_COPY)) { clip_copy(code); set_status("Join code copied."); }
        /* v1.0.5: a fresh 128-bit secret on request, so a code that was handed out earlier stops working */
        if (button(rx - SC(110), y + SC(78), SC(110), SC(30), "New code", 0, gameRunning, 0)) { secret_new(); save_net(); set_status(hostSecretOk ? "New join code made. The old one no longer works." : "Can't make a code"); }
        y += hh + SC(4);
        row(x, y, w, I_GLOBE, "Public IP address", "For internet play. Also forward UDP ports 7000 and 7001 to this PC on your router.", SC(230));
        textbox(rx - SC(220), y + (ROWH - SC(34)) / 2, SC(220), SC(34), pubIp, sizeof pubIp, 2, "e.g. 203.0.113.25", fBody);
        if (!blank(pubIp)) { unsigned char ip[4]; if (!ip_parse(pubIp, ip, 0)) { y += ROWH; text(x + SC(56), y + SC(4), "That is not an IP address (four numbers with dots).", T.bad, fCap); y += SC(22) - ROWH; } }
        y += ROWH + SC(4);
    } else if (netMode == 2) {
        row(x, y, w, I_PASTE, "Join code", "From the host", SC(560));
        textbox(rx - SC(550), y + (ROWH - SC(34)) / 2, SC(456), SC(34), joinCode, sizeof joinCode, 1, "ten groups of four, e.g. XXXX-XXXX-...", fBody);
        if (button(rx - SC(86), y + (ROWH - SC(34)) / 2, SC(86), SC(34), "Paste", 0, 0, 0)) { clip_paste(joinCode, sizeof joinCode, 0); save_net(); focusId = 0; }
        y += ROWH;
        if (!blank(joinCode)) { unsigned char ip[4]; unsigned port; int ok = code_read(joinCode, ip, &port);
            if (ok) sfmt(t, sizeof t, TR("Host found in the code: %u.%u.%u.%u, port %u"), ip[0], ip[1], ip[2], ip[3], port); else scpy(t, TR(codeWhy ? "This code is from another version of the mod. Both players need the same version; ask the host for a new code." : "This code is not valid. Check it with the host."), sizeof t);
            text(x + SC(56), y + SC(4), t, ok ? T.good : T.bad, fCap); y += SC(22); }
        y += SC(4);
    }
    if (netMode) {
        section(x, &y, "Connection");
        row(x, y, w, I_CLOCK, "Automatic delay", "Measures the connection when the match starts and picks the input delay for both players. The host's setting is used.", SC(110));
        if (toggle(rx, y, ROWH, &netAuto)) { save_net(); set_status(NEXT); }
        y += ROWH + SC(4);
        if (netAuto) {
            row(x, y, w, I_SYNC, "Re-check between rounds", "Keeps measuring while you play. If the connection clearly changes, the delay is adjusted at the start of the next round, never in the middle of one.", SC(110));
            if (toggle(rx, y, ROWH, &netAdapt)) { save_net(); set_status(NEXT); }
            y += ROWH + SC(4);
        }
        if (!netAuto) {
            if (netDelay == 1) scpy(t, TR("1 frame - higher is smoother on slow connections, lower feels more direct"), sizeof t); else sfmt(t, sizeof t, TR("%d frames - higher is smoother on slow connections, lower feels more direct"), netDelay);
            row(x, y, w, I_CLOCK, "Input delay", t, SC(210));
            if (slider(rx - SC(190), y, SC(180), ROWH, &netDelay, 1, 8, 2)) { save_net(); set_status(NEXT); }
            y += ROWH + SC(4);
        }
        row(x, y, w, I_SYNC, "Rollback (experimental)", "Hides lag during rounds. The host's setting is used.", SC(110));
        if (toggle(rx, y, ROWH, &netRb)) { save_net(); set_status(NEXT); }
        y += ROWH + SC(4);
        row(x, y, w, I_INFO, "Status line", "Shows ping, rollback frames, delay and sync at the bottom of the screen during online matches.", SC(110));
        if (toggle(rx, y, ROWH, &netStats)) { save_net(); set_status(NEXT); }
        y += ROWH + SC(12);
        { int ln = textwrap(x + SC(4), y, w - SC(8), 2, "Both PCs need the same version of the mod. Shift+F12 closes the game during online play.", T.text2, fCap); y += SC(20) * ln; }
    }
    return y;
}
static int page_controls(int x, int y, int w) {
    static const char *pl[2] = {"Player 1", "Player 2"}; char t[128]; int p = ctlPlayer, rx = x + w - SC(16);
    y = header(x, y, "Controls", "Click Bind, then press the controller button for that move. Changes apply at once, even in-game.");
    if (seg(x, y, SC(240), SC(36), pl, 2, &ctlPlayer)) { listenP = listenI = -1; p = ctlPlayer; }
    y += SC(48);
    int rh = SC(42), th = NACT * rh; rrect(x, y, w, th, SC(5), T.card, T.cardB);
    for (int i = 0; i < NACT; i++) { int ry = y + i * rh, act = row_active(p, i), listening = listenP == p && listenI == i;
        if (i) fill(x + 1, ry, w - 2, 1, T.line);
        if (act) rrect(x + SC(6), ry + (rh - SC(18)) / 2, SC(3), SC(18), SC(2), T.accent, NOC);
        textv(x + SC(20), ry, rh, act_label[i], T.text, act ? fBold : fBody);
        if (listening) { DWORD left = 10 - (GetTickCount() - listenStart) / 1000; sfmt(t, sizeof t, TR("Press a button... (%us)"), left > 10 ? 0 : left); textv(x + SC(210), ry, rh, t, T.accent, fBold); }
        else { bind_text(&map[p][i], t); textv(x + SC(210), ry, rh, t[0] ? t : "Not set", t[0] ? T.text : T.text3, fBody); }
        int bw = SC(70), bh = SC(28), by = ry + (rh - bh) / 2;
        if (button(rx - 2 * bw - SC(8), by, bw, bh, listening ? "Cancel" : "Bind", 0, 0, 0)) { if (listening) { listenP = listenI = -1; set_status("Binding cancelled."); } else start_listen(p, i); }
        if (button(rx - bw, by, bw, bh, "Clear", 0, map[p][i].pad < 0, 0)) { map[p][i].pad = -1; if (listening) listenP = listenI = -1; sfmt(t, sizeof t, TR("Player %d %s cleared."), p + 1, TR(act_label[i])); changed(t); } }
    y += th + SC(4);
    row(x, y, w, I_GAME, "Left stick also moves", "In addition to the bound directions", SC(110));
    { int v = stick[p] >= 0; if (toggle(rx, y, ROWH, &v)) { if (v) { int pad = -1; for (int i = 0; i < NACT; i++) if (map[p][i].pad >= 0) { pad = map[p][i].pad; break; } if (pad < 0) pad = first_pad(p); stick[p] = pad; } else stick[p] = -1; changed(v ? "Left stick on." : "Left stick off."); } }
    y += ROWH + SC(4);
    row(x, y, w, I_GAME, "DualSense preset", p ? "Maps the second connected controller in one click" : "Maps the first connected controller in one click", SC(230));
    if (button(rx - SC(96), y + (ROWH - SC(32)) / 2, SC(96), SC(32), "Apply", 0, 0, 0)) preset(p);
    if (button(rx - SC(96) - SC(8) - SC(110), y + (ROWH - SC(32)) / 2, SC(110), SC(32), "Clear all", 0, 0, 0)) { for (int i = 0; i < NACT; i++) map[p][i].pad = -1; stick[p] = -1; listenP = listenI = -1; sfmt(t, sizeof t, TR("Player %d bindings cleared."), p + 1); changed(t); }
    y += ROWH + SC(4);
    row(x, y, w, I_KEYB, "Keyboard keys", "Keys always work alongside a controller. Opens the key setup tool.", SC(130));
    if (button(rx - SC(120), y + (ROWH - SC(32)) / 2, SC(120), SC(32), "Key setup", 0, 0, 0)) { char e[360]; wsprintfA(e, "%stypex_config.exe", gdir);
        if (GetFileAttributesA(e) == 0xFFFFFFFFu) msgbox("typex_config.exe isn't in the game folder.", "spicekof2x", 0x30); else ShellExecuteA(hwnd, "open", e, 0, gdir, 1); }
    y += ROWH + SC(4);
    row(x, y, w, I_GAME, "Test a controller", "Opens the Windows controller panel to check buttons and sticks", SC(130));
    if (button(rx - SC(120), y + (ROWH - SC(32)) / 2, SC(120), SC(32), "Open", 0, 0, 0)) ShellExecuteA(hwnd, "open", "control.exe", "joy.cpl", 0, 1);
    y += ROWH + SC(4);
    row(x, y, w, I_KEYB, "Help", "Default keyboard keys and the cabinet button layout", SC(130));
    if (button(rx - SC(120), y + (ROWH - SC(32)) / 2, SC(120), SC(32), "Show", 0, 0, 0))
        { static char hb[2400]; sfmt(hb, sizeof hb, "%s\n\n%s\n%s\n\n%s\n\n%s\n\n   A  C\n   B  D\n\n%s", TR("Default keyboard keys (change them with Key setup):"),
              TR("Player 1:  Arrows,  A=Z  C=S  B=D  D=C,  Coin 5,  Start 1"), TR("Player 2:  Numpad 1/2/3/5,  Coin \\,  Start Backspace"),
              TR("F4 = arcade test menu    F2 = service    Esc = quit game"), TR("Button layout: the cabinet is SNK-style"),
              TR("The mod already sends each move to the right cabinet button, so just bind your controller buttons by name."));
          msgbox(hb, "Controls help", 0x40); }
    y += ROWH; section(x, &y, "Connected controllers");
    int n = 0; for (int i = 0; i < MAXPAD; i++) if (cur[i].ok) { sfmt(t, sizeof t, TR("Pad %d:  %s"), i + 1, TR(padName[i])); text(x + SC(4), y, t, T.text, fBody); y += SC(24); n++; }
    if (!n) { text(x + SC(4), y, "None. Plug a controller in and it shows up here.", T.text2, fBody); y += SC(24); }
    return y;
}
static int page_display(int x, int y, int w) {
    int rx = x + w - SC(16), cw = SC(240);
    y = header(x, y, "Display", 0);
    row(x, y, w, I_TV, "Display mode", "Window, or borderless fullscreen on the chosen monitor", cw); combo(rx, y, ROWH, cw, modeNames[optMode], POP_MODE, optMode, 0); y += ROWH + SC(4);
    row(x, y, w, I_ZOOM, "Window size", "Size of the game window (Window mode only)", cw); combo(rx, y, ROWH, cw, sizeName[optSize], POP_SIZE, optSize, optMode); y += ROWH + SC(4);
    row(x, y, w, I_TV, "Monitor", "Which screen the game opens on", cw); combo(rx, y, ROWH, cw, monName[optMon < nMon ? optMon : 0], POP_MON, optMon, 0); y += ROWH;
    section(x, &y, "Picture");
    row(x, y, w, I_ZOOM, "Scaling filter", "How the 1280 x 720 picture is enlarged", cw); combo(rx, y, ROWH, cw, scaleNames[optScale], POP_SCALE, optScale, 0); y += ROWH + SC(4);
    row(x, y, w, I_ZOOM, "Sharpening", "Crisper edges and text", cw); combo(rx, y, ROWH, cw, sharpNames[optSharp], POP_SHARP, optSharp, 0); y += ROWH + SC(4);
    row(x, y, w, I_TV, "Keep 16:9 shape", "Black bars instead of stretching on other screen shapes", SC(110)); if (toggle(rx, y, ROWH, &optAspect)) changed(NEXT); y += ROWH + SC(4);
    row(x, y, w, I_TV, "Native 1080p rendering", "Draws the game itself at 1920 x 1080 instead of 1280 x 720", SC(110)); if (toggle(rx, y, ROWH, &optHiRes)) changed(NEXT); y += ROWH + SC(4);
    row(x, y, w, I_ZOOM, "Smooth edges at 1080p", "Smooths the jagged life bars, and the stage too. Only matters with native 1080p on.", cw); combo(rx, y, ROWH, cw, hudNames[optHud], POP_HUD, optHud, !optHiRes); y += ROWH + SC(4);
    row(x, y, w, I_CLOCK, "FPS counter", "Shows frames per second in the top-left corner of the game", SC(110)); if (toggle(rx, y, ROWH, &optFps)) changed("Saved. Shows up within a second, even in-game.");
    return y + ROWH;
}
static int page_game(int x, int y, int w) {
    int rx = x + w - SC(16); char t[64];
    y = header(x, y, "Game", 0);
    row(x, y, w, I_LANG, "Launcher language", "The language of this launcher. The game itself has Japanese and English only.", SC(250)); combo(rx, y, ROWH, SC(240), langNames[uiLang], POP_LANG, uiLang, 0); y += ROWH + SC(4);
    row(x, y, w, I_PLAY, "Start mode", "What pressing Start does: an arcade run, or training", SC(240)); combo(rx, y, ROWH, SC(240), startNames[optStart], POP_START, optStart, 0); y += ROWH + SC(4);
    row(x, y, w, I_CLOCK, "Arcade input delay", "The cabinet option that slows inputs and widens move timing. Use the same on both PCs online.", SC(250)); combo(rx, y, ROWH, SC(250), delayNames[optDelay], POP_DELAY, optDelay, 0); y += ROWH + SC(4);
    row(x, y, w, I_VOL, "Volume", "Applies at once, even in-game", SC(260));
    if (slider(rx - SC(230), y, SC(180), ROWH, &optVol, 0, 100, 1)) { wsprintfA(t, "%d", optVol); WritePrivateProfileStringA("Sound", "Volume", t, ini); }
    wsprintfA(t, "%d%%", optVol); textv(rx - SC(36), y, ROWH, t, T.text, fBody); y += ROWH + SC(4);
    row(x, y, w, I_LANG, "English text", "Menus, Target Action and story text. Off is Japanese.", SC(110)); if (toggle(rx, y, ROWH, &optEnglish)) changed("Saved. Switches within a second, even in-game."); y += ROWH;
    section(x, &y, "Advanced");
    row(x, y, w, I_DOC, "Detailed log", "Writes more to spicekof2x.log, for troubleshooting", SC(110)); if (toggle(rx, y, ROWH, &optVerbose)) changed(NEXT); y += ROWH + SC(4);
    row(x, y, w, I_DOC, "Log folder", "The log of each earlier run is kept here, the 30 newest. The current one is spicekof2x.log in the game folder.", SC(110));
    if (button(rx - SC(96), y + (ROWH - SC(32)) / 2, SC(96), SC(32), "Open", 0, 0, 0)) { char lp[340]; BOOL (WINAPI *cd)(const char *, void *) = SIMP(CreateDirectoryA); wsprintfA(lp, "%slogs", gdir); if (cd) cd(lp, 0); ShellExecuteA(hwnd, "open", lp, 0, 0, 1); }
    y += ROWH + SC(4);
    row(x, y, w, I_FOLDER, "Game folder", gdir, SC(110));
    if (button(rx - SC(96), y + (ROWH - SC(32)) / 2, SC(96), SC(32), "Open", 0, 0, 0)) ShellExecuteA(hwnd, "open", gdir, 0, 0, 1);
    return y + ROWH;
}

#include "upd.h"
/* ---------------- problem report (v1.0.3): one text file in the game folder, nothing is uploaded ----------------
 * The file holds the description, the online settings and the end of spicekof2x.log, passed through report_scrub():
 * no IP addresses, join codes, secrets, folder path or Windows user name. spicekof2x.ini (which holds the join secret) is never read for it. */
#include "report_core.h"
static char reportText[160];
static void send_report(void) {
    enum { LOGMAX = 200000, OUTMAX = 260000 };
    HANDLE (WINAPI *gf)(HANDLE) = SIMP(GlobalFree);
    char pth[360], lp[360], head[500]; int k, n = 0, o = 0;
    if (blank(reportText)) { msgbox("Type a short description of the problem first.", "Report a problem", 0x30); return; }
    char *raw = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, 2200000) : 0, *out = pGlobalAlloc ? (char *)pGlobalAlloc(0x40, OUTMAX + 1024) : 0;
    if (!raw || !out) { set_status("Couldn't make the report."); return; }
    k = wsprintfA(head, "spicekof2x problem report (version " SPK_VER ")\r\n\r\n%s\r\n\r\nmode %s, delay %d, rollback %d\r\n\r\n---- end of spicekof2x.log (addresses, codes and folder names removed) ----\r\n",
                  reportText, netMode == 1 ? "host" : netMode == 2 ? "join" : "offline", netDelay, netRb);
    o = report_scrub(head, k, gdir, out, OUTMAX);
    wsprintfA(lp, "%sspicekof2x.log", gdir);
    n = upd_read(lp, raw, 2200000 - 1);
    if (n == -3) n = 2200000 - 1;                                   /* a very long log: only its start was read; still use the tail of that */
    if (n > 0) { int from = n > LOGMAX ? n - LOGMAX : 0; while (from > 0 && from < n && raw[from - 1] != '\n') from++; o += report_scrub(raw + from, n - from, gdir, out + o, OUTMAX - o); }
    else o += report_scrub("(no log file found)\r\n", 21, 0, out + o, OUTMAX - o);
    wsprintfA(pth, "%sspicekof2x_report.txt", gdir);
    k = upd_write(pth, out, o);
    if (gf) { gf(raw); gf(out); }
    if (!k) { set_status("Couldn't write the report file to the game folder."); return; }
    static char rb[2400]; sfmt(rb, sizeof rb, "%s\n\n%s\n\n%s", TR("Your report was saved as spicekof2x_report.txt in the game folder. Nothing was uploaded."),
        TR("It contains your description, your online settings and the end of the game's log, with network addresses, join codes and folder names removed. To send it, open a new issue on the project's GitHub page and attach that one file."),
        TR("Open the GitHub issue page and the game folder now?"));
    if (msgbox(rb, "Report a problem", 0x24) == 6) {
        ShellExecuteA(hwnd, "open", "https://github.com/PERFECTCOMBO/spicekof2x/issues/new", 0, 0, 1); ShellExecuteA(hwnd, "open", gdir, 0, 0, 1); }
    reportText[0] = 0; set_status("Report saved as spicekof2x_report.txt.");
}
#ifdef SPK_TEST
#include "wintest.h"
#endif
static int page_about(int x, int y, int w) {
    static const char *lines[] = {"Built-in decryption: the game starts without cryptserver.", "Window and borderless display, sharp scaling, optional native 1080p.",
        "Controller support for two players, with instant rebinding.", "Online play for two PCs with a host and join code (in development).", "",
        "In-game keys: F1 opens quick settings, F4 is the arcade test menu, F2 is service.", "Looks follow your Windows theme and accent colour."};
    { static char ah[300]; sfmt(ah, sizeof ah, TR("spicekof2x v%s for The King of Fighters XIII Climax (Taito Type X2)"), SPK_VER); y = header(x, y, "About", ah); }
    int hh = SC(28) + 7 * SC(24); rrect(x, y, w, hh, SC(5), T.card, T.cardB);
    for (int i = 0; i < 7; i++) textclip(x + SC(24), y + SC(16) + i * SC(24), w - SC(48), lines[i], T.text, fBody);
    y += hh; section(x, &y, "Updates"); y = upd_rows(x, y, w);
    section(x, &y, "Report a problem");
    { int rx = x + w - SC(16);
      row(x, y, w, I_DOC, "What went wrong?", "One line is enough, e.g. \"desync in round 2 after a fireball\"", SC(380));
      textbox(rx - SC(370), y + (ROWH - SC(34)) / 2, SC(370), SC(34), reportText, sizeof reportText, 4, "Describe the problem", fBody); y += ROWH + SC(4);
      row(x, y, w, I_GLOBE, "Save the report", "One file for a GitHub issue. Addresses, codes and folder names are removed. Nothing is uploaded.", SC(150));
      if (button(rx - SC(140), y + (ROWH - SC(34)) / 2, SC(140), SC(34), "Save report", 1, 0, 0)) send_report();
      y += ROWH; }
    return y;
}

static void build_names(void) {   /* the size and monitor lists carry a translated word, so they are rebuilt when the language changes */
    for (int i = 0; i < NSIZES; i++) sfmt(sizeName[i], sizeof sizeName[i], "%d x %d%s", sizes[i][0], sizes[i][1], i == 0 ? TR(" (native)") : "");
    for (int i = 0; i < nMon && i < 8; i++) sfmt(monName[i], sizeof monName[i], "%d: %d x %d%s", i + 1, monR[i].right - monR[i].left, monR[i].bottom - monR[i].top, i == 0 ? TR(" (main)") : "");
}
static int pop_items(const char ***items) {
    static const char *list[8];
    switch (popup) {
    case POP_MODE: *items = modeNames; return 2;
    case POP_SIZE: for (int i = 0; i < NSIZES; i++) list[i] = sizeName[i]; *items = list; return NSIZES;
    case POP_MON: for (int i = 0; i < nMon && i < 8; i++) list[i] = monName[i]; *items = list; return nMon ? nMon : 1;
    case POP_SCALE: *items = scaleNames; return 3;
    case POP_SHARP: *items = sharpNames; return 4;
    case POP_START: *items = startNames; return 2;
    case POP_DELAY: *items = delayNames; return 3;
    case POP_HUD: *items = hudNames; return 3;
    case POP_LANG: *items = langNames; return NLANG;
    }
    return 0;
}
static void pop_action(int i) {
    int p = popup; popup = POP_NONE;
    if (p == POP_MODE) { if (optMode != i) { optMode = i; changed(NEXT); } }
    else if (p == POP_SIZE) { if (optSize != i) { optSize = i; changed(NEXT); } }
    else if (p == POP_MON) { if (optMon != i) { optMon = i; changed(NEXT); } }
    else if (p == POP_START) { if (optStart != i) { optStart = i; changed(i ? "Training mode on. Press Start in the game to begin practice." : "Arcade mode on."); } }
    else if (p == POP_DELAY) { if (optDelay != i) { optDelay = i; changed(NEXT); } }
    else if (p == POP_HUD) { if (optHud != i) { optHud = i; changed(NEXT); } }
    else if (p == POP_SHARP) { if (optSharp != i) { optSharp = i; changed(NEXT); } }
    else if (p == POP_SCALE) { if (optScale != i) { optScale = i; changed(NEXT); } }
    else if (p == POP_LANG) { if (uiLang != i) { uiLang = i; WritePrivateProfileStringA("Launcher", "Language", langCode[i], ini); WritePrivateProfileStringA(0, 0, 0, ini); make_fonts(); build_names(); status[0] = 0; InvalidateRect(hwnd, 0, 0); } }
}

static void paint(HDC dc, int W, int H) {
    g = dc; gg = 0; if (gpOK && gpFromHDC(dc, &gg) == 0) { gpSmooth(gg, 4); gpPixOff(gg, 4); } else gg = 0;
    SetBkMode(g, 1);
    fill(0, 0, W, H, T.bg);
    if (editDirty) { editDirty = 0; save_net(); }
    int hadClick = clicked; focusHit = 0;
    const char **items; int n = popup ? pop_items(&items) : 0, itemH = SC(36), popH = n * itemH + SC(8);
    if (popup && popY + popH > H - SC(8)) popY = H - SC(8) - popH;
    blocked = 0;
    if (popup && clicked) { if (cx >= popX && cx < popX + popW && cy >= popY && cy < popY + popH) blocked = 1; else { int keep = popup; popup = POP_NONE; (void)keep; clicked = 0; } }
    else if (popup) blocked = mx >= popX && mx < popX + popW && my >= popY && my < popY + popH;

    int navW = SC(248), footH = SC(40);
    /* content (scrolls) */
    int x = navW + SC(32), w = W - x - SC(32); if (w > SC(960)) w = SC(960);
    if (wheel) { scrollY -= wheel * SC(56) / 120; wheel = 0; popup = POP_NONE; }
    if (scrollY < 0) scrollY = 0;
    int y0 = SC(28) - scrollY, yb; pageW = w;
    int realClick = clicked; if (clicked && (cx < navW || cy >= H - footH)) clicked = 0;       /* clicks outside the page area are not for the page */
    { int smx = mx, smy = my; if (mx < navW || my >= H - footH) mx = my = -1;
      yb = page == 0 ? page_home(x, y0, w) : page == 1 ? page_online(x, y0, w) : page == 2 ? page_controls(x, y0, w) : page == 3 ? page_display(x, y0, w) : page == 4 ? page_game(x, y0, w) : page_about(x, y0, w);
      mx = smx; my = smy; }
    if (realClick && (cx < navW || cy >= H - footH)) clicked = 1;
    { int maxS = yb + scrollY + SC(28) - (H - footH); if (maxS < 0) maxS = 0; if (scrollY > maxS) { scrollY = maxS; InvalidateRect(hwnd, 0, 0); }
      if (maxS > 0) { int trackH = H - footH - SC(16), th = trackH * (H - footH) / (H - footH + maxS); if (th < SC(24)) th = SC(24);
          rrect(W - SC(8), SC(8) + (trackH - th) * scrollY / maxS, SC(3), th, SC(2), T.text3, NOC); } }

    /* status bar under the page */
    fill(navW, H - footH, W - navW, footH, T.bg); fill(navW + SC(32), H - footH, W - navW - SC(64), 1, T.line);
    { int live = status[0] && GetTickCount() - statusTime < 6000; textclip(navW + SC(32), H - footH + (footH - texth(fCap)) / 2, W - navW - SC(64), live ? status : "Settings are saved automatically.", live ? T.text : T.text2, fCap); }

    /* navigation pane */
    fill(0, 0, navW, H, T.bg);
    text(SC(20), SC(20), "KOF XIII Climax", T.text, fBold); text(SC(20), SC(42), "spicekof2x launcher", T.text2, fCap);
    static const char *navL[6] = {"Home", "Online", "Controls", "Display", "Game", "About"}; static const WORD navI[6] = {I_HOME, I_GLOBE, I_GAME, I_TV, I_GEAR, I_INFO};
    for (int i = 0; i < 6; i++) { int ny = SC(80) + i * SC(40), nh = SC(36), hv = hover(SC(8), ny, navW - SC(16), nh);
        if (page == i) { rrect(SC(8), ny, navW - SC(16), nh, SC(4), T.navSel, NOC); rrect(SC(8), ny + (nh - SC(16)) / 2, SC(3), SC(16), SC(2), T.accent, NOC); }
        else if (hv) rrect(SC(8), ny, navW - SC(16), nh, SC(4), T.navH, NOC);
        icon(SC(20), ny, SC(20), nh, navI[i], T.text, fIcon); textv(SC(52), ny, nh, navL[i], T.text, fBody);
        if (i == 5 && (updState == UPD_AVAIL || updState == UPD_REPAIR)) circle(navW - SC(30), ny + (nh - SC(8)) / 2, SC(8), T.accent);   /* v1.0.5: a quiet dot, nothing blinks */
        if (click_in(SC(8), ny, navW - SC(16), nh)) { page = i; scrollY = 0; listenP = listenI = -1; focusId = 0; popup = POP_NONE; } }
    if (updState == UPD_AVAIL) {   /* v1.0.5: a small note above Play when a newer signed release exists; a click opens the About page */
        static char ut[200]; int py = H - SC(60) - SC(38), pw = navW - SC(32), ph = SC(30), hv = hover(SC(16), py, pw, ph);
        sfmt(ut, sizeof ut, TR("Update available: %s"), updM.version);
        rrect(SC(16), py, pw, ph, SC(4), hv ? T.ctlH : T.card, T.cardB); circle(SC(26), py + (ph - SC(8)) / 2, SC(8), T.accent);
        textclip(SC(42), py + (ph - texth(fCap)) / 2, pw - SC(34), ut, T.text, fCap);
        if (click_in(SC(16), py, pw, ph)) { page = 5; scrollY = 0; listenP = listenI = -1; focusId = 0; popup = POP_NONE; } }
    if (button(SC(16), H - SC(60), navW - SC(32), SC(40), gameRunning ? "Running" : "Play", 1, gameRunning, I_PLAY)) launch_game();

    /* drop-down list on top of everything */
    if (popup) {
        n = pop_items(&items); blocked = 0;
        rrect(popX, popY, popW, popH, SC(7), T.pop, T.popB);
        for (int i = 0; i < n; i++) { int iy = popY + SC(4) + i * itemH, hv = hover(popX + SC(4), iy, popW - SC(8), itemH);
            if (hv || i == popSel) rrect(popX + SC(4), iy + SC(2), popW - SC(8), itemH - SC(4), SC(4), hv ? T.ctlH : T.navSel, NOC);
            if (i == popSel) rrect(popX + SC(4), iy + (itemH - SC(16)) / 2, SC(3), SC(16), SC(2), T.accent, NOC);
            textv(popX + SC(16), iy, itemH, items[i], T.text, popup == POP_LANG ? (i == LANG_KO ? fKo : i == LANG_ZH ? fZh : fBody) : fBody);
            if (click_in(popX + SC(4), iy, popW - SC(8), itemH)) { pop_action(i); break; } }
    }
    if (hadClick && !focusHit) focusId = 0;
    clicked = 0;
    if (gg) { gpDelG(gg); gg = 0; }
}

/* ---------------- window ---------------- */
static void apply_frame(void) {
    if (!pDwmSetWindowAttribute) return;
    BOOL dark = T.dark; if (pDwmSetWindowAttribute(hwnd, 20, &dark, 4) < 0) pDwmSetWindowAttribute(hwnd, 19, &dark, 4);
    DWORD cap = CR(T.bg), txt = CR(T.text); pDwmSetWindowAttribute(hwnd, 35, &cap, 4); pDwmSetWindowAttribute(hwnd, 36, &txt, 4);
}
static LRESULT WINAPI wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case 0x000F: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        if (r.right > 0 && r.bottom > 0) { HDC mem = CreateCompatibleDC(dc); HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom); HGDIOBJ old = SelectObject(mem, bmp);
            paint(mem, r.right, r.bottom); BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, 0x00CC0020);
            SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); }
        EndPaint(h, &ps); return 0; }
    case 0x0014: return 1;
    case 0x0005: InvalidateRect(h, 0, 0); return 0;
    case 0x0200: mx = (short)(l & 0xFFFF); my = (short)((l >> 16) & 0xFFFF); InvalidateRect(h, 0, 0); return 0;
    case 0x02A3: mx = my = -1; InvalidateRect(h, 0, 0); return 0;
    case 0x0201: mx = cx = (short)(l & 0xFFFF); my = cy = (short)((l >> 16) & 0xFFFF); clicked = 1; mdown = 1; SetCapture(h); InvalidateRect(h, 0, 0); return 0;
    case 0x0202: mdown = 0; ReleaseCapture(); InvalidateRect(h, 0, 0); return 0;
    case 0x020A: wheel += (short)((w >> 16) & 0xFFFF); InvalidateRect(h, 0, 0); return 0;
    case 0x0100:
        if (w == 0x1B) { popup = POP_NONE; focusId = 0; if (listenP >= 0) { listenP = listenI = -1; set_status("Binding cancelled."); } InvalidateRect(h, 0, 0); }
        return 0;
    case 0x0102:   /* WM_CHAR: typing into the focused text box */
        if (focusId && focusBuf) { int n = slen(focusBuf);
            if (w == 8) { if (n) focusBuf[n - 1] = 0; }
            else if (w == 22) clip_paste(focusBuf, focusCap, 1);
            else if (w == 13) focusId = 0;
            else if (w >= 32 && w < 127 && n < focusCap - 1) { focusBuf[n] = (char)w; focusBuf[n + 1] = 0; }
            editDirty = 1; InvalidateRect(h, 0, 0); }
        return 0;
    case 0x0024: { POINT *mm = (POINT *)l; mm[3].x = SC(940); mm[3].y = SC(600); return 0; }
    case 0x02E0: { RECT *r = (RECT *)l; S100 = (int)(w & 0xFFFF) * 100 / 96; if (S100 < 100) S100 = 100; make_fonts();
        SetWindowPos(h, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, 0x0014); InvalidateRect(h, 0, 0); return 0; }
    case 0x001A: load_theme(); apply_frame(); InvalidateRect(h, 0, 0); break;
    case 0x0113: { static DWORD lastScan, lastRun, lastIp, tick;
        for (int k = 0; k < MAXPAD; k++) pad_poll(k, &cur[k]);
        DWORD now = GetTickCount();
        if (now - lastScan > 2000) { lastScan = now; scan_pads(); }
        if (now - lastRun > 1000) { lastRun = now; gameRunning = FindWindowA(0, "spicekof2x - KOF XIII Climax") != 0; if (!gameRunning) check_files(); else GetPrivateProfileStringA("Status", "Net", "", netStatus, sizeof netStatus, ini); }
        if (netMode == 1 && now - lastIp > 5000) { lastIp = now; get_local_ip(); }
        if (listenP >= 0) { Bind b;
            if (detect(&b)) { int p = listenP, i = listenI; map[p][i] = b; if (i < 4 && stick[p] >= 0) stick[p] = b.pad;
                char t[300]; sfmt(t, sizeof t, TR("Player %d %s bound."), p + 1, TR(act_label[i])); changed(t);
                if (i + 1 < NBASE) start_listen(p, i + 1); else listenP = listenI = -1; }
            else if (now - listenStart > 10000) { listenP = listenI = -1; set_status("Binding timed out."); } }
        if (++tick % 2 == 0) InvalidateRect(h, 0, 0);
        return 0; }
    case 0x0002: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

/* "KOF XIII SelfTest.exe" (this same program under another name): start two copies of the game from this folder,
 * profile A and profile B (spicekof2x_A.ini / spicekof2x_B.ini, made from spicekof2x.ini when missing), for
 * one-PC netplay tests. No window. */
static void selftest(void) {
    BOOL (WINAPI *cp)(const char *, const char *, BOOL) = SIMP(CopyFileA);
    BOOL (WINAPI *se)(const char *, const char *) = SIMP(SetEnvironmentVariableA);
    void (WINAPI *sl)(DWORD) = SIMP(Sleep);
    char base[340], dst[340], cmd[700];
    if (!cp || !se || !sl) return;
    wsprintfA(base, "%sspicekof2x.ini", gdir);
    for (int k = 0; k < 2; k++) { wsprintfA(dst, "%sspicekof2x_%c.ini", gdir, 'A' + k); cp(base, dst, 1); }
    if (pSetCurrentDirectoryA) pSetCurrentDirectoryA(gdir);
    for (int k = 0; k < 2; k++) { char pr[2] = {(char)('A' + k), 0}; se("SPICEKOF2X_PROFILE", pr);
        wsprintfA(cmd, "\"%stypex_loader.exe\" game.exe", gdir);
        SI_ si = {0}; si.cb = sizeof si; PI_ pi = {0};
        if (CreateProcessA(0, cmd, 0, 0, 0, 0, 0, gdir, &si, &pi)) { CloseHandle(pi.hp); CloseHandle(pi.ht); }
        sl(2500); }
    se("SPICEKOF2X_PROFILE", 0);
}
void __stdcall start(void) {
    dll_lockdown();   /* before anything is loaded by name */
    load_apis();
    { char me[300]; DWORD n = GetModuleFileNameA(0, me, 299); me[n] = 0; int st = 0;
      for (DWORD i = 0; i + 8 <= n; i++) { static const char w[] = "selftest"; int m = 1; for (int j = 0; j < 8; j++) if ((me[i + j] | 32) != w[j]) { m = 0; break; } if (m) st = 1; }
      if (st) { spk_dir(gdir); selftest(); ExitProcess(0); } }
#ifdef SPK_TEST
    { char me[300]; DWORD n = GetModuleFileNameA(0, me, 299); me[n] = 0; int ut = 0;
      for (DWORD i = 0; i + 7 <= n; i++) { static const char w[] = "updtest"; int m = 1; for (int j = 0; j < 7; j++) if ((me[i + j] | 32) != w[j]) { m = 0; break; } if (m) ut = 1; }
      if (ut) { spk_dir(gdir); wintest_run(); ExitProcess(0); } }
#endif
    { BOOL (WINAPI *ctx)(HANDLE) = dyn("user32.dll", "SetProcessDpiAwarenessContext"); if (!ctx || !ctx((HANDLE)-4)) SetProcessDPIAware(); }
    load_theme();
    spk_migrate(); spk_dir(gdir); pad_ini_path(ini); pad_load(ini, map, stick);
    { char m[48]; GetPrivateProfileStringA("Display", "Mode", "window", m, sizeof m, ini); optMode = (m[0] | 32) == 'b';
      int w = GetPrivateProfileIntA("Display", "Width", 1920, ini); optSize = 2; for (int i = 0; i < NSIZES; i++) if (sizes[i][0] == w) optSize = i;
      optMon = GetPrivateProfileIntA("Display", "Monitor", 1, ini) - 1; if (optMon < 0) optMon = 0;
      optAspect = GetPrivateProfileIntA("Display", "KeepAspect", 1, ini) != 0;
      optEnglish = GetPrivateProfileIntA("Game", "Language", 0, ini) == 1;
      optVol = GetPrivateProfileIntA("Sound", "Volume", 100, ini); if (optVol < 0 || optVol > 100) optVol = 100;
      optHiRes = GetPrivateProfileIntA("Render", "HiRes", 0, ini) == 2 && GetPrivateProfileIntA("Render", "Width", 1280, ini) == 1920;
      optVerbose = GetPrivateProfileIntA("Debug", "Verbose", 0, ini) != 0;
      GetPrivateProfileStringA("Game", "StartMode", "arcade", m, sizeof m, ini); optStart = (m[0] | 32) == 't';
      GetPrivateProfileStringA("Display", "Scaling", "sharp", m, sizeof m, ini); optScale = (m[0] | 32) == 'o' ? 2 : ((m[0] | 32) == 's' && (m[1] | 32) == 'm') ? 1 : 0;
      optFps = GetPrivateProfileIntA("Display", "ShowFPS", 0, ini) != 0;
      optHud = GetPrivateProfileIntA("Render", "HudFilter", 1, ini); if (optHud < 0 || optHud > 2) optHud = 1;
      { int d = (int)GetPrivateProfileIntA("Game", "InputDelay", -1, ini); optDelay = d == 0 ? 1 : d == 1 ? 2 : 0; }
      int v = GetPrivateProfileIntA("Display", "Sharpen", 0, ini); optSharp = v <= 0 ? 0 : v <= 40 ? 1 : v <= 75 ? 2 : 3;
      GetPrivateProfileStringA("Netplay", "Mode", "off", m, sizeof m, ini); netMode = (m[0] | 32) == 'h' ? 1 : (m[0] | 32) == 'j' ? 2 : 0;
      netDelay = GetPrivateProfileIntA("Netplay", "Delay", 3, ini); if (netDelay < 1) netDelay = 1; if (netDelay > 8) netDelay = 8;
      netPort = GetPrivateProfileIntA("Netplay", "Port", 7000, ini); if (netPort < 1 || netPort > 65535) netPort = 7000;
      netRb = GetPrivateProfileIntA("Netplay", "Rollback", 0, ini) != 0;
      netStats = GetPrivateProfileIntA("Netplay", "ShowStats", 1, ini) != 0;
      netAuto = GetPrivateProfileIntA("Netplay", "AutoDelay", 0, ini) != 0;
      netAdapt = GetPrivateProfileIntA("Netplay", "AutoDelayAdapt", 0, ini) != 0;
      { char lc[8]; GetPrivateProfileStringA("Launcher", "Language", "", lc, sizeof lc, ini); uiLang = -1;
        for (int i = 0; i < NLANG; i++) if ((lc[0] | 32) == langCode[i][0] && (lc[1] | 32) == langCode[i][1]) uiLang = i;
        if (uiLang < 0) { unsigned pl = pGetUserDefaultUILanguage ? (pGetUserDefaultUILanguage() & 0x3FF) : 9;   /* first start: follow Windows */
            uiLang = pl == 0x0A ? LANG_ES : pl == 0x16 ? LANG_PT : pl == 0x12 ? LANG_KO : pl == 0x10 ? LANG_IT : pl == 0x0C ? LANG_FR : pl == 0x04 ? LANG_ZH : pl == 0x07 ? LANG_DE : LANG_EN; }
        make_fonts(); }
      { char hs[40]; GetPrivateProfileStringA("Netplay", "HostSecret", "", hs, sizeof hs, ini); int nh = 0, any = 0; while (hs[nh]) nh++;
        hostSecretOk = 0; for (int i = 0; i < 16; i++) hostSecret[i] = 0;
        if (nh == 32) { hostSecretOk = 1; for (int i = 0; i < 32; i++) { char c = hs[i] | 32; int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1; if (d < 0) { hostSecretOk = 0; break; } hostSecret[i / 2] |= (unsigned char)(i & 1 ? d : d << 4); }
            for (int i = 0; i < 16; i++) any |= hostSecret[i]; if (!any) hostSecretOk = 0; }
        if (!hostSecretOk) secret_new(); }   /* older builds stored a shorter secret: a fresh 128-bit one replaces it */
      GetPrivateProfileStringA("Netplay", "JoinCode", "", joinCode, sizeof joinCode, ini); GetPrivateProfileStringA("Netplay", "PublicIP", "", pubIp, sizeof pubIp, ini); GetPrivateProfileStringA("Netplay", "Name", "", netName, sizeof netName, ini);
      if (netMode == 2 && !joinCode[0]) GetPrivateProfileStringA("Netplay", "Peer", "", joinCode, sizeof joinCode, ini); }
    nMon = 0; EnumDisplayMonitors(0, 0, mon_cb, 0); if (!nMon) nMon = 1;
    build_names();
    if (optMon >= nMon) optMon = 0;
    timeBeginPeriod(1);
    for (int k = 0; k < MAXPAD; k++) pad_poll(k, &cur[k]);
    scan_pads(); check_files(); get_local_ip();
    gameRunning = FindWindowA(0, "spicekof2x - KOF XIII Climax") != 0;

    WNDCLASSA wc = {0}; wc.proc = wndproc; wc.inst = GetModuleHandleA(0); wc.name = "spicekof2xLauncher";
    wc.cur = LoadCursorA(0, (const char *)32512); wc.icon = LoadIconA(wc.inst, (const char *)1);
    RegisterClassA(&wc);
    DWORD style = 0x00CF0000u;
    hwnd = CreateWindowExA(0, "spicekof2xLauncher", "KOF XIII Climax", style, 0, 0, 100, 100, 0, 0, wc.inst, 0);
    { UINT dpi = pGetDpiForWindow ? pGetDpiForWindow(hwnd) : 0; if (!dpi) { HDC sdc = GetDC(0); dpi = (UINT)GetDeviceCaps(sdc, 90); ReleaseDC(0, sdc); }
      S100 = (int)dpi * 100 / 96; if (S100 < 100) S100 = 100; }
    make_fonts(); apply_frame();
    { int ww = SC(1080), wh = SC(720), sw = GetSystemMetrics(0), sh = GetSystemMetrics(1); if (ww > sw - 40) ww = sw - 40; if (wh > sh - 80) wh = sh - 80;
      SetWindowPos(hwnd, 0, (sw - ww) / 2, (sh - wh) / 2, ww, wh, 0x0044 /*NOZORDER|SHOWWINDOW*/); }
    SetTimer(hwnd, 1, 15, 0);
    upd_startup();
    MSG msg;
    while (GetMessageA(&msg, 0, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    ExitProcess(0);
}
