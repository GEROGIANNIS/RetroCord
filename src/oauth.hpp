#pragma once
#include "browser.hpp"
#include "oauth_protocol.hpp"

extern "C" int rc_oauth_get(const char *, const char *, char *, int, char *,
                            int);
extern "C" int rc_oauth_exchange(const char *, char *, int, char *, int);
extern "C" int rc_oauth_pkce(char *, char *, char *);

struct RcOAuthSession {
  char access[RC_OAUTH_SECRET_LIMIT + 1];
  char refresh[RC_OAUTH_SECRET_LIMIT + 1];
  char app[32], user[32];
  W username[256];
  ULONGLONG expiry;
  bool guild_scope, refresh_attempted;
  void clear() { wipe(this, sizeof *this); }
};

struct RcOAuthAttempt {
  char app[32], state[44], verifier[44], code[RC_OAUTH_SECRET_LIMIT + 1];
  void clear() { wipe(this, sizeof *this); }
};

static ULONGLONG oauth_now() {
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  return ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
}

static ULONGLONG oauth_expiry(int t) {
  // Discord sends UTC ISO 8601 with optional fractional seconds.
  if (t < 0 || jt[t].type != '"')
    return 0;
  const char *p = js + jt[t].a + 1;
  int n = jt[t].b - jt[t].a - 2;
  if (n < 20 || n > 36)
    return 0;
  if (p[4] != '-' || p[7] != '-' || p[10] != 'T' || p[13] != ':' ||
      p[16] != ':')
    return 0;
  int values[6] = {};
  const int offsets[] = {0, 5, 8, 11, 14, 17};
  for (int i = 0; i < 6; ++i) {
    for (int j = 0; j < (i == 0 ? 4 : 2); ++j) {
      char c = p[offsets[i] + j];
      if (c < '0' || c > '9')
        return 0;
      values[i] = values[i] * 10 + c - '0';
    }
  }
  int suffix = 19;
  if (p[suffix] == '.') {
    ++suffix;
    int first_fraction = suffix;
    while (suffix < n && p[suffix] >= '0' && p[suffix] <= '9')
      ++suffix;
    if (suffix == first_fraction)
      return 0;
  }
  if (!((n - suffix == 1 && p[suffix] == 'Z') ||
        (n - suffix == 6 && !strncmp(p + suffix, "+00:00", 6))))
    return 0;
  SYSTEMTIME time = {};
  time.wYear = (WORD)values[0];
  time.wMonth = (WORD)values[1];
  time.wDay = (WORD)values[2];
  time.wHour = (WORD)values[3];
  time.wMinute = (WORD)values[4];
  time.wSecond = (WORD)values[5];
  FILETIME ft;
  if (!SystemTimeToFileTime(&time, &ft))
    return 0;
  return ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
}

static bool oauth_get(PC path, PC token, bool session_cookie = false) {
  char diagnostic[256] = {};
  raw[0] = 0;
  int status =
      rc_oauth_get(path, token, raw, RAW, diagnostic, sizeof diagnostic);
  if (status == 200)
    return true;
  if (status == 401) {
    authfailed = true;
    err(session_cookie
            ? L"Discord rejected the session cookie (HTTP 401). Choose "
              L"Discord email (browser) to sign in."
            : L"Discord rejected or expired this OAuth2 access token.");
  } else if (diagnostic[0]) {
    toW(diagnostic, result, 65536);
  } else {
    err(L"Discord denied the identity or server request. Check the granted "
        L"scopes.");
  }
  return false;
}

static bool oauth_authorization(RcOAuthSession &candidate, PC expected_app,
                                PC expected_user) {
  if (!oauth_get("/api/v10/oauth2/@me", candidate.access))
    return false;
  if (!jinit(raw)) {
    err(L"Invalid Discord authorization response.");
    return false;
  }
  int scopes = field(0, "scopes"), user = field(0, "user");
  bool identify = false;
  candidate.guild_scope = false;
  if (scopes >= 0 && jt[scopes].type == '[')
    for (int i = scopes + 1; i < jt[scopes].end; i = jt[i].end) {
      identify |= match(i, "identify");
      candidate.guild_scope |= match(i, "guilds");
    }
  candidate.expiry = oauth_expiry(field(0, "expires"));
  if (!identify || !jid(field(user, "id"), candidate.user) ||
      !jid(field(field(0, "application"), "id"), candidate.app) ||
      (expected_app && !eq(candidate.app, expected_app)) ||
      (expected_user && !eq(candidate.user, expected_user)) ||
      jtrue(field(user, "bot")) || candidate.expiry <= oauth_now()) {
    err(L"Expected a valid user authorization with the identify scope.");
    return false;
  }
  jstr(field(user, "global_name"), candidate.username, 256);
  if (!candidate.username[0])
    jstr(field(user, "username"), candidate.username, 256);
  if (!candidate.username[0]) {
    err(L"Discord did not return an account name.");
    return false;
  }
  return true;
}

// Discord session cookies carry no published scope or expiry, so the session
// timer uses a bounded local lifetime (24 hours in 100-nanosecond ticks) and
// asks the user to sign in again when it elapses.
static const ULONGLONG RC_SESSION_LIFETIME = 864000000000ULL;

// A session token is a Discord cookie value rather than an OAuth2 credential.
// Discord returns no scope or expiry for it, so the identity call is checked on
// the user endpoint and the account is accepted only when it is a user.
static bool oauth_session_identity(RcOAuthSession &candidate) {
  if (!oauth_get("/api/v10/users/@me", candidate.access, true))
    return false;
  if (!jinit(raw)) {
    err(L"Invalid Discord identity response.");
    return false;
  }
  char identity[32];
  if (!jid(field(0, "id"), identity) || jtrue(field(0, "bot"))) {
    err(L"Expected a Discord user account for this session token.");
    return false;
  }
  cp(candidate.user, identity, sizeof candidate.user);
  jstr(field(0, "global_name"), candidate.username, 256);
  if (!candidate.username[0])
    jstr(field(0, "username"), candidate.username, 256);
  if (!candidate.username[0]) {
    err(L"Discord did not return an account name.");
    return false;
  }
  candidate.guild_scope = true;
  candidate.expiry = oauth_now() + RC_SESSION_LIFETIME;
  return true;
}

static bool oauth_servers(const RcOAuthSession &session,
                          bool session_cookie = false) {
  if (!session.guild_scope) {
    err(L"Signed in. The guilds scope is required to list your servers.");
    return true;
  }
  if (!oauth_get("/api/v10/users/@me/guilds?limit=200", session.access,
                 session_cookie))
    return false;
  if (!parse_guilds())
    return false;
  err(L"Signed in. Select a server to see its membership details.");
  return true;
}

static bool oauth_read_secret(int token, char *out) {
  if (token < 0 || jt[token].type != '"')
    return false;
  int n = jt[token].b - jt[token].a - 2;
  if (n < 1 || n > (int)RC_OAUTH_SECRET_LIMIT)
    return false;
  memcpy(out, js + jt[token].a + 1, n);
  out[n] = 0;
  return rc_oauth_token(out);
}

static bool oauth_exchange(RcOAuthSession &candidate, PC app, PC code,
                           PC verifier, PC refresh) {
  char response[4096] = {}, diagnostic[256] = {};
  std::string form;
  form.reserve(2200);
  form = "client_id=";
  form += app;
  if (refresh) {
    form += "&grant_type=refresh_token&refresh_token=";
    rc_url_append(form, refresh);
  } else {
    form += "&grant_type=authorization_code&redirect_uri=";
    rc_url_append(form, RC_OAUTH_REDIRECT);
    form += "&code=";
    rc_url_append(form, code);
    form += "&code_verifier=";
    rc_url_append(form, verifier);
  }
  int status = rc_oauth_exchange(form.c_str(), response, sizeof response,
                                 diagnostic, sizeof diagnostic);
  wipe(&form[0], form.size());
  bool ok = false;
  if (status == 200 && jinit(response) &&
      match(field(0, "token_type"), "Bearer")) {
    ok = oauth_read_secret(field(0, "access_token"), candidate.access);
    int refresh_token = field(0, "refresh_token");
    if (refresh_token >= 0)
      ok = oauth_read_secret(refresh_token, candidate.refresh) && ok;
  }
  wipe(response, sizeof response);
  js = 0;
  jn = jsize = 0;
  if (!ok) {
    if (diagnostic[0])
      toW(diagnostic, result, 65536);
    else if (refresh)
      err(L"Could not renew Discord sign-in. Sign in again when it expires.");
    else
      err(L"Discord rejected sign-in. Check the application ID and registered "
          L"redirect URI.");
  }
  return ok;
}

static bool oauth_login(RcOAuthSession &session, RcOAuthAttempt &attempt,
                        char *pasted_token, bool from_browser) {
  RcOAuthSession candidate = {};
  bool ok;
  if (from_browser) {
    ok = oauth_exchange(candidate, attempt.app, attempt.code, attempt.verifier,
                        0) &&
         oauth_authorization(candidate, attempt.app, 0);
  } else {
    cp(candidate.access, pasted_token, sizeof candidate.access);
    ok = oauth_authorization(candidate, 0, 0);
  }
  attempt.clear();
  wipe(pasted_token, RC_OAUTH_SECRET_LIMIT + 1);
  if (ok) {
    session = candidate;
    if (!oauth_servers(session) && !authfailed)
      err(L"Signed in. Use Reload servers to retry the server list.");
    ok = !authfailed;
  }
  candidate.clear();
  if (!ok)
    session.clear();
  return ok;
}

// Session-token sign-in. The pasted cookie value is checked, verified against
// the user endpoint and then cleared from the caller's buffer.
static bool oauth_session_login(RcOAuthSession &session, char *pasted_token) {
  RcOAuthSession candidate = {};
  bool ok = rc_session_token(pasted_token);
  if (!ok)
    err(L"Enter a Discord session token (cookie value) with identify access.");
  else {
    cp(candidate.access, pasted_token, sizeof candidate.access);
    ok = oauth_session_identity(candidate);
  }
  wipe(pasted_token, RC_OAUTH_SECRET_LIMIT + 1);
  if (ok) {
    session = candidate;
    if (!oauth_servers(session, true) && !authfailed)
      err(L"Signed in. Use Reload servers to retry the server list.");
    ok = !authfailed;
  }
  candidate.clear();
  if (!ok)
    session.clear();
  return ok;
}

static bool oauth_refresh(RcOAuthSession &session) {
  RcOAuthSession candidate = {};
  session.refresh_attempted = true;
  bool ok = oauth_exchange(candidate, session.app, 0, 0, session.refresh) &&
            oauth_authorization(candidate, session.app, session.user);
  // A failure to validate the new token must not revoke the previous token.
  authfailed = false;
  if (ok) {
    if (!candidate.refresh[0])
      cp(candidate.refresh, session.refresh, sizeof candidate.refresh);
    session = candidate;
    err(L"Discord sign-in renewed.");
  }
  candidate.clear();
  return ok;
}
