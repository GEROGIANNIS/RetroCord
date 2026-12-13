#pragma once
#include <cstring>
#include <string>

constexpr unsigned short RC_OAUTH_PORT = 48731;
constexpr size_t RC_OAUTH_CALLBACK_LIMIT = 2048;
constexpr size_t RC_OAUTH_SECRET_LIMIT = 512;
static const char RC_OAUTH_HOST[] = "127.0.0.1:48731";
static const char RC_OAUTH_PATH[] = "/oauth2/callback";
static const char RC_OAUTH_REDIRECT[] =
    "http://127.0.0.1:48731/oauth2/callback";

inline bool rc_url_unreserved(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
         (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
}

inline bool rc_oauth_token(const char *token) {
  if (!token || !*token)
    return false;
  size_t n = 0;
  bool padding = false;
  for (; *token; ++token) {
    if (++n > RC_OAUTH_SECRET_LIMIT)
      return false;
    unsigned char c = *token;
    if (c == '=') {
      if (n == 1)
        return false;
      padding = true;
    } else if (padding || !(rc_url_unreserved(c) || c == '+' || c == '/'))
      return false;
  }
  return true;
}

// A session cookie value is accepted on the user endpoints. Keep the same
// bounded alphabet as an OAuth2 token so it stays safe inside a request
// header, but allow padding anywhere after the first character.
inline bool rc_session_token(const char *token) {
  if (!token || !*token)
    return false;
  size_t n = 0;
  for (; *token; ++token) {
    if (++n > RC_OAUTH_SECRET_LIMIT)
      return false;
    unsigned char c = *token;
    if (c == '=') {
      if (n == 1)
        return false;
    } else if (!(rc_url_unreserved(c) || c == '+' || c == '/'))
      return false;
  }
  return true;
}

inline void rc_url_append(std::string &encoded, const char *value) {
  static const char hex[] = "0123456789ABCDEF";
  for (; *value; ++value) {
    unsigned char c = *value;
    if (rc_url_unreserved(c))
      encoded += (char)c;
    else {
      encoded += '%';
      encoded += hex[c >> 4];
      encoded += hex[c & 15];
    }
  }
}

inline std::string rc_url_encode(const char *value) {
  std::string encoded;
  encoded.reserve(strlen(value) * 3);
  rc_url_append(encoded, value);
  return encoded;
}

inline int rc_url_hex(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}

inline bool rc_url_decode(const char *first, const char *last, char *out,
                          size_t capacity) {
  size_t count = 0;
  for (; first < last; ++first) {
    unsigned char c = *first;
    if (c == '%') {
      if (last - first < 3)
        return false;
      int high = rc_url_hex(first[1]), low = rc_url_hex(first[2]);
      if (high < 0 || low < 0)
        return false;
      c = (unsigned char)((high << 4) + low);
      first += 2;
    } else if (c == '+') {
      c = ' ';
    }
    if (c < 32 || c >= 127 || count + 1 >= capacity)
      return false;
    out[count++] = (char)c;
  }
  out[count] = 0;
  return true;
}

enum RcOAuthCallback { RC_OAUTH_INVALID, RC_OAUTH_DENIED, RC_OAUTH_CODE };

inline RcOAuthCallback
rc_oauth_callback(const char *value, const char *expected,
                  char (&code)[RC_OAUTH_SECRET_LIMIT + 1]) {
  code[0] = 0;
  if (!value || !expected || !*expected)
    return RC_OAUTH_INVALID;
  size_t length = strlen(value);
  constexpr size_t prefix = sizeof RC_OAUTH_REDIRECT - 1;
  if (length <= prefix || length > RC_OAUTH_CALLBACK_LIMIT ||
      strncmp(value, RC_OAUTH_REDIRECT, prefix) || value[prefix] != '?' ||
      strchr(value, '#'))
    return RC_OAUTH_INVALID;

  bool state = false, issuer = false, denied = false;
  const char *code_first = 0, *code_last = 0;
  const char *p = value + prefix + 1;
  while (*p) {
    const char *end = strchr(p, '&');
    if (!end)
      end = value + length;
    const char *sep = (const char *)memchr(p, '=', end - p);
    char key[64], decoded[RC_OAUTH_SECRET_LIMIT + 1];
    if (!sep || sep == p || !rc_url_decode(p, sep, key, sizeof key))
      return RC_OAUTH_INVALID;
    if (!strcmp(key, "code")) {
      if (code_first)
        return RC_OAUTH_INVALID;
      code_first = sep + 1;
      code_last = end;
    } else if (!strcmp(key, "state")) {
      if (state || !rc_url_decode(sep + 1, end, decoded, sizeof decoded) ||
          strcmp(decoded, expected))
        return RC_OAUTH_INVALID;
      state = true;
    } else if (!strcmp(key, "iss")) {
      if (issuer || !rc_url_decode(sep + 1, end, decoded, sizeof decoded) ||
          strcmp(decoded, "https://discord.com"))
        return RC_OAUTH_INVALID;
      issuer = true;
    } else if (!strcmp(key, "error")) {
      if (denied || sep + 1 == end)
        return RC_OAUTH_INVALID;
      denied = true;
    }
    p = *end ? end + 1 : end;
  }
  if (!state || (denied && code_first))
    return RC_OAUTH_INVALID;
  if (denied)
    return RC_OAUTH_DENIED;
  if (!code_first || !rc_url_decode(code_first, code_last, code, sizeof code) ||
      !rc_oauth_token(code)) {
    code[0] = 0;
    return RC_OAUTH_INVALID;
  }
  return RC_OAUTH_CODE;
}
