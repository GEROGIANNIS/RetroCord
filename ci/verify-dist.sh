#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../dist"

sha256sum --strict -c SHA256SUMS
scratch=$(mktemp -d)
trap 'rm -r -- "$scratch"' EXIT

for mode in release debug; do
 archive="RetroCord-0.4-$mode.zip"
 unzip -tq "$archive"
 mkdir "$scratch/$mode"
 unzip -q "$archive" -d "$scratch/$mode"
 (
  cd "$scratch/$mode"
  sha256sum --strict -c SHA256SUMS
  test -s RetroCord.exe
  test -s trust.pem
  test -s licenses/wolfSSL-COPYING
 )
 # Ensure the executable and trust bundle exercised by the tests match the ZIP.
 cmp "$scratch/$mode/RetroCord.exe" "$mode/RetroCord.exe"
 cmp "$scratch/$mode/trust.pem" "$mode/trust.pem"
done

unzip -tq RetroCord-0.4-source.zip
unzip -q RetroCord-0.4-source.zip -d "$scratch/source"
tar -tzf "$scratch/source/wolfSSL-source.tar.gz" > "$scratch/wolfssl-files.txt"
tar -tzf "$scratch/source/RetroCord-source.tar.gz" > "$scratch/source-files.txt"
grep -Fxq 'wolfssl/COPYING' "$scratch/wolfssl-files.txt"
for path in src/client.cpp src/tls.cpp src/gateway.hpp src/files.hpp src/diagnostics.cpp src/diagnostics.hpp ci/build.sh LICENSE; do
 grep -Fxq "$path" "$scratch/source-files.txt"
done
if grep -Eq '^(references|build|dist)/' "$scratch/source-files.txt"; then
 echo 'The source archive includes a local reference or build directory.' >&2
 exit 1
fi
echo 'Portable release, debug and source archives verified.'
