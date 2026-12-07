# Changelog

## 0.4 development candidate

- Added Discord browser sign-in with email on Discord's site, PKCE, a local callback and a manual callback for a browser on another device.
- Added OAuth2 access token sign-in, identity, server memberships and access-token renewal where supported.
- Kept bot-token login available for chat.
- Made the main window adapt to desktop size and narrow layouts, with a 460×360 minimum.

## 0.3 development candidate

- Added native server, channel, chat and member panels with dark, light and classic themes.
- Added verified Gateway WebSockets with heartbeat, resume and live text events.
- Added replies, edits, deletes, reactions, pinned messages, copy links and jump to original.
- Added file upload and first-attachment download with cancellation, drag and drop, and transfer status.
- Compared EveryDiscord, Talk32 and Discord Messenger in [docs/REFERENCES.md](docs/REFERENCES.md).


## 0.2 development candidate — 2026-12-07

- Strict allocation-free JSON grammar, UTF-8 and Unicode-surrogate validation with bounded depth/tokens; checked decimal 64-bit snowflake IDs.
- Hardened HTTP status, field, body, chunk extension and trailer parsing; explicit zero-capacity and overflow checks.
- Fractional Retry-After/reset delays, bounded route/shared/global cooldown tracking and wrap-safe tick deadlines. No automatic replay of message sends.
- Bot account identity, Older/Latest history pages, invalid-account response checks, and credential clearing on HTTP 401.
- Network cancellation, deferred close with worker join, CRT-safe online worker creation, non-optimizable credential clearing and 640×480 initial layout.
- Enabled verified alternate certificate-chain selection after reproducing Discord’s appended cross-signed CA failure. Added a matching local regression and confirmed HTTP 200 from the public Gateway endpoint under Wine.
- Pinned the original successful compiler line and wolfSSL commit. Removed unused default wolfSSL socket/system trust helpers from the build. Newer GCC 13 runtime import incompatibility was observed and rejected.
- Debug/release/source packaging, checksums, license notices, strict XP import allowlist and linked-code SIMD scan. Added sanitizer tests, deterministic malformed-input mutations, an intentionally incompatible PE fixture and local TLS/RNG Wine tests.
- Added milestone, architecture, build, compatibility, security, API and test documentation with explicit pending device/live-Discord status.

## 0.1 — original candidate

Native Win32 offline demo and single-channel bot REST candidate, static wolfSSL TLS 1.2, independent trust bundle and ten HTTP framing tests. Original GitHub Actions run succeeded at a63d9c7; no device acceptance was recorded.
