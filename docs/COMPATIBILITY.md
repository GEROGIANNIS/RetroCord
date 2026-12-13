# Compatibility evidence

## Targets and actual requirements

Targets: Windows XP SP3 x86; Windows 7 x86 and Windows 7 x64 with WoW64. The produced binary is x86 PE32, not a native x64 build. It specifies OS/subsystem 5.1 and imports only reviewed XP-era system DLL exports. No external C++ runtime DLL, wolfSSL DLL, Schannel, Python, .NET or browser engine is required. Internet use needs Winsock 2, a valid clock and adjacent trust.pem. The production native UI opens within the desktop work area, up to 900×640, and supports resizing down to 460×360 outer-window dimensions. Narrow windows stack the server and channel lists. The chat font is adjustable. Physical display, DPI and font checks remain pending.

Actual minimum CPU and RAM are **not established by physical testing**. Application/wolfSSL compilation requests i486 with SSE/SSE2/MMX and assembly acceleration disabled. The audit rejects SIMD registers in all linked code. Prebuilt MinGW/GCC runtime code can include CMOV or other instructions newer than i486; CPU-review.txt records candidates. Until runtime execution paths are audited/device-tested, an i486/Pentium guarantee is not justified. A Pentium Pro or later is the conservative candidate CPU baseline, subject to testing. No SIMD instruction was found by the release gate; this is static evidence, not a pre-SSE device test.

## Evidence levels

| Check | Evidence |
| --- | --- |
| Original repository build | GitHub Actions run 47786579314 succeeded at a63d9c7 |
| Current parser/rate-limit behavior | Host sanitizer and deterministic mutation tests; see VALIDATION.txt |
| Current cross-compilation | Release/debug build and provenance reports; see VALIDATION.txt |
| Import/subsystem check | Automated allowlist plus PE32/NT5.1 gate; not an OS launch test |
| RNG | wolfSSL RNG self-test under Wine; not a cryptographic certification |
| Verified TLS | Local CA/hostname positive/negative Wine fixtures; plus a successful public Discord /api/v10/gateway request under Wine on 2026-12-07 |
| XP SP3 x86 | Pending VM/physical-machine test |
| Windows 7 x86 / x64 | Pending VM/physical-machine test |
| Low-memory/single-core performance | Unmeasured |
| Live authenticated Discord behavior | Untested in this workspace; no bot credentials supplied |

## Audit decisions

MinGW GCC 13.2 was tried locally and its statically linked threading runtime imported Vista's GetThreadId. The compiler remains pinned to the original GCC 10.3 Win32 toolchain. wolfSSL default socket error reporting referenced strcpy_s, which cannot be assumed in XP's MSVCRT; the build excludes default socket I/O with WOLFSSL_USER_IO. wolfSSL system-root loading is disabled to keep trust independent. wolfSSL alternate-chain mode is enabled after reproducing rejection of Discord’s unnecessary appended cross-signed CA; a valid path must still reach a bundled root. RNG uses wolfSSL's Windows CryptAcquireContext/CryptGenRandom path, without a time/rand fallback. Required imports are checked on both debug and release output.

The allowlist is a regression gate, not a complete loader/runtime proof: dynamically resolved APIs, OS DLL implementation differences, font rendering and device drivers still need testing. Optional static-runtime dispatch may reference newer APIs by GetProcAddress; it must safely fall back on XP. Never add unsupported imports merely to make the gate green.

The diagnostic log uses the XP-era Shell32 export for the per-user folder and Kernel32 exports to create the directory, rotate files, and serialize writers. [SHGetFolderPathW](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shgetfolderpathw), [CreateDirectoryW](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createdirectoryw), [MoveFileExW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-movefileexw), [CreateMutexW](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-createmutexw), [ReleaseMutex](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-releasemutex).

The additional exports for timestamps, process IDs, finding Notepad, and diagnosing file dialogs also document XP or earlier as the minimum client. [GetSystemTime](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemtime), [GetCurrentProcessId](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getcurrentprocessid), [GetSystemDirectoryW](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemdirectoryw), [CommDlgExtendedError](https://learn.microsoft.com/en-us/windows/win32/api/commdlg/nf-commdlg-commdlgextendederror).

Authoritative references: [CryptGenRandom minimum Windows XP](https://learn.microsoft.com/en-us/windows/win32/api/wincrypt/nf-wincrypt-cryptgenrandom), [wolfSSL porting/RNG](https://www.wolfssl.com/documentation/manuals/wolfssl-porting-guide/section02.html), [original Actions result](https://github.com/GEROGIANNIS/RetroCord/actions/runs/47786579314).
