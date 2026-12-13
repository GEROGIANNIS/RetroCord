# RetroCord — native legacy Windows Discord client

RetroCord is a portable C++/Win32 client targeting Windows XP SP3 x86 and Windows 7 x86/x64 through WoW64. It uses direct Winsock 2 and statically linked wolfSSL TLS 1.2 with certificate-chain, hostname and SNI checks and an independent `trust.pem`. There is no browser engine, Python, .NET, mandatory proxy or Schannel transport.

This is a **0.4 development candidate**. XP and Windows 7 device testing remains pending. See [the compatibility evidence](docs/COMPATIBILITY.md), [MVP](MVP.md) and [roadmap](ROADMAP.md).

## Screenshots

These captures show the sign-in screen and offline demo. They were captured under Wine and do not represent XP or Windows 7 device testing.

![RetroCord sign-in screen](docs/images/retrocord-sign-in.png)

![RetroCord offline demo](docs/images/retrocord-offline-demo.png)

## Run

1. Extract `dist/RetroCord-0.4-release.zip` on the target machine. Keep `RetroCord.exe` and `trust.pem` together, and set the correct system date/time.
2. Start the application. The offline demo works without credentials or Internet access.
3. For Discord, select **Direct bot**, then **Test TLS**. Continue only after a successful verified HTTPS request. Never bypass certificate verification.
4. Invite a bot from the [Discord Developer Portal](https://discord.com/developers/applications) to a test server. Grant View Channel, Read Message History and Send Messages. Paste the bot token and connect. Select a server and a text channel, or enter a channel ID before connecting.
5. For live message content, enable the bot's **Message Content Intent** in the Developer Portal, then choose **View → Use Message Content intent** before connecting. **Latest** loads the newest 20 messages and **Older** loads an earlier page. Asterisks mark new activity in other channels.
6. Click in a message or right-click it for reply, edit, delete, copy, reactions and pin actions. **Actions → Send file** attaches the current draft as a caption. You can also drop one file and confirm the send. **Save first attachment** saves up to 8 MiB from Discord's CDN to a new file.
7. Use **View** to show the member pane and switch themes or fonts. **Ctrl+Enter** sends the draft, **F5** loads the latest messages, and **Ctrl+B** shows or hides navigation. Discord requires the Guild Members intent for member pages.
8. **Disconnect** clears the active credential. It becomes **Cancel** while a REST request or file transfer runs. The Windows DNS resolver can finish after cancellation is requested.

For personal sign-in, use **Discord email (browser)** or **OAuth2 access token**. The browser flow signs you in on Discord’s page and works with a modern browser on a second device. Personal sign-in displays your account and its server memberships. In-app chat uses the bot mode described above. [Sign-in setup](docs/LOGIN.md)

Resize the window by dragging its border or use **Maximize**. At narrow widths, servers and channels stack. The optional members pane returns when the window is wide enough.

## Diagnostic log

Choose **Help → Open diagnostic log** to open the current log in Notepad. Look for `RetroCord\RetroCord.log` inside your Windows Local AppData folder if RetroCord exits before you can open the menu. On Windows 7 and later this is usually `%LOCALAPPDATA%\RetroCord\RetroCord.log`. On XP it is usually `%USERPROFILE%\Local Settings\Application Data\RetroCord\RetroCord.log`.

The log records UTC timestamps, app actions, sign-in stages, DNS and TLS results, HTTP status codes, Gateway activity, and file transfer progress. After a failed login, check the `[Auth]`, `[REST]`, `[Transport]`, and `[Gateway]` entries around the attempt. The app keeps one previous log named `RetroCord.previous.log` and rotates the current log at 1 MiB. Credentials, OAuth callback URLs and codes, account and server details, message text, and attachment names and contents are excluded.

## Build and verification

Use Ubuntu 22.04 and the pinned MinGW **10.3.0 Win32-thread** packages in [ci/toolchain.env](ci/toolchain.env). Newer MinGW runtimes may introduce unsupported imports even with `_WIN32_WINNT=0x0501`. See [BUILDING](docs/BUILDING.md) for exact commands.

```sh
bash ci/test.sh       # ASan/UBSan HTTP, JSON, rate-limit and mutation tests
bash ci/build.sh      # pinned static wolfSSL, debug/release, PE audit, source ZIP
bash ci/test-pe.sh    # verify the gate rejects a Vista-only import
bash ci/test-tls.sh   # local TLS/RNG tests under Wine; requires Node and OpenSSL
```

The existing [successful GitHub Actions run](https://github.com/GEROGIANNIS/RetroCord/actions/runs/47786579314) built the original candidate. The [candidate workflow](https://github.com/GEROGIANNIS/RetroCord/actions/workflows/build.yml) publishes artifacts after the build, archive checks, and fixture tests pass. Local outputs include release/debug ZIPs, companion source ZIP, SHA-256 checksums, license notices, build provenance and PE/CPU reports. No remote release is published automatically.

## Current limits

The client keeps one bot session and displays one bounded page at a time. Voice and forum channels appear in the sidebar. Text and announcement channels and active threads support chat. Embed details and attachments appear as text. Image previews, media decoding, voice, authorized personal features and video are tracked in [ROADMAP.md](ROADMAP.md).

The REST client uses fresh verified TLS connections and enforces Discord's route and global cooldowns. The separate Gateway connection handles live events and resume. If you are reading older messages or selecting text, **Latest** lets you catch up without the live view interrupting your selection. See [NETWORKING](docs/NETWORKING.md) and [API_LIMITATIONS](docs/API_LIMITATIONS.md).

## Licensing and architecture

Application: GPL-3.0-or-later; see [LICENSE](LICENSE) and [COPYING](COPYING). wolfSSL 5.9.4 is pinned by commit and distributed under its accompanying GPL terms. Linked GCC runtime uses the GCC Runtime Library Exception. CA data carries Mozilla licensing notices. Keep the companion source archive available alongside the binary archives when redistributing. See [ARCHITECTURE](docs/ARCHITECTURE.md) and [SECURITY](SECURITY.md).

[ReviveCE](https://github.com/GEROGIANNIS/ReviveCE) remains the architectural reference: small native controls, worker-only network operations, verified wolfSSL connections, bounded data and separate build/device-test evidence. Its mail protocols are not copied. wolfSSL alternate-chain validation is enabled after reproducing Discord’s appended cross-signed CA issue; peer-chain and hostname verification remain required.

[Reference clients and feature comparison](docs/REFERENCES.md) records the source review and links the three ignored clones to their upstream revisions.
