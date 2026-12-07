# Authorized API scope

RetroCord sends messages as an official Discord bot in channels and threads where it has permission. Discord handles permission checks and controls message content visibility through the bot's intent settings.

Personal sign-in uses a Discord OAuth2 Bearer access token or the browser sign-in flow with authorization code and S256 PKCE. The `identify` scope authorizes account details, and `guilds` authorizes basic server membership information. Discord treats personal messages, relationships, and voice as separate capabilities with additional access requirements. See [login setup](LOGIN.md).

The bot UI provides server and channel lists, active threads, message actions and paged member lists. Server-side roles and permission checks still govern each operation. Role display and permitted bot DM workflows are future work. Friend relationships, full personal inbox access and privacy/block controls are not claimed. A bot token is not an OAuth user token; saved profiles and authorization kinds must be explicit if implemented.

Voice is not implemented. Current Discord voice documentation describes Voice Gateway v8, UDP transport, modern AEAD encryption and DAVE negotiation/end-to-end encryption where applicable. A legacy implementation must follow the currently accepted protocol and audit crypto/Opus dependencies for XP/compiler/CPU support. No old XSalsa-only implementation is offered as a fallback. Screen/video sharing remains optional and follows working text and voice.

References, reviewed 2026-12-07:

- [Discord OAuth2 flows/scopes and public-client PKCE](https://docs.discord.com/developers/topics/oauth2)
- [Discord rate limits](https://docs.discord.com/developers/topics/rate-limits)
- [User resource and bot distinction](https://docs.discord.com/developers/resources/user)
- [Discord Gateway](https://docs.discord.com/developers/events/gateway)
- [Current voice protocol and DAVE](https://docs.discord.com/developers/topics/voice-connections)
