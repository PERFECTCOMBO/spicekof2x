#!/bin/sh
# check_package.sh <zip>   - refuses a release package that contains anything it should not
# Looks for: files outside the allow-list (so no game files, keys or test programs), private-key material, the network
# test switches and test code of the test build, the old Discord webhook address, and unexpected DLL imports.
set -e
Z="$1"; T=$(mktemp -d); unzip -q "$Z" -d "$T"; bad=0
note() { echo "  $1"; }
fail() { echo "FAIL: $1"; bad=1; }
echo "contents:"; (cd "$T" && find . -type f | sort | sed 's/^/  /')
(cd "$T" && find . -type f | sed 's#.*/##') | while read -r f; do case "$f" in d3d9.dll|"KOF XIII Launcher.exe"|README.txt|LICENSE-GGPO.txt) ;; *) echo "FAIL: unexpected file in package: $f"; touch "$T/.bad";; esac; done
[ -f "$T/.bad" ] && bad=1
# every file, whatever its name (the package folder has spaces in it): a file that cannot be read is a failure, not a skip
find "$T" -type f ! -name .bad > "$T/.list"
while IFS= read -r p; do
  f="${p#$T/}"
  [ -r "$p" ] || { echo "FAIL: cannot read $f"; touch "$T/.bad"; continue; }
  grep -a -q "PRIVATE KEY" "$p" && { echo "FAIL: private key material in $f"; touch "$T/.bad"; }
  strings -a "$p" | grep -q "discord.com/api/webhooks" && { echo "FAIL: webhook address in $f"; touch "$T/.bad"; }
  for w in NetFuzz NetAttack NetLossPct NetScript NetLatencyMs update_tests wintest_results TestSource "netfuzz:"; do strings -a "$p" | grep -q "$w" && { echo "FAIL: test-build marker '$w' in $f"; touch "$T/.bad"; }; done
  echo "  checked: $f"
done < "$T/.list"
rm -f "$T/.list"; [ -f "$T/.bad" ] && bad=1
D=$(find "$T" -name d3d9.dll); L=$(find "$T" -name "KOF XIII Launcher.exe")
[ -n "$D" ] && [ -n "$L" ] || fail "d3d9.dll or the launcher is missing"
if command -v llvm-objdump >/dev/null 2>&1; then
  echo "launcher imports: $(llvm-objdump -p "$L" | grep 'DLL Name' | sed 's/.*: //' | tr '\n' ' ')"
  for i in $(llvm-objdump -p "$L" | grep 'DLL Name' | sed 's/.*: //' | tr 'A-Z' 'a-z'); do case "$i" in kernel32.dll|user32.dll|gdi32.dll|shell32.dll) ;; *) fail "launcher statically imports $i (not a Windows known DLL)";; esac; done
  echo "d3d9.dll imports: $(llvm-objdump -p "$D" | grep 'DLL Name' | sed 's/.*: //' | tr '\n' ' ')"
fi
strings -a "$L" | grep -q "releases/latest/download" || fail "launcher has no update address"
echo "sha256:"; (cd "$T" && find . -type f ! -name .bad ! -name .list -exec sha256sum {} \; | sed 's/^/  /')
rm -rf "$T"
[ $bad = 0 ] && echo "PACKAGE OK" || { echo "PACKAGE REFUSED"; exit 1; }
