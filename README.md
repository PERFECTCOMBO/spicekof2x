# spicekof2x

A mod for **The King of Fighters XIII Climax (Taito Type X2 arcade version)**: a launcher, display and controller improvements, and two-player netplay with experimental rollback (GGPO).

**Version 1.0.3, test build.** Netplay has been tested with two copies of the game on one PC and, in older builds, on a home network. It has **not** been tested over the internet yet. Expect problems.

**This repository contains no game files.** You need your own copy of the game. The mod only works with this exact `game.exe`: size 4,261,376 bytes, MD5 `80dc4d01999df5855701f2b10c6d3960`.

## Download

Get `spicekof2x_v1.0.5.zip` from the Releases page. It holds `d3d9.dll`, `KOF XIII Launcher.exe` and a README.

## Install

1. Close the game.
2. Copy `d3d9.dll` and `KOF XIII Launcher.exe` into the game folder, next to `game.exe`. Keep a copy of any `d3d9.dll` already there.
3. Start `KOF XIII Launcher.exe`, set controls and display, press Play.

To remove it, delete `d3d9.dll`, `KOF XIII Launcher.exe`, `spicekof2x.ini` and `spicekof2x.log`.

## Features

- Windowed, borderless or fullscreen at any size; native 1080p rendering; smoothing for the HUD and stage in 1080p.
- Controller mapping for two players with a DualSense preset, plus shortcut buttons: A+B, C+D, B+C, A+C, B+D, A+B+C+D.
- Volume, language, training start mode, arcade input delay.
- The launcher is available in English, Spanish, Portuguese (Brazil), Korean, Italian, French, Chinese (Simplified) and German (Game page > Launcher language; it follows Windows on first start). The translations have not been checked by native speakers yet - corrections are welcome. The game itself, and the text the mod draws inside it, stay in English/Japanese.
- Netplay with a host/join code. Delay-based by default; rollback is a switch on the Online page. The joiner uses the host's rollback and input delay settings. Both players need v1.0.3 or newer.
- "New code" on the host card makes a fresh join code (the old one stops working); otherwise the code stays the same until your IP address changes.
- Automatic delay (off by default): a few seconds after the two PCs connect, the host measures the ping and picks the input delay for both players. With "Re-check between rounds" it keeps measuring and changes the delay at the start of the next round when the ping has clearly changed, never in the middle of a round.
- Rollback: a PC that gets ahead of the other one gives the time back one frame at a time, spread out, so the two stay lined up after a hiccup on one side.
- The log of each earlier run is kept in the `logs` folder (the 30 newest); `spicekof2x.log` is the current one.
- A small "Update available" note in the launcher when a newer signed release exists. Nothing is installed until you press Update.
- During an online match a status line at the bottom of the screen shows ping, rollback frames (RF), input delay and whether the two games are in sync (the "Status line" switch on the Online page hides it, `[Netplay] StatsPosition=top` moves it under the guard gauges).
- Both PCs wait for each other when character select and order select open, and compare teams and order before every round; the joiner uses the host's rollback setting.
- From v1.0.3 the connection between the two games is encrypted and authenticated (AES-256-GCM, keys from the join code), and updates are only installed when signed by the developer. See `SECURITY.md`.

## Updates

The launcher checks this repository's newest release when it starts (About page; can be turned off). Nothing is installed unless you press Update.

From v1.0.3 on, a release is only accepted when its manifest (`update2.txt`) carries a valid signature (`update2.sig`) made with the developer's private key; the matching public key is built into the launcher. Each downloaded file must then match the size and SHA-256 in that signed manifest. Unsigned, changed or older releases are refused, the files being replaced are kept as backups, and an update that gets interrupted is finished or undone at the next start. The About page also has a button that opens the release page, to update by hand.

**Coming from v1.0.2 or older:** those launchers cannot check signatures. Either press Update once in v1.0.2 (it installs v1.0.3 the old way, protected only by HTTPS and a hash from this page), or - the safer route - download `spicekof2x_v1.0.5.zip` from the Releases page yourself and copy the two files over the old ones. From then on every update is signature-checked.

## Playing online

- **Host:** Online page > Host. For a player outside your home network, enter your public IP and forward UDP ports 7000 and 7001 to your PC. Send the other player the join code (ten groups of four characters).
- **Join:** Online page > Join, paste the code, Play.

The join code holds the host's address and a 128-bit random secret. The secret is never sent over the network: both games derive encryption keys from it, so only someone with the code can join, and nobody on the network path can read or change the traffic. The code also contains your IP address, so give it only to the person you want to play. Both players need the same version; an older or newer one is refused with a message.

## Known limits

- The files are not signed with a paid certificate. Windows SmartScreen or your browser may warn about them, and a few antivirus products flag them with generic, machine-learning labels (v1.0.4 was rebuilt to look like an ordinary program, which removed most of those). The source in this repository is what the files are built from; `BUILD.md` has the steps.

- Internet play between two PCs on separate connections is untested. Netplay has been tested with two copies of the game on one PC and between two PCs on one home network (delay mode, one full match).
- Automatic delay, the re-check between rounds and the rollback line-up were tested with two copies of the game on one PC and simulated ping and hiccups, not on a real internet connection.
- Rollback is experimental: in testing, about one round in fifteen ended with the two games out of sync. The status line shows `Desync` when that is detected; use delay mode (rollback off) if it happens to you.
- The other player always sees your IP address (the game connects directly), and can still end or desync a match on purpose. They cannot crash your game or read anything else.
- If one player's game is restarted, both have to start again: there is no reconnecting into a running match.
- Input history is cleared at the start of each round, so buttons held before "FIGHT" only count from the first frame.
- Leave the in-game FPS counter off during netplay.

## Source

- `src/shim` - the `d3d9.dll` proxy (C, built with clang for i686-pc-windows-msvc and lld-link). `spk_sec.h` is the secure channel, `secb_cng.h` its Windows cryptography backend.
- `src/launcher` - the launcher (C, same toolchain). `upd_core.h` holds the update decisions, `upd.h` the Windows file handling, `report_core.h` the report scrubbing.
- `src/ggpo-patch` - the changed GGPO files (packet validation, bounded queues, secure-channel hooks) and the small runtime used to link GGPO without the C runtime. GGPO itself: https://github.com/pond3r/ggpo
- `tests` - unit tests (`tests/run_tests.sh`).
- `release` - `sign_release.sh` makes and signs the files for a release, `check_package.sh` inspects a package before it is published.

`BUILD.md` has the build, test and release commands. `SECURITY.md` describes what is protected and what is not.

## Credits and license

Rollback networking uses GGPO, MIT license - see `LICENSE-GGPO.txt`. Look of the first config tool inspired by spice2x.
