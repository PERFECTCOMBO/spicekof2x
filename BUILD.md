# Building, testing and releasing

Toolchain: clang (target `i686-pc-windows-msvc`), `lld-link`, `llvm-dlltool`, `llvm-rc`, `llvm-ar`; for the tests gcc and the OpenSSL development files; for signing `openssl` and `python3`. Everything below runs on Linux. The scripts assume the layout of this repository; the GGPO sources are not included (get them from https://github.com/pond3r/ggpo and replace the five files in `src/ggpo-patch`: `network/udp.cpp`, `network/udp_proto.cpp`, `backends/p2p.cpp`, `sync.cpp`, `log.cpp`).

## Build

```sh
# rollback library: build GGPO for the same target, then the four patched files; udp.cpp and udp_proto.cpp once per variant
#   release objects -> ggpo.lib, objects built with -DSPK_TEST -> ggpo_test.lib
F="--target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-sse -fno-exceptions -fno-rtti -Ishim -Isrc/include -Isrc/lib/ggpo -D_WINDOWS -DWIN32"
clang++ $F [-DSPK_TEST] -c src/lib/ggpo/network/udp.cpp       -o obj_udp.o
clang++ $F [-DSPK_TEST] -c src/lib/ggpo/network/udp_proto.cpp -o obj_udp_proto.o
clang++ $F              -c src/lib/ggpo/backends/p2p.cpp      -o obj_p2p.o
clang++ $F              -c src/lib/ggpo/sync.cpp              -o obj_sync.o
clang++ $F              -c src/lib/ggpo/log.cpp               -o obj_log.o
llvm-ar r ggpo.lib obj_udp.o obj_udp_proto.o obj_p2p.o obj_sync.o obj_log.o   # or ggpo_test.lib

# shim (d3d9.dll)
src/shim/build2.sh release d3d9_v1.0.3          # network test switches compiled out, links ggpo.lib
src/shim/build2.sh test    d3d9_v1.0.3_test     # -DSPK_TEST: scripted inputs, damaged-packet sender, loss, attacks; links ggpo_test.lib

# launcher
src/launcher/build2.sh release                  # "KOF XIII Launcher.exe"
src/launcher/build2.sh test                     # "KOF XIII Launcher test.exe" (also acts as SelfTest / UpdTest, see below)
```

The version is `SPK_VER` in `src/launcher/upd.h` and the banner string in `src/shim/d3d9fix.c`; the network protocol number is `SEC_PROTO` in `spk_sec.h` and `NP_MAGIC` in `d3d9fix.c`; the join-code format number is `CODE_VER` in `app2.h`. Change the last three together whenever two versions must not connect.

## Unit tests (Linux)

```sh
tests/run_tests.sh
```

- `test_sec.c` - the secure channel with OpenSSL behind it: handshake, both channels, duplicates, reordering, stale-session traffic, tampering, lengths, wrong secret, hello flooding, random garbage.
- `test_upd.c` - the update verifier: missing / malformed / wrong-key / modified signatures and manifests, older and equal versions, bad sizes and hashes, modified, truncated and padded packages.
- `test_report.c` - report scrubbing.

- `test_ggpo.cpp` - the patched rollback library itself (needs the GGPO sources with `src/ggpo-patch` copied in): `tests/build_ggpo_test.sh <ggpo folder> && /tmp/spk_test_ggpo [sessions]`. Two complete sessions talk over an in-memory network; one plays a hostile opponent that already has the join code and sends damaged, cut, padded, replayed, duplicated and reordered packets with made-up frame numbers, counts, sizes and message types. Pass = no GGPO assertion (a message box that closes the game in the real build), no sanitizer report, and the honest control sessions (0 / 3 / 10 % loss) agree on every frame.

All of them are built with AddressSanitizer and UndefinedBehaviorSanitizer.

## Tests on Windows

Copy the **test** launcher into a scratch copy of the game folder under these names:

- `KOF XIII UpdTest.exe` - runs without a window and writes `wintest_results.txt`: known-answer tests of the Windows cryptography calls, the secure channel end to end, and the updater's file handling in sandbox folders under `update_tests\<scenario>\{src,inst}` (signature / package / version refusals, a full install, an update cut off at each step followed by recovery). The scenario folders are made with `release/sign_release.sh`; `src` plays the release page, `inst` a fake install.
- `KOF XIII SelfTest.exe` - starts two copies of the game with `spicekof2x_A.ini` (host) and `spicekof2x_B.ini` (join, `Peer=127.0.0.1`, `LocalPort=7010`). Both need the same `[Netplay] Secret=` (32 hex digits) and the **test** `d3d9.dll`.

`[Debug]` switches of the test shim (they do nothing in a release build):

| Key | Meaning |
| --- | --- |
| `NetScript=4` / `10` | scripted inputs: KO rounds / random special moves |
| `NetLatencyMs=40` | simulated one-way delay for rollback packets |
| `NetLossPct=5` | drop this percentage of outgoing packets |
| `NetFuzz=4` | also send a damaged copy of about one packet in four (sealed properly, so it reaches the parser) |
| `NetFuzzKeep=1` | with NetFuzz: leave the "player has left" bits alone so the session survives and the rest of the parser gets exercised |
| `NetMenuSkew=N` | this copy's game misses N frames twice in the menus, like a PC that loads slower (its select screens open later) |
| `NetNoMenuBarrier=1` | switch the select-screen line-up off (the behaviour before the fix), for comparison |
| `NetTeamFlip=1` | pretend this copy came out of order select with a different team: both copies must stop the match |
| `NetLoadLagMs=N` | every sizeable file read on this copy takes N ms longer |
| `NetAttack=1` / `2` / `3` | hostile opponent: refused field values / never acknowledge / claim hundreds of future frames |
| `NetTrace=1` | per-frame trace files for comparing both copies |
| `NetPlain=1` | switch the secure channel off, to measure its cost |
| `[Update] TestSource=<folder>\` | test launcher only: a local folder stands in for the release page |

What to look for in `spicekof2x_A.log` / `_B.log`: `end state matches` for every round, `desyncs 0`, the `secure channel:` and `pacing:` lines at each round end, and that neither game closed by itself.

## Release

The private signing key lives outside this repository (on the maintainer's PC). Never commit it.

```sh
# 1. package for people: d3d9.dll, "KOF XIII Launcher.exe", README.txt, LICENSE-GGPO.txt  ->  spicekof2x_vX.Y.Z.zip
release/check_package.sh spicekof2x_vX.Y.Z.zip        # must print PACKAGE OK

# 2. files for the updater, signed
release/sign_release.sh X.Y.Z d3d9.dll "KOF XIII Launcher.exe" <netplay 0|1> "<notes>" /path/to/spicekof2x_update_private_key.pem out/
#    -> spicekof2x_d3d9.dll, spicekof2x_launcher.exe, update2.txt, update2.sig, and update.txt (for v1.0.2 launchers)

# 3. run the launcher's own verifier (with the public key it ships) over what you are about to upload
gcc tests/check_release.c -o /tmp/check_release -lcrypto && /tmp/check_release out/        # must print RELEASE OK

# 4. GitHub: new release tagged vX.Y.Z; attach the zip and the five files from out/
```

Use `netplay=1` whenever the new version cannot connect to the previous one. After publishing, GitHub can take a couple of minutes before "latest" points at the new release.

## v1.0.5 notes

- `src/launcher/gen_lang.py` holds the launcher's translations and writes `lang_tab.h`; run it after changing any text (`python3 gen_lang.py -v` also lists text without a translation). `tests/test_lang.c` checks the table.
- `src/shim/k32log.def` is one more import library for the log folder: `llvm-dlltool -m i386 -d k32log.def -l k32log.lib -k` (the other `.def` files are turned into `.lib` files the same way).
- `src/ggpo-patch/p2p.cpp`: `RECOMMENDATION_INTERVAL` is 120 instead of 240. `timesync.cpp` also has to be compiled into the library (unchanged source).
- Test builds have more `[Debug]` switches: `NetPingAdd`, `NetPingStep`, `NetPingStepAt` (pretend ping, for the automatic delay), `NetHitchMs` (this copy hangs every 15 s) and `NetOldTimeSync` (the v1.0.4 way of giving frames back, to compare). `release/check_package.sh` refuses a package that contains any of them.

## Why the files look the way they do (v1.0.4)

Virus scanners flagged v1.0.3 (18 of 66 on VirusTotal, all generic labels). Three build details were changed and the count fell to 6:

- Windows functions are ordinary import-table entries (`SIMP()` in the launcher, `SECB_IMP()` for bcrypt) instead of run-time lookups by name. A hand-written load configuration with `DependentLoadFlags = 0x800` keeps those DLLs coming from the Windows system folder only.
- `src/shim/pe_fill.py` runs after the link and writes the zero-filled part of `.data` into the file, so no section is tiny on disk and large in memory (the layout of a packed program).
- Both files carry version details (`app.rc`, `d3d9.rc`) and the launcher a standard manifest.

`release/check_package.sh` refuses a package without these.
