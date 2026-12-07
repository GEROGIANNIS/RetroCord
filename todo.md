# RetroCord — Full Legacy Discord Client Development

## 1. Project objective

Continue developing the existing repository:

https://github.com/GEROGIANNIS/RetroCord

The objective is to create a fast, lightweight, feature-rich native Discord client for legacy Windows computers, particularly Windows XP and Windows 7.

Use ReviveCE as an architectural reference:

https://github.com/GEROGIANNIS/ReviveCE

Do not rewrite the existing project unnecessarily. Inspect the source code, build scripts and successful GitHub Actions workflow before making changes.

## 2. Mandatory technical requirements

- Native C or C++.
- Native Win32 interface.
- Windows XP SP3 x86 compatibility.
- Windows 7 x86 and x64 compatibility.
- Preserve the existing i486 compilation target where practical.
- No mandatory SSE2 instruction requirement.
- Winsock 2 networking.
- Statically linked wolfSSL.
- TLS 1.2 and optionally TLS 1.3.
- Independent certificate trust bundle.
- No reliance on Windows Schannel.
- No Python runtime.
- No Electron.
- No Chromium.
- No WebView2.
- No .NET runtime.
- No mandatory proxy or bridge server.
- Minimal external dependencies.
- Portable executable.
- Support resolutions as low as 640×480.
- Minimize RAM, CPU and disk consumption.

## 3. M0 — Audit and compatibility

- Inspect the existing implementation.
- Verify all imported Windows API functions exist on Windows XP.
- Verify PE headers and subsystem versions.
- Check compatibility of statically linked libraries.
- Verify cryptographic random-number generation.
- Remove accidental dependencies on newer Windows versions.
- Check CPU instruction requirements.
- Test on Windows XP and Windows 7 virtual machines.
- Document actual minimum system requirements.

## 4. M1 — Networking and TLS

- Reliable IPv4 DNS resolution.
- Optional IPv6 support.
- Non-blocking Winsock connections.
- Connection and read/write deadlines.
- Robust TLS handshakes.
- SNI support.
- Certificate-chain verification.
- Hostname verification.
- Modern cipher-suite support.
- Certificate bundle updates.
- HTTP/1.1 keep-alive.
- Chunked transfer encoding.
- Content-Length handling.
- Safe redirects.
- Gzip and deflate decompression.
- Bounded response sizes.
- Automatic reconnection.
- Network interruption recovery.
- Credential-safe diagnostic logging.
- Never disable certificate verification or fall back to plaintext.

## 5. M2 — Authentication and account management

- Implement documented Discord authentication methods.
- Official OAuth2 integration for supported user features.
- Bot authentication.
- Account identity display.
- OAuth2 token refresh and expiration handling.
- Multiple authorized account profiles.
- Optional secure local credential storage.
- Logout.
- Forget saved account.
- Clear expired credentials.
- Handle authentication failures and revoked access.
- Determine which personal-account features require Discord approval.
- Do not collect Discord passwords or extract browser session credentials.

## 6. M3 — Discord REST API

- Complete reusable HTTP API layer.
- Supported Discord API version.
- Robust JSON parser.
- UTF-8 and Unicode handling.
- Correct handling of 64-bit Discord snowflake IDs.
- Request queue.
- Rate-limit handling.
- HTTP 429 handling.
- Retry-After support.
- Global and per-route rate limits.
- Permission checks.
- Structured error reporting.
- API response validation.

## 7. M4 — Discord Gateway and WebSockets

Implement the documented Discord Gateway protocol over verified wolfSSL connections.

- WebSocket handshake.
- WebSocket frame encoding and decoding.
- Client frame masking.
- Fragmented frames.
- Ping and pong.
- Gateway heartbeat.
- Heartbeat acknowledgements.
- Session identification.
- Session resumption.
- Reconnection.
- Event sequence tracking.
- Gateway intents.
- Compressed event support.
- Real-time event dispatch.
- Proper handling of invalid sessions.

Avoid continuous REST polling when Gateway events are available.

## 8. M5 — Main interface

Create a traditional Discord-style layout using lightweight native Win32 controls.

- Server list on the left.
- Channel list beside the server list.
- Central message history.
- Member list on the right.
- Message composition field.
- Connection status.
- Account information.
- Resizable panels.
- Collapsible sidebars.
- Dark theme.
- Light theme.
- Classic Windows theme.
- Keyboard navigation.
- Context menus.
- Adjustable font sizes.
- High-DPI handling.
- Efficient drawing with minimal flickering.

Do not use an embedded browser to render messages.

## 9. M6 — Servers and channels

- Server discovery through authorized API access.
- Server icons.
- Channel categories.
- Text channels.
- Announcement channels.
- Voice channel listing.
- Forum channel listing.
- Threads.
- Channel topics.
- Channel permissions.
- Member lists.
- Role colors.
- Server switching.
- Channel switching.
- Unread indicators.
- Channel history caching.
- Server and channel management where permitted.

## 10. M7 — Complete text messaging

- Real-time incoming messages.
- Send messages.
- Edit own messages.
- Delete messages where permitted.
- Reply to messages.
- Message references.
- Message timestamps.
- Author names and avatars.
- Message history pagination.
- Jump to message.
- Copy message text.
- Copy message links.
- Mentions.
- Reactions.
- Unicode emojis.
- Custom emojis.
- Spoiler tags.
- Markdown formatting.
- Code blocks.
- Hyperlinks.
- Pinned messages.
- Typing indicators where supported.
- Message search where supported.
- Message context menus.
- Preserve scroll position.
- Automatic scrolling when appropriate.

## 11. M8 — Media and attachments

- Image previews.
- Avatar thumbnails.
- JPEG decoding.
- PNG decoding.
- GIF decoding with optional animation.
- WebP decoding.
- Image viewer.
- File downloads.
- Attachment uploads.
- Drag-and-drop file uploads.
- Download progress.
- Upload progress.
- Cancel transfers.
- Safe filename handling.
- Link previews.
- Rich message embeds.
- Stickers where supported.
- Configurable maximum download size.
- Disk-based thumbnail cache.
- Option to disable automatic media loading.

All decoding libraries must support Windows XP and be selected for low resource consumption.

## 12. M9 — Social features

Implement only features available through documented and authorized APIs.

- User profiles.
- Presence information.
- Online and offline indicators.
- Activity information.
- User avatars.
- Roles.
- Member information.
- Supported direct-message interactions.
- Supported friend and relationship features.
- Blocking and privacy controls where available.

Clearly label features that require additional Discord authorization or are unavailable through the public API.

## 13. M10 — Notifications

- Windows system tray icon.
- Unread message counters.
- Mention notifications.
- Private message notifications where supported.
- Notification sounds.
- Flash taskbar.
- Minimize to tray.
- Per-channel notification settings.
- Mute channels locally.
- Do-not-disturb setting.
- Optional startup with Windows.

## 14. M11 — Voice communication

Investigate and implement supported Discord voice functionality.

- Voice Gateway.
- UDP transport through Winsock.
- Voice session negotiation.
- Current Discord voice encryption requirements.
- DAVE protocol support where required.
- Statically linked Opus codec.
- Microphone input.
- Speaker output.
- Windows XP-compatible waveIn/waveOut or DirectSound.
- Push-to-talk.
- Microphone mute.
- Deafen.
- Volume controls.
- Audio device selection.
- Jitter buffering.
- Packet-loss handling.
- Voice activity detection.
- Speaking indicators.
- Voice reconnection.

Do not rely on outdated encryption protocols that Discord no longer accepts.

## 15. M12 — Advanced media

Treat these as optional advanced milestones:

- Video calling where authorized.
- Webcam capture.
- Video decoding.
- Screen capture.
- Screen sharing where authorized.
- Hardware-independent software rendering.
- Low-resolution video modes.
- Configurable frame rates.
- CPU-aware quality adjustment.

Prioritize text and voice stability before implementing video.

## 16. M13 — Performance optimization

Target low-end legacy hardware.

- Test on single-core processors.
- Test with 128 MB and 256 MB RAM systems.
- Aim for less than 32 MB idle application RAM for basic text chat, if achievable.
- Aim for minimal idle CPU utilization.
- Lazy-load avatars and images.
- Virtualize long message lists.
- Avoid loading complete server histories into memory.
- Use bounded caches.
- Reuse network connections.
- Avoid busy-waiting.
- Provide low-memory mode.
- Provide low-bandwidth mode.
- Provide text-only mode.
- Allow disabling animations.
- Measure performance rather than claiming untested results.

## 17. M14 — Security and stability

- Validate all untrusted network input.
- Bound memory allocations.
- Prevent integer overflows.
- Prevent buffer overflows.
- Safe JSON parsing.
- Safe image decoding.
- Protect stored credentials.
- Never log secrets.
- Verify TLS certificates and hostnames.
- Prevent authorization headers from leaking across redirects.
- Handle malformed WebSocket frames.
- Recover from connection failures.
- Graceful shutdown.
- Thread synchronization.
- Detect and fix memory leaks.
- Review dependency licenses.
- Track security updates for all bundled libraries.

## 18. M15 — GitHub Actions and releases

Preserve and improve the existing successful GitHub Actions build.

- Pin compiler and dependency versions.
- Pin dependency commit hashes.
- Build automatically on every push.
- Run automated unit tests.
- Run HTTP parser tests.
- Run JSON parser tests.
- Run WebSocket parser tests.
- Run rate-limit tests.
- Run malformed-input tests.
- Verify executable architecture.
- Verify minimum Windows subsystem version.
- Audit imported Windows functions.
- Produce portable release ZIP archives.
- Include required certificate bundles.
- Include dependency licenses and source obligations.
- Include SHA-256 checksums.
- Generate release notes.
- Produce debug and release builds.

## 19. Documentation

Maintain the following files:

- README.md
- MVP.md
- ROADMAP.md
- CHANGELOG.md
- SECURITY.md
- LICENSE
- docs/BUILDING.md
- docs/ARCHITECTURE.md
- docs/COMPATIBILITY.md
- docs/TESTING.md
- docs/NETWORKING.md
- docs/API_LIMITATIONS.md

Document every milestone, implementation decision and known limitation.

## 20. Development methodology

Follow the same milestone-based approach as ReviveCE.

1. Audit existing code.
2. Implement one milestone at a time.
3. Compile after each major change.
4. Run automated tests.
5. Produce a downloadable executable.
6. Test on actual legacy Windows installations.
7. Document results.
8. Fix regressions before starting the next milestone.

Do not mark features complete merely because compilation succeeded. Separate implemented, compiled, emulator-tested and physical-device-tested status.

The final deliverable should be a genuinely usable, lightweight native Discord client for legacy hardware, with the maximum functionality available through authorized Discord APIs.
## 21. Execution record — 2026-12-07

The full specification above remains open. See [ROADMAP.md](ROADMAP.md) for per-milestone status and [VALIDATION.txt](VALIDATION.txt) for actual evidence.

- Implemented and compiled: hardened HTTP/JSON/Unicode handling, checked 64-bit IDs, server-provided cooldowns, bot identity, Older/Latest paging, cancellation and credential cleanup.
- Built locally: release/debug portable candidates and a rebuilt freestanding offline preview; pinned compiler/dependency, strict PE/import/SIMD gates, licenses, source archives and SHA-256 checksums.
- Tested locally: sanitizer parser/rate-limit tests, 50,000 malformed-input mutations, native UI/core and TLS positive/negative/cancellation fixtures under Wine. Verified HTTP 200 from the public Discord Gateway REST endpoint with TLS 1.2 and bundled trust.
- Deferred by user: XP/Windows 7 testing on a target machine. Wine results are recorded separately and do not certify those operating systems.
- Still pending: authenticated Discord acceptance, full Gateway integration, OAuth2, server/channel browser and the remaining M4–M15 feature work. No complete milestone or physical-device result is claimed solely from compilation.

Portable test candidate: `dist/RetroCord-0.2-release.zip` (generated locally, not committed or published).


## 22. Reference clients and 0.3 text candidate

The three reference repositories are cloned under the ignored `references/` directory. [docs/REFERENCES.md](docs/REFERENCES.md) lists the revisions, source observations and feature comparison.

The new candidate includes the native server/channel/member layout, verified Gateway events, message actions, pin browsing, and bounded file transfers. [ROADMAP.md](ROADMAP.md) tracks remaining work and [VALIDATION.txt](VALIDATION.txt) records local evidence. XP/Windows 7 and authenticated Discord testing remain pending.
