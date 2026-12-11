# spicekof2x

A mod for **The King of Fighters XIII Climax (Taito Type X2 arcade version)**: a launcher, display and controller improvements, and two-player netplay with experimental rollback (GGPO).

**Version 1.0.2, test build.** Netplay has been tested with two copies of the game on one PC and, in older builds, on a home network. It has **not** been tested over the internet yet. Expect problems.

**This repository contains no game files.** You need your own copy of the game. The mod only works with this exact `game.exe`: size 4,261,376 bytes, MD5 `80dc4d01999df5855701f2b10c6d3960`.

## Download

Get `spicekof2x_v1.0.2.zip` from the Releases page (or the `release` folder). It holds `d3d9.dll`, `KOF XIII Launcher.exe` and a README.

## Install

1. Close the game.
2. Copy `d3d9.dll` and `KOF XIII Launcher.exe` into the game folder, next to `game.exe`. Keep a copy of any `d3d9.dll` already there.
3. Start `KOF XIII Launcher.exe`, set controls and display, press Play.

To remove it, delete `d3d9.dll`, `KOF XIII Launcher.exe`, `spicekof2x.ini` and `spicekof2x.log`.

## Features

- Windowed, borderless or fullscreen at any size; native 1080p rendering; smoothing for the HUD and stage in 1080p.
- Controller mapping for two players with a DualSense preset, plus shortcut buttons: A+B, C+D, B+C, A+C, B+D, A+B+C+D.
- Volume, language, training start mode, arcade input delay.
- Netplay with a host/join code. Delay-based by default; rollback is a switch on the Online page and both players must use the same setting and the same build.

## Updates

The launcher checks this repository's newest release when it starts (About page; can be turned off). Nothing is installed unless you press Update. Downloads must match the SHA-256 values in the release's `update.txt`, and the replaced files are kept as backups.

## Playing online

- **Host:** Online page > Host. For a player outside your home network, enter your public IP and forward UDP ports 7000 and 7001 to your PC. Send the other player the join code.
- **Join:** Online page > Join, paste the code, Play.

Only someone with the code can join. The code keeps strangers out; it is not encryption, so play with people you trust.

## Known limits

- Internet play is untested.
- Input history is cleared at the start of each round, so buttons held before "FIGHT" only count from the first frame.
- Leave the in-game FPS counter off during netplay.
- "Report a problem" saves a report file in the game folder for you to attach to a GitHub issue. Nothing is uploaded by the launcher. The log file contains the network addresses of the PCs you played with and the path of your game folder.

## Source

- `src/shim` - the `d3d9.dll` proxy (C, built with clang for i686-pc-windows-msvc and lld-link).
- `src/launcher` - the launcher (C, same toolchain).
- `src/ggpo-patch` - the changed GGPO file (hardened input packet parsing) and the small runtime used to link GGPO without the C runtime. GGPO itself: https://github.com/pond3r/ggpo

For a release, attach four files: the mod zip, `update.txt`, `spicekof2x_d3d9.dll` and `spicekof2x_launcher.exe` (see `release/make_release.sh`).

The build scripts use the paths of the machine they were written on and need adjusting.

## Credits and license

Rollback networking uses GGPO, MIT license - see `LICENSE-GGPO.txt`. Look of the first config tool inspired by spice2x.
