#pragma once
#include "json.hpp"
#include "win.hpp"
#ifdef RC_WOLFSSL
#include "diagnostics.hpp"
#endif
static void wipe(void *p, unsigned n) {
  volatile unsigned char *b = (volatile unsigned char *)p;
  while (n--)
    *b++ = 0;
}
#ifndef RC_WOLFSSL
extern "C" void *__cdecl memset(void *p, int c, unsigned n) {
  volatile unsigned char *q = (volatile unsigned char *)p;
  while (n--)
    *q++ = (unsigned char)c;
  return p;
}
extern "C" void *__cdecl memcpy(void *p, const void *s, unsigned n) {
  unsigned char *q = (unsigned char *)p;
  const unsigned char *r = (const unsigned char *)s;
  while (n--)
    *q++ = *r++;
  return p;
}
#else
#include <string.h>
#endif
static int len(PC s) {
  int n = 0;
  while (s[n])
    n++;
  return n;
}
static int wl(PCW s) {
  int n = 0;
  while (s[n])
    n++;
  return n;
}
static bool eq(PC a, PC b) {
  while (*a && *a == *b) {
    a++;
    b++;
  }
  return *a == *b;
}
static void cp(char *d, PC s, int cap) {
  int i = 0;
  while (i + 1 < cap && s[i]) {
    d[i] = s[i];
    i++;
  }
  d[i] = 0;
}
static void cat(char *d, PC s, int cap) {
  int n = len(d);
  if (n < cap)
    cp(d + n, s, cap - n);
}
static void wc(W *d, PCW s, int cap) {
  int i = 0;
  while (i + 1 < cap && s[i]) {
    d[i] = s[i];
    i++;
  }
  d[i] = 0;
}
static void wa(W *d, PCW s, int cap) {
  int n = wl(d);
  if (n < cap)
    wc(d + n, s, cap - n);
}
static void toW(PC s, W *d, int cap) {
  if (!MultiByteToWideChar(65001, 0, s, -1, d, cap))
    d[0] = 0;
}
static void to8(PCW s, char *d, int cap) {
  if (!WideCharToMultiByte(65001, 0, s, -1, d, cap, 0, 0))
    d[0] = 0;
}
static bool idok(PC p) { return rc_snowflake(p); }
static bool secretok(PC p) {
  int n = len(p);
  if (n < 20 || n > 200)
    return false;
  while (*p) {
    char c = *p++;
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
      return false;
  }
  return true;
}
static void number(char *out, unsigned n) {
  char t[16];
  int i = 0;
  do {
    t[i++] = (char)('0' + n % 10);
    n /= 10;
  } while (n);
  int j = 0;
  while (i)
    out[j++] = t[--i];
  out[j] = 0;
}
static void jsonquote(char *out, PC in, int cap) {
  out[0] = 0;
  cat(out, "{\"content\":\"", cap);
  int n = len(out);
  for (int i = 0; in[i] && n + 8 < cap; i++) {
    unsigned char c = in[i];
    if (c == '"' || c == '\\') {
      out[n++] = '\\';
      out[n++] = c;
    } else if (c == '\n' || c == '\r' || c == '\t') {
      out[n++] = '\\';
      out[n++] = c == '\n' ? 'n' : c == '\r' ? 'r' : 't';
    } else if (c >= 32)
      out[n++] = c;
  }
  out[n] = 0;
  cat(out, "\",\"allowed_mentions\":{\"parse\":[]}}", cap);
}
// Parser state belongs to the single REST worker; UI never reads it while busy.
typedef RcJsonToken JTok;
static JTok jt[16000];
static int jn, jsize;
static PC js;
static bool jinit(PC s) {
  js = s;
  RcJson parser(jt, 16000);
  jsize = len(s);
  bool ok = parser.parse(s, jsize);
  jn = parser.count();
  return ok;
}
static bool match(int t, PC s) {
  if (t < 0 || t >= jn || jt[t].type != '"')
    return false;
  int n = len(s);
  if (jt[t].b - jt[t].a != n + 2)
    return false;
  for (int i = 0; i < n; i++)
    if (js[jt[t].a + 1 + i] != s[i])
      return false;
  return true;
}
static int field(int t, PC key) {
  if (t < 0 || t >= jn || jt[t].type != '{')
    return -1;
  for (int i = t + 1; i < jt[t].end;) {
    int v = i + 1;
    if (v >= jt[t].end)
      return -1;
    if (match(i, key))
      return v;
    i = jt[v].end;
  }
  return -1;
}
static bool jstr(int t, W *out, int cap) {
  static_assert(sizeof(W) == 2, "Win32 text requires UTF-16 wchar_t");
  if (cap < 1)
    return false;
  out[0] = 0;
  if (t < 0 || t >= jn)
    return false;
  return rc_json_string16(js, jsize, jt[t], (unsigned short *)out, cap);
}
static bool jtrue(int t) {
  return t >= 0 && t < jn && jt[t].b - jt[t].a == 4 && js[jt[t].a] == 't';
}
static bool jnum(int t, int v) {
  if (t < 0 || t >= jn)
    return false;
  int n = 0;
  for (int i = jt[t].a; i < jt[t].b; i++) {
    if (js[i] < '0' || js[i] > '9' || n > 1000)
      return false;
    n = n * 10 + js[i] - '0';
  }
  return n == v;
}
static const int RAW = 262144;
static char raw[RAW];
static char payload[50000];
static W result[65536];
static bool authfailed = false;
// Status text here is fixed by the caller. Rendered response data takes a
// different path through result and is never written to diagnostics.
static void err(PCW s) {
  wc(result, s, 65536);
#ifdef RC_WOLFSSL
  rc_log("Status", "%ls", s);
#endif
}
#ifdef RC_WOLFSSL
extern "C" void rc_cancel();
extern "C" void rc_reset_cancel();
extern "C" int rc_crypto_selftest();
extern "C" int rc_https(const char *, const char *, const char *, char *, int,
                        char *, int);
extern "C" int rc_request(const char *, const char *, const char *,
                          const char *, char *, int, char *, int);
#endif
static bool discord(PC path, PC token, PC post) {
#ifdef RC_WOLFSSL
  char diagnostic[256] = {};
  raw[0] = 0;
  int status =
      rc_https(path, token, post, raw, RAW, diagnostic, sizeof diagnostic);
  if (status < 0) {
    toW(diagnostic, result, 65536);
    return false;
  }
  if (status == 401)
    authfailed = true;
  if (status < 200 || status >= 300) {
    if (status == 429)
      toW(diagnostic[0] ? diagnostic
                        : "Discord rate limit. Wait before retrying.",
          result, 65536);
    else {
      W w[32];
      char num[16];
      number(num, status);
      toW(num, w, 32);
      err(L"Discord HTTP ");
      wa(result, w, 65536);
      wa(result, L". Check bot permissions and configuration.", 65536);
    }
    return false;
  }
  return true;
#else
  (void)path;
  (void)token;
  (void)post;
  err(L"Offline preview only. Build the wolfSSL version for direct HTTPS.");
  return false;
#endif
}
static void channelpath(char *path, PC id, PC suffix) {
  cp(path, "/api/v10/channels/", 256);
  cat(path, id, 256);
  cat(path, suffix, 256);
}
static W account[256];
static char account_id[32];
static char oldest[32];
static bool jid(int t, char *out) {
  out[0] = 0;
  if (t < 0 || t >= jn || jt[t].type != '"')
    return false;
  int n = jt[t].b - jt[t].a - 2;
  if (n < 1 || n > 20)
    return false;
  for (int i = 0; i < n; ++i)
    out[i] = js[jt[t].a + 1 + i];
  out[n] = 0;
  return idok(out);
}
static bool verify_account(PC token) {
  if (!secretok(token)) {
    err(L"Enter an official bot token.");
    return false;
  }
  if (!discord("/api/v10/users/@me", token, 0))
    return false;
  char identity[32];
  if (!jinit(raw) || !jtrue(field(0, "bot")) ||
      !jid(field(0, "id"), identity)) {
    err(L"Only official Discord bot accounts are supported.");
    return false;
  }
  jstr(field(0, "username"), account, 256);
  if (!account[0]) {
    err(L"Invalid account identity response.");
    return false;
  }
  cp(account_id, identity, 32);
  return true;
}
static bool verify_channel(PC token, PC id, char *verified_guild = 0) {
  if (!idok(id)) {
    err(L"Enter a numeric server channel ID.");
    return false;
  }
  char path[256];
  channelpath(path, id, "");
  if (!discord(path, token, 0))
    return false;
  char returned[32], guild[32];
  if (!jinit(raw) || !jid(field(0, "id"), returned) || !eq(returned, id) ||
      !jid(field(0, "guild_id"), guild) ||
      !(jnum(field(0, "type"), 0) || jnum(field(0, "type"), 5) ||
        jnum(field(0, "type"), 10) || jnum(field(0, "type"), 11) ||
        jnum(field(0, "type"), 12))) {
    err(L"Only server text channels or threads are supported.");
    return false;
  }
  if (verified_guild)
    cp(verified_guild, guild, 32);
  oldest[0] = 0;
  return true;
}
static bool verify(PC token, PC id) {
  if (!secretok(token) || !idok(id)) {
    err(L"Enter a bot token and numeric server channel ID.");
    return false;
  }
  return verify_account(token) && verify_channel(token, id);
}
static bool history(PC token, PC id, bool older = false) {
  char path[256];
  channelpath(path, id, "/messages?limit=20");
  if (older) {
    if (!oldest[0]) {
      err(L"No older page is available. Refresh to return to the newest "
          L"messages.");
      return false;
    }
    cat(path, "&before=", 256);
    cat(path, oldest, 256);
  }
  if (!discord(path, token, 0))
    return false;
  if (!jinit(raw) || jt[0].type != '[') {
    err(L"Invalid Discord response.");
    return false;
  }
  int list[20], n = 0;
  for (int i = 1; i < jt[0].end; i = jt[i].end) {
    char mid[32], authorid[32];
    int author = field(i, "author"), content = field(i, "content"),
        timestamp = field(i, "timestamp");
    if (n == 20 || !jid(field(i, "id"), mid) ||
        !jid(field(author, "id"), authorid) || content < 0 ||
        jt[content].type != '"' || timestamp < 0 || jt[timestamp].type != '"') {
      err(L"Invalid message object in history response.");
      return false;
    }
    list[n++] = i;
  }
  char cursor[32] = {};
  if (n && !jid(field(list[n - 1], "id"), cursor)) {
    err(L"Invalid message ID in history response.");
    return false;
  }
  cp(oldest, cursor, 32);
  result[0] = 0;
  while (n) {
    int t = list[--n], a = field(t, "author");
    W name[256], msg[2800], date[64];
    jstr(field(a, "global_name"), name, 256);
    if (!name[0])
      jstr(field(a, "username"), name, 256);
    if (!name[0])
      wc(name, L"Unknown", 256);
    jstr(field(t, "timestamp"), date, 64);
    if (wl(date) > 19)
      date[19] = 0;
    if (wl(date) > 10)
      date[10] = ' ';
    bool complete = jstr(field(t, "content"), msg, 2800);
    wa(result, name, 65536);
    wa(result, L"  ", 65536);
    wa(result, date, 65536);
    wa(result, L" UTC\r\n", 65536);
    wa(result, msg[0] ? msg : L"[No visible text / attachment]", 65536);
    if (!complete)
      wa(result, L" [message text truncated]", 65536);
    wa(result, L"\r\n\r\n", 65536);
  }
  if (!result[0])
    err(L"No recent messages.");
  return true;
}
static bool sendmsg(PC token, PC id, PC msg) {
  if (!msg[0] || len(msg) > 8000) {
    err(L"Message empty or too long.");
    return false;
  }
  char path[256];
  channelpath(path, id, "/messages");
  jsonquote(payload, msg, sizeof payload);
  bool sent = discord(path, token, payload);
  wipe(payload, sizeof payload);
  if (!sent) {
    wa(result, L"\r\nSend not confirmed. Check Latest before retrying.", 65536);
    return false;
  }
  err(L"Message sent as bot. Load Latest to see it.");
  return true;
}
static bool sockinit() {
#ifdef RC_WOLFSSL
  WSADATA data;
  int error = WSAStartup(MAKEWORD(2, 2), &data);
  if (error)
    rc_log("App", "Winsock startup failed (Winsock %d)", error);
  return error == 0;
#else
  static union {
    unsigned long align;
    char buf[512];
  } data;
  return WSAStartup(0x0202, data.buf) == 0;
#endif
}
