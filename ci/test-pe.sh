#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
cat > build/tests/modern-import.cpp <<'CPP'
#define _WIN32_WINNT 0x0600
#include <windows.h>
int main(){return (int)GetTickCount64();}
CPP
"${CROSS:-i686-w64-mingw32}-g++" build/tests/modern-import.cpp -mwindows -static -Wl,--major-subsystem-version,5,--minor-subsystem-version,1,--major-os-version,5,--minor-os-version,1 -o build/tests/modern-import.exe
if bash ci/audit-pe.sh build/tests/modern-import.exe build/tests/modern-report > build/tests/modern-audit.log 2>&1; then
 echo 'PE gate accepted a Vista-only import.' >&2; exit 1
fi
grep -q 'kernel32.dll GetTickCount64' build/tests/modern-audit.log
echo 'PE gate correctly rejected an executable with a Vista-only import.'
cat > build/tests/simd.cpp <<'CPP'
int main(){__asm__ volatile("pxor %%xmm0, %%xmm0" ::: "xmm0");return 0;}
CPP
"${CROSS:-i686-w64-mingw32}-g++" build/tests/simd.cpp -msse2 -mwindows -static -Wl,--major-subsystem-version,5,--minor-subsystem-version,1,--major-os-version,5,--minor-os-version,1 -o build/tests/simd.exe
if bash ci/audit-pe.sh build/tests/simd.exe build/tests/simd-report > build/tests/simd-audit.log 2>&1; then
 echo 'PE gate accepted an executable containing SIMD instructions.' >&2; exit 1
fi
grep -q 'SIMD instructions found' build/tests/simd-audit.log
echo 'PE gate correctly rejected an executable containing SSE2 instructions.'
