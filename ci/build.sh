#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
source ci/toolchain.env
CROSS=${CROSS:-i686-w64-mingw32}
export OBJDUMP=${OBJDUMP:-$CROSS-objdump}
actual=$($CROSS-g++ -dumpfullversion)
if [[ $actual != "$MINGW_GCC_VERSION" ]]; then echo "Expected MinGW GCC $MINGW_GCC_VERSION; found $actual. See docs/BUILDING.md." >&2; exit 1; fi
$CROSS-g++ -v 2>&1 | grep -q '^Thread model: win32$'
mkdir -p build dist
if [[ ! -d build/wolfssl/.git ]]; then
 git init build/wolfssl
 git -C build/wolfssl remote add origin https://github.com/wolfSSL/wolfssl.git
 git -C build/wolfssl fetch --depth 1 origin "$WOLFSSL_COMMIT"
 git -C build/wolfssl checkout --detach "$WOLFSSL_COMMIT"
fi
[[ $(git -C build/wolfssl rev-parse HEAD) == "$WOLFSSL_COMMIT" ]]
# Ignore generated autotools files, but never compile modified tracked sources.
git -C build/wolfssl diff --exit-code HEAD -- '*.c' '*.h' configure.ac Makefile.am
flags='-Os -march=i486 -mno-sse -mno-sse2 -mno-mmx -ffunction-sections -fdata-sections -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -DWOLFSSL_USER_IO -DWOLFSSL_ALT_CERT_CHAINS'
# Cache only the exact dependency/compiler configuration, not unreviewed sources.
config="$WOLFSSL_COMMIT|$($CROSS-gcc -dumpmachine)|$actual|$flags|v2"
if [[ ! -f build/wolf-config.txt || $(cat build/wolf-config.txt) != "$config" ]]; then
 (
  cd build/wolfssl
  [[ ! -f Makefile ]] || make distclean
  ./autogen.sh
  CC=$CROSS-gcc CXX=$CROSS-g++ AR=$CROSS-ar RANLIB=$CROSS-ranlib CFLAGS="$flags" \
   ./configure --host=i686-w64-mingw32 --prefix="$ROOT/build/wolf-install" \
    --enable-static --disable-shared --enable-sni --enable-ecc --enable-aesgcm \
    --disable-examples --disable-crypttests --disable-asm --disable-sp-asm --disable-sys-ca-certs
  make -j"${JOBS:-2}"
  make install
 )
 printf '%s\n' "$config" > build/wolf-config.txt
fi
bash ci/pe-linker-script.sh > build/legacy-pe.ld
common=(-std=c++11 -march=i486 -mno-sse -mno-sse2 -mno-mmx -ffunction-sections -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -DRC_WOLFSSL -Ibuild/wolf-install/include)
link=(-Wl,--no-insert-timestamp,-T,build/legacy-pe.ld -static -static-libgcc -static-libstdc++ -Wl,--gc-sections,--major-subsystem-version,5,--minor-subsystem-version,1,--major-os-version,5,--minor-os-version,1 -Lbuild/wolf-install/lib -lwolfssl -lws2_32 -ladvapi32 -luser32 -lgdi32 -lcomdlg32 -lshell32)
for mode in release debug; do
 stage="dist/$mode"; mkdir -p "$stage"
 if [[ $mode == release ]]; then optimize=(-Os -s); else optimize=(-Og -g3); fi
 "$CROSS-g++" "${common[@]}" "${optimize[@]}" src/client.cpp src/tls.cpp src/diagnostics.cpp -mwindows "${link[@]}" -o "$stage/RetroCord.exe"
 bash ci/audit-pe.sh "$stage/RetroCord.exe" "$stage"
 cp trust/trust.pem "$stage/trust.pem"
 cp README.md MVP.md ROADMAP.md CHANGELOG.md SECURITY.md LICENSE COPYING VALIDATION.txt todo.md "$stage/"
 mkdir -p "$stage/licenses" "$stage/docs"
 cp build/wolfssl/COPYING "$stage/licenses/wolfSSL-COPYING"
 cp ci/GCC-RUNTIME-EXCEPTION.txt "$stage/licenses/"
 cp trust/README.md "$stage/licenses/certificates.md"
 cp trust/provenance.txt "$stage/licenses/certificate-provenance.txt"
 cp /usr/share/common-licenses/MPL-2.0 "$stage/licenses/Mozilla-MPL-2.0.txt"
 cp docs/*.md "$stage/docs/"
 {
  printf 'RetroCord 0.4 development candidate (%s)\n' "$mode"
  printf 'wolfSSL %s commit %s\n' "$WOLFSSL_VERSION" "$WOLFSSL_COMMIT"
  "$CROSS-g++" --version
  "$CROSS-objdump" --version | head -1
  printf '\nApplication source base: '; git rev-parse HEAD 2>/dev/null || printf 'source archive (no Git metadata)\n'
  printf 'Working-tree changes are included in the companion source archive.\n'
  printf '\nTarget: x86 PE32, Windows subsystem 5.1; XP/7 device tests pending.\n'
 } > "$stage/BUILD-INFO.txt"
 (cd "$stage"; find . -type f ! -name SHA256SUMS -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > SHA256SUMS)
 rm -f "dist/RetroCord-0.4-$mode.zip"
 (cd "$stage"; zip -q -r "../RetroCord-0.4-$mode.zip" .)
done
# Keep source beside binaries when redistributing GPL builds.
mkdir -p dist/source
source_paths=(.clang-format src tests ci .github docs trust README.md MVP.md ROADMAP.md CHANGELOG.md SECURITY.md LICENSE COPYING VALIDATION.txt todo.md)
tar -czf dist/source/RetroCord-source.tar.gz "${source_paths[@]}"
git -C build/wolfssl archive --format=tar.gz --prefix=wolfssl/ "$WOLFSSL_COMMIT" > dist/source/wolfSSL-source.tar.gz
cp LICENSE COPYING ci/GCC-RUNTIME-EXCEPTION.txt dist/source/
rm -f dist/RetroCord-0.4-source.zip
(cd dist/source; zip -q -r ../RetroCord-0.4-source.zip .)
(cd dist; sha256sum RetroCord-0.4-{release,debug,source}.zip > SHA256SUMS)
# Dedicated transport test binary has the only host/port/trust override.
"$CROSS-g++" "${common[@]}" -Os -DRC_TLS_TEST tests/tls_probe.cpp src/tls.cpp src/diagnostics.cpp "${link[@]}" -o build/tests/tls-probe.exe
"$CROSS-g++" "${common[@]}" -Os -DRC_TLS_TEST tests/gateway_test.cpp src/tls.cpp src/diagnostics.cpp "${link[@]}" -o build/tests/gateway-test.exe
"$CROSS-g++" "${common[@]}" -Os -DRC_TLS_TEST -DRC_OAUTH_TEST src/client.cpp src/tls.cpp src/diagnostics.cpp -mwindows "${link[@]}" -o build/tests/oauth-fixture.exe
cp trust/trust.pem build/tests/trust.pem
"$CROSS-g++" -std=c++11 -Os -static tests/ui_test.cpp -luser32 -lws2_32 -lshell32 -o build/tests/ui-test.exe
"$CROSS-g++" -std=c++11 -Os -static tests/core_test.cpp src/diagnostics.cpp -luser32 -lws2_32 -lshell32 -o build/tests/core-test.exe
printf 'Release, debug and companion source ZIPs are in dist/.\n'
