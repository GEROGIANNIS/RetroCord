}

static bool oauth_servers(const RcOAuthSession &session) {
  if (!session.guild_scope) {
    err(L"Signed in. The guilds scope is required to list your servers.");
    return true;
  }
  if (!oauth_get("/api/v10/users/@me/guilds?limit=200", session.access))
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
