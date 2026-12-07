# Discord sign-in

RetroCord offers three online sign-in options.

| Mode | What to enter | What becomes available |
| --- | --- | --- |
| Direct bot | The bot token from your Discord application's Bot page | Server and channel browsing, live chat, message actions and attachments where the bot has permission |
| Discord email (browser) | The public Discord Application ID. Sign in with email on Discord's official page | Your Discord identity and server memberships |
| OAuth2 access token | A Discord OAuth2 Bearer access token with `identify`, and optionally `guilds` | Your Discord identity and the memberships granted by the token |

Discord's standard OAuth2 identity and server scopes do not provide personal DMs or let RetroCord send messages as your personal account. Bot and OAuth2 access tokens are distinct. RetroCord sends each credential only to the API paths for its own mode.

## Set up browser sign-in once

1. On a device with a modern browser, create or open your application in the [Discord Developer Portal](https://discord.com/developers/applications).
2. In the application's **OAuth2** settings, add the exact redirect URI `http://127.0.0.1:48731/oauth2/callback` and save. Configure the application as a public client if you want to use refresh tokens. Copy its **Application ID** from **General Information**.
3. In RetroCord, select **Discord email (browser)**, enter that Application ID and choose **Open Discord**. Sign in and approve access on Discord's page. If the browser runs on the same machine, it returns to RetroCord automatically.
4. If the browser on XP or Windows 7 can't open Discord, choose **Copy link** and open that link on a modern device. After authorizing, the browser may report that it could not connect to `127.0.0.1`. Copy the complete address from the browser's address bar, paste it into **Callback URL** in the waiting RetroCord window, and choose **Finish**. The address contains a short-lived sign-in code. Use it only in the RetroCord window that started the sign-in.

The Application ID is public. RetroCord never needs the application's client secret or your Discord password. It uses authorization code with S256 PKCE, verifies the callback state, holds session tokens in memory and clears them on disconnect or exit. To remove an app's grant from Discord itself, use **Authorized Apps** in your Discord settings.

[Discord OAuth2 documentation](https://docs.discord.com/developers/topics/oauth2)
