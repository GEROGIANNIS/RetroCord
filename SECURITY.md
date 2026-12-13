# Security

Use official bot tokens or Discord OAuth2 access tokens. Enter passwords only on Discord’s sign-in page. RetroCord verifies the OAuth callback state, uses S256 PKCE, and opens its callback listener only on the local loopback interface during sign-in. Keep token privileges limited to the channels needed. No credentials are persisted; owned active buffers are cleared on logout, rejected authentication, and shutdown. Memory copies held by Windows controls, CRT allocators or TLS internals cannot be guaranteed erased. The local diagnostic log records fixed stage names, status codes, and activity metadata. It excludes credentials, callback URLs, authorization headers, message text, and API response bodies.

Production REST, Gateway and attachment requests use verified TLS 1.2 to their respective Discord hosts. OAuth2 code and verifier requests go to Discord’s token endpoint. The app supplies Bearer authorization only to the scoped identity and guild membership endpoints. wolfSSL alternate-chain selection permits a valid path to a bundled root when servers append an unnecessary cross-signed CA; it does not waive leaf-chain or hostname verification. The independent trust.pem is loaded explicitly; system trust and Schannel are not used. Redirects fail; authorization cannot be forwarded to another origin. There is no plaintext or verification-disabled fallback. Missing roots, unrelated roots, hostname mismatch and invalid certificate dates must fail. No revocation/OCSP checking is implemented. Keep the device clock and trust bundle correct.

Untrusted input has 16 KiB HTTP header/trailer bounds, 128-byte chunk-line bounds, a 512 KiB wire limit, a 256 KiB decoded body limit, 40 JSON nesting levels and 16,000 tokens. The UI holds a bounded 20-message page and visibly labels long message text truncated after 2,399 UTF-16 units; UTF-16 surrogate pairs are never split. Native image/media decoding is not implemented. Allocation failure in C++/wolfSSL remains an area for further resilience testing; this build does not claim complete OOM recovery or memory-leak freedom.

Windows XP and Windows 7 are outside normal vendor security support. Application TLS verification cannot repair OS compromise. This does not change the project's compatibility target or introduce a mandatory bridge.

## Reporting

Do not put credentials or sensitive message contents in public issues. Report a suspected vulnerability through the repository's private vulnerability-reporting facility if enabled, or contact the maintainer to arrange a private channel. No security mailbox or response SLA has been established.

## Dependency review

wolfSSL 5.9.4: commit 3c5eead44904df64e6a5a1f4ebdce377d35a849a, GPL distribution. GCC 10.3.0 and MinGW headers 8.0.0: see ci/toolchain.env and bundled GCC Runtime Exception. Source/archive checksums accompany builds. The upstream wolfSSL advisory page was reviewed on 2026-12-07; its listed fixes through 5.9.4 do not replace continuing dependency monitoring. Check upstream wolfSSL advisories and compiler/runtime changes before updating; repeat PE, TLS, RNG and malformed-input tests. Pinning is provenance, not a claim that a dependency has no vulnerabilities.
