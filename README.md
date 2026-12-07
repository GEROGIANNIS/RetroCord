# RetroCord TLS — 0.1 development milestone

Native C++ Windows XP SP3 / Windows 7 x86 candidate, inspired by ReviveCE. No Python, Electron, .NET, browser or LAN bridge. **This ZIP contains an offline preview executable and the source of the standalone online candidate, not a compiled online executable.** The wolfSSL dependency was not available in the authoring environment; the provided CI workflow has not yet been run. Never give the offline preview any credentials (it exposes no online login mode).

## Milestones

- M0: native Win32 interface, offline demo, asynchronous worker; preview PE32 built locally, not launched on Windows.
- M1: IPv4 DNS and Winsock TCP, non-blocking socket, select-based 30-second per-phase deadlines. Legacy gethostbyname runs on a worker; its OS-controlled DNS timeout is not bounded by the application.
- M2: wolfSSL 5.9.4 TLS 1.2, SNI, required certificate chain and hostname verification, independently supplied roots, no plaintext fallback. Test TLS calls the public `/api/v10/gateway` endpoint without authentication. The TLS error code is displayed for failures; no separate chain/hostname test reporting yet. Not built or device-tested.
- M3: official Discord bot account verification and one server text channel, newest 20 messages, manual refresh; send plain text with mentions disabled. No Gateway WebSocket, voice, DMs, OAuth2 personal-account messaging, attachments, channel browser or automatic polling. Authentication and messaging not tested live.

## Build the online candidate

1. Extract this archive into a new GitHub repository (including `.github`). Commit and push. In Actions, run **Windows XP x86 candidate** or let push trigger it. This requires an Internet-connected GitHub runner. The build downloads the version-tagged GPL wolfSSL 5.9.4 source. It is not a digest-pinned or fully reproducible toolchain; the actual wolfSSL commit is recorded by the build. Review upstream releases before deploying.
2. Download `RetroCord-XP-candidate` if the build succeeds, extract `RetroCord.exe` and `trust.pem` to the same folder on the target machine. Inspect `PE-imports.txt`; the automated gate rejects some common unsupported imports, not all. If the build fails, use the Actions log; a failure is not an XP-compatible release. The GitHub workflow is an unverified build recipe.
3. Set the correct device clock. Run `RetroCord.exe`. Select Direct bot (wolfSSL TLS 1.2) and click **Test TLS**. Only proceed on a successful verified HTTPS request. Never disable verification to work around an old clock or certificate problem.
4. Create an application and bot at https://discord.com/developers/applications on a modern trusted computer, invite that bot to a server you administer, and grant View Channel, Read Message History and Send Messages in the desired channel. Enable Message Content Intent if applicable. Copy the channel ID via Developer Mode. Enter the official bot token and channel ID, click Connect, then Refresh or Send. Messages are sent as the bot, not as your personal account. No passwords, browser session cookies, or personal account tokens are used. Bot token is kept in active process memory, not persisted; the input is masked and cleared on a login attempt after validation. Windows XP is unsupported and may expose secrets to malware: use a dedicated low-privilege bot and revoke its token after testing. No guarantee of complete in-memory erasure or crash-dump protection.

For Linux local cross-build use Ubuntu 22.04 with `g++-mingw-w64-i686-win32 autoconf automake libtool pkg-config`, plus git and make. Run `bash ci/build.sh`. To build the offline preview using Clang and lld-link instead, run `sh ci/preview.sh` on Linux. For parser tests, `g++ -std=c++11 tests/http_test.cpp -o /tmp/http-test && /tmp/http-test`.

## Trust and transport

`trust/trust.pem` is a snapshot of the local distribution's Mozilla CA root files, not a reviewed Discord-only bundle. It must be kept current via a trusted modern machine. The application loads it from beside the executable and rejects missing/invalid roots, wrong hostnames, and failed TLS handshakes. TLS is pinned to 1.2, no insecure retry. HTTP accepts only identity-encoded Content-Length or chunked bodies, with bounded headers/body; it does not follow redirects or accept EOF-only body framing. 256 KiB decoded body, 512 KiB wire bound, 20 messages per request. No certificate revocation checks are implemented. The exact current Discord certificate chain and TLS configuration were not tested. No alternate-chain workaround from ReviveCE is copied. The trust bundle is intentionally broader than a service-specific bundle to allow CA rotation. Protect its integrity on the target machine.

## Device acceptance checklist

- On clean XP SP3 x86 and Windows 7 SP1, launch candidate without adding runtime DLLs.
- Test TLS with a correct clock and unmodified trust bundle. Repeat with missing trust file, an unrelated trust root, and incorrect date: no successful request should occur.
- With a dedicated bot, verify channel, read latest messages, send a harmless message, disconnect. Check UI responsiveness while disconnected from the Internet. Confirm no secrets are saved to disk. Test invalid bot token and permission denial.
- Verify target CPU capabilities (i486 compiler baseline requested; actual TLS/library instruction requirements unverified). Older Windows releases, XP x64, and pre-SSE machines are not certified.

## Layout

- `src/client.cpp`, `src/core.hpp`, `src/win.hpp`: Win32 UI, Discord REST and bounded JSON parsing.
- `src/tls.cpp`: IPv4 Winsock, deadlines, wolfSSL I/O and HTTPS.
- `src/http.hpp`: bounded HTTP framing.
- `tests/http_test.cpp`: ten HTTP framing tests.
- `ci/build.sh`: cross-build, version pin and PE checks.
- `ci/preview.sh`: locally exercised freestanding offline-preview build.
- `.github/workflows/build.yml`: candidate CI.
- `preview/RetroCord-Offline-Preview.exe`: local build; XP subsystem header, no modern runtime imports.

Sources: https://github.com/wolfSSL/wolfssl/releases/tag/v5.9.4-stable ; https://www.wolfssl.com/documentation/manuals/wolfssl/chapter05.html ; https://discord.com/developers/docs/resources/message ; https://discord.com/developers/docs/events/gateway . The code is supplied under GPL-3.0-or-later for compatibility with the chosen open-source wolfSSL build. The library itself is separately licensed and fetched from upstream. See COPYING.
