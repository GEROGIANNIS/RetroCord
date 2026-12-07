# Authorized API scope

RetroCord currently accepts only official bot tokens and verifies the returned account is a bot. Messages are sent as that bot in a server text/announcement channel or thread where it has permission. It does not collect passwords, use personal session tokens, extract browser storage, or impersonate the user's personal account. Permission failures are reported from the API; the client does not yet calculate channel permission overwrites locally. Message content visibility can depend on the application's privileged intent configuration/approval.

OAuth2 is not implemented in the current client. An eventual native public-client flow should use the documented authorization-code/PKCE method, user consent, state verification and appropriate token refresh/revocation. Never embed a confidential client secret in a portable executable. Ordinary identify/guilds scopes are not blanket permission to read/send personal messages or manage friends. Restricted scopes and Social SDK capabilities need separate eligibility/approval and legacy-platform feasibility review. Unsupported features must remain labeled unavailable rather than falling back to user-account automation.

The bot UI provides server and channel lists, active threads, message actions and paged member lists. Server-side roles and permission checks still govern each operation. Role display and permitted bot DM workflows are future work. Friend relationships, full personal inbox access and privacy/block controls are not claimed. A bot token is not an OAuth user token; saved profiles and authorization kinds must be explicit if implemented.

Voice is not implemented. Current Discord voice documentation describes Voice Gateway v8, UDP transport, modern AEAD encryption and DAVE negotiation/end-to-end encryption where applicable. A legacy implementation must follow the currently accepted protocol and audit crypto/Opus dependencies for XP/compiler/CPU support. No old XSalsa-only implementation is offered as a fallback. Screen/video sharing remains optional and follows working text and voice.

References, reviewed 2026-12-07:

- [Discord OAuth2 flows/scopes and public-client PKCE](https://docs.discord.com/developers/topics/oauth2)
- [Discord rate limits](https://docs.discord.com/developers/topics/rate-limits)
- [User resource and bot distinction](https://docs.discord.com/developers/resources/user)
- [Discord Gateway](https://docs.discord.com/developers/events/gateway)
- [Current voice protocol and DAVE](https://docs.discord.com/developers/topics/voice-connections)
