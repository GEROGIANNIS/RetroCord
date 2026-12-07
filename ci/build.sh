#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$PWD"; mkdir -p build dist
CROSS=i686-w64-mingw32
if [ ! -d build/wolfssl/.git ]; then
 git clone --depth 1 --branch v5.9.4-stable https://github.com/wolfSSL/wolfssl.git build/wolfssl
fi
cd build/wolfssl
[ "$(git describe --tags --exact-match)" = v5.9.4-stable ]
git rev-parse HEAD > "$ROOT/dist/wolfssl-commit.txt"
./autogen.sh
# Use the MSVCRT Win32 cross compiler, conservative x86 instructions and static TLS.
CC=$CROSS-gcc CXX=$CROSS-g++ AR=$CROSS-ar RANLIB=$CROSS-ranlib \
 CFLAGS='-Os -march=i486 -D_WIN32_WINNT=0x0501 -DWINVER=0x0501' \
 ./configure --host=$CROSS --prefix="$ROOT/build/wolf-install" --enable-static --disable-shared --enable-sni --enable-ecc --enable-aesgcm --disable-examples --disable-crypttests --disable-asm
make -j2
make install
cd "$ROOT"
$CROSS-g++ -std=c++11 -Os -march=i486 -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -DRC_WOLFSSL -Ibuild/wolf-install/include src/client.cpp src/tls.cpp \
 -static -static-libgcc -static-libstdc++ -mwindows -Wl,--major-subsystem-version,5,--minor-subsystem-version,1,--major-os-version,5,--minor-os-version,1 \
 -Lbuild/wolf-install/lib -lwolfssl -lws2_32 -ladvapi32 -lcrypt32 -luser32 -lgdi32 -o dist/RetroCord.exe
cp trust/trust.pem dist/trust.pem
cp README.md dist/README.md
cp build/wolfssl/COPYING dist/wolfssl-COPYING 2>/dev/null || cp build/wolfssl/LICENSE dist/wolfssl-LICENSE
$CROSS-objdump -p dist/RetroCord.exe > dist/PE-imports.txt
# This gate catches common Vista+ dependencies; it is not proof of XP compatibility.
grep -Eq 'MajorSubsystemVersion[[:space:]]+5' dist/PE-imports.txt
grep -Eq 'MinorSubsystemVersion[[:space:]]+1' dist/PE-imports.txt
if grep -Eiq 'DLL Name: (bcrypt|ncrypt|api-ms-|ucrtbase|vcruntime|libgcc|libstdc\+\+|libwinpthread)|[[:space:]](InitializeCriticalSectionEx|GetTickCount64|GetSystemTimePreciseAsFileTime|GetSystemTimeAsFileTimePrecise|GetFileInformationByHandleEx|GetFinalPathNameByHandle[AW]|AcquireSRWLockExclusive|InitializeSRWLock|GetAddrInfoEx[AW]|WSAPoll|InitializeConditionVariable|SleepConditionVariableCS|GetThreadId|GetCurrentProcessorNumber|GetLogicalProcessorInformationEx|SetThreadStackGuarantee|GetLocaleInfoEx|CompareStringEx|LCMapStringEx|GetUserDefaultLocaleName|InetPton[AW]|CancelIoEx)[[:space:]]*$' dist/PE-imports.txt; then
 echo 'Potential unsupported XP import; inspect PE-imports.txt.' >&2; exit 1
fi
