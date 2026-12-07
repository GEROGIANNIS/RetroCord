# Milestone status

The detailed acceptance requirements remain in todo.md. This table records evidence, not completion by compilation. Legacy-machine testing was deferred by the user on 2026-12-07; implementation may proceed, but no milestone becomes device-accepted without those results.

| Milestone | Implemented now | Remaining / evidence limit |
| --- | --- | --- |
| M0 audit | SDK declarations for online build, pinned toolchain/dependency, strict PE/import audit, SIMD scan, RNG test | XP/7 VM and hardware tests, full runtime dispatch and minimum CPU validation |
| M1 network/TLS | IPv4, nonblocking sockets, 30-second phase deadlines, SNI, verified chain/hostname, strict bounded HTTP framing, cancellation | App-controlled DNS deadline, IPv6, keep-alive, gzip/deflate, safe redirect following, reconnection; certificate revocation |
| M2 accounts | Bot token and OAuth2 token verification, browser email sign-in with PKCE, OAuth token refresh, memory-only credentials | Live Discord acceptance, multiple profiles, optional encrypted storage and separately authorized personal features |
| M3 REST | API v10, strict bounded JSON, UTF-8/surrogate validation, decimal uint64 snowflakes, route/global cooldowns | Reusable method/endpoint layer, full queue, structured Discord errors and explicit permission model |
| M4 Gateway | Verified WSS, bounded frame parser, masking/fragments, heartbeat/ACK, reconnect/resume, intents and UI dispatch | Authenticated Discord acceptance, compressed events, large-server behavior and prolonged reconnect testing |
| M5 interface | Native split panes, member toggle, dark/light/classic, adjustable fonts, keyboard navigation and message context menu | Legacy display/DPI testing, rich chat rendering, full visual parity |
| M6 channels | Server pages, category grouping, text/announcement channels, active threads, voice/forum labels, topics, unread markers and member pages | Server icons and role colors, archived threads/forum posts, permission computation, caching and administration |
| M7 text | Live create/edit/delete, history paging, send/reply, jump to original, edit/delete own, copy text/link, reactions and pins | Rich rendering, search and mentions, live reaction counts, attachment updates, authenticated operation tests |
| M8 media | One-file uploads and first-attachment saves up to 8 MiB, drag and drop, progress/cancel, attachment names and basic embed text | Image/avatar preview and viewer, multiple attachments, WebP/GIF decoding, thumbnails and disk cache |
| M9 social | Bot account identity | Only documented and authorized API capabilities; unavailable personal-account features explicitly listed |
| M10 notifications | In-memory unread channel markers | Tray, unread counts, sounds, mute/DND, optional startup |
| M11 voice | Current protocol requirements researched, no implementation | Voice Gateway/UDP, current AEAD and DAVE, Opus, legacy audio devices and reconnection |
| M12 advanced media | None; optional | Authorized video/screen sharing after text and voice stability |
| M13 performance | Bounded parser/body/history storage; blocking waits rather than spinning | Actual idle CPU/RAM, 128/256 MB, single-core tests and low-memory/bandwidth modes |
| M14 security | Strict parsing, request validation, no redirect credential forwarding, secure clearing of owned buffers, worker joins, verified TLS | Sustained fuzzing, allocation-failure recovery, image/voice/Gateway review, leak/performance profiling |
| M15 release | Pinned compiler packages and dependency SHA, sanitized tests, PE rejection test, TLS fixtures, debug/release/source ZIPs, licenses/checksums | New GitHub workflow execution, signed/public releases and device acceptance |

## Work order

Validate server browsing, message actions, attachments and live events with a dedicated authorized bot and the target Windows machines. The [reference comparison](docs/REFERENCES.md) tracks feature differences. Expand rich rendering and media after those flows pass. Confirm OAuth authorization and legacy runtime feasibility before personal features, and validate current voice encryption and legacy audio before claiming voice support.
