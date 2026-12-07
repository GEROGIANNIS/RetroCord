# Architecture

The production client in `src/client.cpp` uses standard Unicode Win32 controls for the server, channel, chat, member, and compose panes. Each REST operation uses a worker with a retained handle. The UI joins it before reading parser results or starting another operation. The freestanding offline preview lives in `src/preview.cpp`.

`src/core.hpp` validates bot identity and channel metadata, builds paths, and owns the bounded REST JSON parser and common string helpers. `src/browser.hpp` exposes page models for servers, channels, messages and members. It renders a bounded history for the native edit control and retains snowflake IDs and offsets for selection and message actions. The display caps a message body at 2,399 UTF-16 units with an explicit truncation label, and the message model retains up to 4,001 UTF-16 units. Message IDs remain checked decimal strings.

`src/gateway.hpp` owns the independent, long-lived WebSocket worker. Its tokenizer and session state stay on that thread. It sends bounded dispatch copies to the UI through a 16-entry queue with coalesced window messages. The UI defers them while REST owns the shared message model. Newly arriving events update the active page or mark other channels unread. Queue overflow and activity while reading a past page prompt a manual Latest refresh.

`src/tls.cpp` shares a single wolfSSL initialization across the process and gives each connection its own socket, context and session. REST and Gateway use independent cancellation flags. Nonblocking I/O uses select and deadlines. The Windows DNS resolver runs on the workers and supplies its own timeout. Closing signals both workers and waits for cleanup.

`src/http.hpp` parses bounded HTTP/1.1 framing, and `src/websocket.hpp` parses the upgrade and subsequent frames. REST rate state lives on the REST worker and maps up to 32 route/bucket cooldowns plus a global deadline. The JSON tokenizer in `src/json.hpp` enforces size, token, depth, UTF-8 and surrogate bounds. `src/files.hpp` handles UI-selected file paths and bounded attachment buffers. Downloads use a separate verified CDN request with no bot authorization header.

The production binary uses XP SDK declarations from `src/win.hpp` and the checked PE import list. The minimal preview path keeps its small Win32 declaration set for a freestanding build.

`src/oauth_protocol.hpp` checks the browser callback and encodes form data. `src/oauth_loopback.hpp` listens on the loopback interface during sign-in, with a manual callback available for a browser on a different device. `src/oauth.hpp` validates the user authorization, scopes and expiry on the REST worker and keeps tokens in memory. Bearer requests are limited to identity and server memberships.
