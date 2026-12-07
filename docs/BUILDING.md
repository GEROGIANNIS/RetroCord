# Building

## Canonical environment

Ubuntu 22.04 x86_64, MinGW GCC 10.3.0 Win32-thread backend (MSVCRT), binutils 2.38 and MinGW headers 8.0.0. Exact package revisions are in ci/toolchain.env; this package labels its executable version 10-win32 20220113. The original successful Actions run used this compiler line. A local trial with MinGW GCC 13.2 imported GetThreadId from its static runtime, so the build refuses an unreviewed compiler version.

```sh
source ci/toolchain.env
sudo apt-get update
sudo apt-get install -y \
  "gcc-mingw-w64-base=$MINGW_PACKAGE_VERSION" \
  "gcc-mingw-w64-i686-win32=$MINGW_PACKAGE_VERSION" \
  "gcc-mingw-w64-i686-win32-runtime=$MINGW_PACKAGE_VERSION" \
  "g++-mingw-w64-i686-win32=$MINGW_PACKAGE_VERSION" \
  "binutils-mingw-w64-i686=$MINGW_BINUTILS_VERSION" \
  "mingw-w64-common=$MINGW_HEADERS_VERSION" \
  "mingw-w64-i686-dev=$MINGW_HEADERS_VERSION" \
  autoconf automake libtool pkg-config git make g++ zip
bash ci/test.sh
bash ci/build.sh
bash ci/test-pe.sh
```

Other Linux hosts can extract those same Ubuntu 22.04 cross-compiler packages into a private directory and add its usr/bin to PATH. If no unversioned compiler alternatives exist, create local i686-w64-mingw32-gcc/g++ symlinks to their -win32 executables. Do not change global compiler alternatives. CROSS and OBJDUMP can select an explicit prefix. Tests require host g++, not a target runtime. ASan/UBSan can be disabled with SANITIZE=0 only for diagnosis, not release acceptance.

The script fetches wolfSSL at an exact commit, verifies tracked C/header sources are unchanged, builds a static TLS library with assembly and system CA loading disabled, and supplies only custom Winsock I/O. wolfSSL alternate-chain support selects a path to trusted bundled roots despite unnecessary appended cross-signatures. Source/application flags request i486 and explicitly disable SSE/SSE2/MMX. Application zero-initialized buffers use BSS rather than per-variable data sections, keeping those zeroes out of the portable file. Prebuilt GCC runtimes still require a linked-code CPU audit; source flags alone do not prove an i486 executable.

Release uses -Os and stripped symbols; debug uses -Og/-g3. The TLS dependency is the same optimized library in both. Headers specify PE32 GUI, OS/subsystem 5.1. Every import must match the reviewed allowlist. The pinned MinGW linker places exception tables in .text by default; ci/pe-linker-script.sh moves those data tables to read-only .rdata so the SIMD scan examines instructions rather than exception metadata. Remaining default linker layout is preserved. PE timestamps are zeroed. Tests deliberately build an executable with GetTickCount64 and require rejection. New APIs require a documented XP export check before changing ci/xp-imports.txt.

## Outputs

- dist/RetroCord-0.3-release.zip: portable executable, roots, reports, documentation, licenses and per-file hashes.
- dist/RetroCord-0.3-debug.zip: debug candidate with the same supporting files.
- dist/RetroCord-0.3-source.zip: exact working application sources/build scripts and pinned wolfSSL source.
- dist/SHA256SUMS: hashes for all three ZIPs.
- build/tests/tls-probe.exe: test-only network probe, excluded from portable ZIPs.

Keep source and binary archives available together on redistribution. GCC runtime license exception and Mozilla certificate-data notices are included. Application and wolfSSL GPL texts are included. Developer package repository availability and host autotools are not fully hermetic; exact package pins and recorded provenance do not promise byte-for-byte identical builds.

## Test tools

For Wine tests, install Wine with 32-bit support, Node.js and OpenSSL, then run bash ci/test-tls.sh (under xvfb-run -a on a headless host). Tests use a dedicated build/wine-prefix. Node/OpenSSL/Wine are development tools only; they are not shipped or required on Windows.

The historical freestanding offline-preview build remains available through ci/preview.sh using Clang/lld-link. The online candidate defaults to an offline mode too. When MinGW is available, the preview script also supports a freestanding MinGW build with no C++ runtime. The current preview was rebuilt and audited through that branch; the Clang branch has not been rerun.
