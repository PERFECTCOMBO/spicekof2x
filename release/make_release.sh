#!/bin/sh
# usage: make_release.sh <version> <d3d9.dll> <launcher.exe> <netplay 0|1> "<notes>"   -> files to attach to the GitHub release
set -e
mkdir -p "v$1" && cp "$2" "v$1/spicekof2x_d3d9.dll" && cp "$3" "v$1/spicekof2x_launcher.exe"
{ echo "version=$1"; echo "netplay=$4"; echo "notes=$5"
  echo "d3d9=$(sha256sum "v$1/spicekof2x_d3d9.dll" | cut -d' ' -f1)"; echo "launcher=$(sha256sum "v$1/spicekof2x_launcher.exe" | cut -d' ' -f1)"; } > "v$1/update.txt"
cat "v$1/update.txt"
