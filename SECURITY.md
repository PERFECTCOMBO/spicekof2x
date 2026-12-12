# Security notes (v1.0.3)

What the mod protects, how, and what it does not.

## Updates

| Step | What happens |
| --- | --- |
| Download | `update2.txt`, `update2.sig` and the two files the manifest names, over HTTPS (certificate checked by Windows) from this repository's latest release. Plain files; no archive is unpacked. |
| Trust | The manifest is only read after its ECDSA P-256 signature verifies against the public key compiled into the launcher (`src/launcher/upd_pubkey.h`). The private key is not in this repository or in any build. |
| Check | Version must be newer than the running one (no downgrade). Each file must match the size and SHA-256 in the signed manifest, in memory after download and again after being written to `update_staging`. |
| Replace | `d3d9.dll` and the launcher, with the previous files kept as `d3d9_backup_before_update.dll` and `KOF XIII Launcher_old.exe`. A journal lets the next start finish or undo an update that was cut off. |
| Start | Restart starts the launcher's own path, after checking that file against the signed manifest once more. |

A stolen GitHub account alone can no longer push an update to players: without the private key the release is refused.

Not covered:

- **v1.0.2 and older** do not check signatures. For them the release also carries the old `update.txt`; that path is protected by HTTPS and a hash from the same page only. See the README for the manual route.
- **The private key is a single point of failure.** If it leaks, updates can be forged; if it is lost, v1.0.3+ launchers can never auto-update again and players must install a new build by hand. There is no key rotation yet.
- The files are not Authenticode-signed, so Windows SmartScreen and some antivirus tools may warn about them.

## Netplay

- The join code carries a 128-bit secret from the Windows system random number generator. It is never transmitted.
- Each side adds a fresh random session id. A signed hello exchange (HMAC-SHA256) agrees on them; all later packets, lockstep and rollback alike, are AES-256-GCM with per-direction keys derived from the secret and both session ids. Recorded traffic from an earlier session does not verify in a new one.
- A 64-bit counter with a 64-packet window drops duplicates and stale packets and tolerates reordering.
- All cryptography is Windows CNG (`bcrypt.dll`, loaded from the system folder). The repository implements no primitive.
- After decryption every field that sizes or indexes something is checked, queues are bounded, and receive work per tick is capped. These limits apply to the authenticated opponent too.
- The rollback library (GGPO) stops on a failed internal assertion - a message box, then the game closes. Every assertion a packet could reach has been replaced by a check that drops the packet or ends the match (unknown message type, wrong input size, a round-trip time outside 0-2 s, a rewind to a frame that is not saved, the opponent's claims about who has left). `tests/test_ggpo.cpp` plays a hostile opponent against the patched library under AddressSanitizer.
- Other protocol versions are refused with a message in the launcher.

Not covered:

- **Your opponent sees your IP address**, and it is inside the join code. Hiding it would need a relay server.
- **Your opponent can end, stall or desync a match** on purpose. The checks are there so that this is the worst they can do.
- **No reconnecting**: if either game restarts, both start again.
- Someone on the network path can still block the connection, and can see that two addresses are exchanging UDP packets and how many.
- A player on the same PC or with access to `spicekof2x.ini` can read the secret.
- **Internet play between two separate connections has not been tested.** Everything was verified with two copies of the game on one PC.

## Launcher

- Libraries are loaded from the Windows system folder only; the launcher statically imports only kernel32, user32, gdi32 and shell32. The game's own bundled `d3dx9_37.dll` is loaded by full path.
- No administrator rights are needed, as long as the game folder is writable by the user.
- "Report a problem" writes one text file. IP addresses, join codes, long hex strings, the game folder path and the Windows user name are removed from the log excerpt in it. Nothing is uploaded.
- Release builds contain none of the network test switches (scripted inputs, damaged-packet sender, simulated loss); `release/check_package.sh` verifies that.

## Reporting a problem

Open an issue on this repository. For anything that could be used against other players, please write to the repository owner privately first.
