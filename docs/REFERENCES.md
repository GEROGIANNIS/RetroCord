# Reference clients

The clones are under `references/`, which Git and the release source archive exclude. RetroCord implements the UI and protocol independently. It uses documented bot APIs and keeps certificate and hostname verification enabled. The clones are for source review and are not build dependencies.

| Reference | Revision reviewed | Design used in RetroCord | License reviewed |
| --- | --- | --- | --- |
| [EveryDiscord](https://github.com/gaouservbf/EveryDiscord) | `7424e7c2b3f813fd6d73f25c0792981216810aca` | `Form1.frm` pairs a guild list, categorized channels, chat and members with a compact connection/status area. Its Gateway handler routes messages to the active channel. | The nested MIT notice covers named library files. It does not grant a general license for the app. |
| [Talk32](https://github.com/DoaJCBlogger/Talk32) | `bb52537d5081064156c8ce0620a42dcdefa04603` | `main.cpp` uses separate navigation and chat panes, channel types, unread state, and Gateway dispatches. RetroCord uses bounded models and native controls to keep the 640×480 layout usable. | The application license specifies GPL version 2. Source was not incorporated into the GPLv3 build. |
| [Discord Messenger](https://github.com/DiscordMessenger/dm) | `e928e6e2e4e566f93f876dad95cb747e6d741d77` | `MessageEditor.cpp`, `PinList.cpp`, `UploadDialog.cpp`, `ChannelView.cpp`, and the networking/Windows separation guided the reply/edit workflow, pin view, file dialogs and channel grouping. Pinned submodules are initialized in the reference clone. | MIT for the application. No source, images, fonts or third-party components were copied. |

| Area | RetroCord 0.4 candidate | Remaining work |
| --- | --- | --- |
| Navigation | Server and channel lists, collapsible categories, active threads, topics, unread markers, member pages, optional channel ID | Icons and avatar cache, channel search, role display, full permission computation |
| Chat | Live creation, text edits and deletes, manual history paging, reply, jump to original, copy text/link, edit/delete own, reactions, pin view/pin/unpin | Rich text and emoji artwork, message search, full reaction/attachment event rendering, persistent cache |
| Media | Plain-text embed details and attachment names, explicit send/save, file drop, progress and cancellation | Image previews, downloads of later attachments on the same message, galleries, client-side thumbnail storage |
| Native UI | Dark/light/classic, collapsible panels, adjustable font, keyboard shortcuts, context menu | Target-machine DPI and accessibility checks, icons and full visual parity |
| Accounts / voice | Bot authentication and OAuth2 personal identity/server membership, listed voice channels | Authorized personal features, voice, video and screen sharing remain on the roadmap. Personal session-token flows from reference clients are outside RetroCord's account scope. |

The reference projects use different runtimes and build configurations. RetroCord's Windows target is checked against its own executable and still requires XP and Windows 7 testing. See [VALIDATION.txt](../VALIDATION.txt).
