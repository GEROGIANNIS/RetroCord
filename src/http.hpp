#pragma once
#include <cstddef>
#include <cstring>
#include <string>
struct RcHttpMeta {
  std::string retry_after, bucket, remaining, reset_after, global;
};
inline bool rc_http_token(unsigned char c) {
  return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
         (c >= 'a' && c <= 'z') || c == '!' || c == '#' || c == '$' ||
         c == '%' || c == '&' || c == '\'' || c == '*' || c == '+' ||
         c == '-' || c == '.' || c == '^' || c == '_' || c == '`' || c == '|' ||
         c == '~';
}
inline std::string rc_http_lower(std::string s) {
  for (size_t i = 0; i < s.size(); ++i)
    if (s[i] >= 'A' && s[i] <= 'Z')
      s[i] += 'a' - 'A';
  return s;
}
inline bool rc_http_field(const std::string &wire, size_t p, size_t e,
                          std::string &key, std::string &value) {
  size_t colon = wire.find(':', p);
  if (colon == std::string::npos || colon == p || colon >= e)
    return false;
  for (size_t i = p; i < colon; ++i)
    if (!rc_http_token((unsigned char)wire[i]))
      return false;
  for (size_t i = colon + 1; i < e; ++i) {
    unsigned char c = (unsigned char)wire[i];
    if ((c < 32 && c != '\t') || c == 127)
      return false;
  }
  key = rc_http_lower(wire.substr(p, colon - p));
  size_t a = colon + 1;
  while (a < e && (wire[a] == ' ' || wire[a] == '\t'))
    ++a;
  while (e > a && (wire[e - 1] == ' ' || wire[e - 1] == '\t'))
    --e;
  value = wire.substr(a, e - a);
  return true;
}
inline bool rc_http_uint(const std::string &s, size_t maximum, size_t &out) {
  if (s.empty())
    return false;
  out = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    unsigned char c = s[i];
    if (c < '0' || c > '9' || size_t(c - '0') > maximum ||
        out > (maximum - size_t(c - '0')) / 10)
      return false;
    out = out * 10 + c - '0';
  }
  return true;
}
inline bool rc_chunk_extensions(const std::string &line, size_t p) {
  while (p < line.size()) {
    // RFC 9112 permits optional whitespace around chunk extensions.
    while (p < line.size() && (line[p] == ' ' || line[p] == '\t'))
      ++p;
    if (p == line.size() || line[p++] != ';')
      return false;
    while (p < line.size() && (line[p] == ' ' || line[p] == '\t'))
      ++p;
    size_t start = p;
    while (p < line.size() && rc_http_token(line[p]))
      ++p;
    if (p == start)
      return false;
    while (p < line.size() && (line[p] == ' ' || line[p] == '\t'))
      ++p;
    if (p < line.size() && line[p] == '=') {
      ++p;
      while (p < line.size() && (line[p] == ' ' || line[p] == '\t'))
        ++p;
      if (p < line.size() && line[p] == '"') {
        ++p;
        bool closed = false;
        while (p < line.size()) {
          unsigned char c = line[p++];
          if (c == '"') {
            closed = true;
            break;
          }
          if (c == '\\') {
            if (p == line.size())
              return false;
            c = line[p++];
          }
          if ((c < 32 && c != '\t') || c == 127)
            return false;
        }
        if (!closed)
          return false;
      } else {
        start = p;
        while (p < line.size() && rc_http_token(line[p]))
          ++p;
        if (p == start)
          return false;
      }
    }
  }
  return true;
}
constexpr size_t RC_FILE_LIMIT = 8 * 1024 * 1024;

// Returns -1 malformed/unsupported, 0 incomplete, or status on a complete body.
// This API parses exactly one response. It never silently consumes extra bytes.
inline int rc_http(const std::string &wire, char *out, size_t cap,
                   RcHttpMeta *meta = 0, size_t *binary_size = 0) {
  if (binary_size)
    *binary_size = 0;
  if (!out || !cap || cap > (binary_size ? RC_FILE_LIMIT + 1 : 262144) ||
      wire.size() > (binary_size ? RC_FILE_LIMIT + 524288 : 524288))
    return -1;
  out[0] = 0;
  const size_t h = wire.find("\r\n\r\n");
  if (h == std::string::npos)
    return wire.size() > 16384 ? -1 : 0;
  if (h > 16384 || wire.compare(0, 9, "HTTP/1.1 ") != 0 || h < 13 ||
      wire[12] != ' ')
    return -1;
  for (size_t i = 9; i < 12; ++i)
    if (wire[i] < '0' || wire[i] > '9')
      return -1;
  int status = (wire[9] - '0') * 100 + (wire[10] - '0') * 10 + wire[11] - '0';
  if (status < 200 || status > 599)
    return -1;
  size_t first = wire.find("\r\n");
  if (first > h)
    return -1;
  for (size_t i = 13; i < first; ++i) {
    unsigned char c = wire[i];
    if ((c < 32 && c != '\t') || c == 127)
      return -1;
  }
  bool chunk = false, haslen = false, encoded = false;
  size_t length = 0, p = first + 2;
  RcHttpMeta headers;
  while (p < h) {
    size_t e = wire.find("\r\n", p);
    std::string key, v;
    if (e == std::string::npos || e > h || !rc_http_field(wire, p, e, key, v))
      return -1;
    if (key == "content-length") {
      if (haslen || !rc_http_uint(v, cap - 1, length))
        return -1;
      haslen = true;
    }
    if (key == "transfer-encoding") {
      if (chunk || rc_http_lower(v) != "chunked")
        return -1;
      chunk = true;
    }
    if (key == "content-encoding") {
      if (encoded || rc_http_lower(v) != "identity")
        return -1;
      encoded = true;
    }
    std::string *target = key == "retry-after"          ? &headers.retry_after
                          : key == "x-ratelimit-bucket" ? &headers.bucket
                          : key == "x-ratelimit-remaining" ? &headers.remaining
                          : key == "x-ratelimit-reset-after"
                              ? &headers.reset_after
                          : key == "x-ratelimit-global" ? &headers.global
                                                        : 0;
    if (target) {
      if (!target->empty() || v.empty() || v.size() > 128)
        return -1;
      *target = v;
    }
    p = e + 2;
  }
  p = h + 4;
  if (chunk && haslen)
    return -1;
  if (status == 204 || status == 304) {
    if (chunk || wire.size() != p || (status == 204 && haslen && length))
      return -1;
    if (meta)
      *meta = headers;
    return status;
  }
  if (haslen) {
    if (wire.size() - p < length)
      return 0;
    if (wire.size() - p != length ||
        (!binary_size && memchr(wire.data() + p, 0, length)))
      return -1;
    memcpy(out, wire.data() + p, length);
    out[length] = 0;
    if (binary_size)
      *binary_size = length;
    if (meta)
      *meta = headers;
    return status;
  }
  if (!chunk)
    return -1;
  size_t n = 0;
  for (;;) {
    size_t e = wire.find("\r\n", p);
    if (e == std::string::npos)
      return wire.size() - p > 128 ? -1 : 0;
    if (e == p || e - p > 128)
      return -1;
    std::string line = wire.substr(p, e - p);
    size_t i = 0, count = 0;
    for (; i < line.size(); ++i) {
      unsigned char c = line[i];
      int d = c >= '0' && c <= '9'   ? c - '0'
              : c >= 'a' && c <= 'f' ? c - 'a' + 10
              : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                     : -1;
      if (d < 0)
        break;
      if (size_t(d) > cap - 1 || count > (cap - 1 - size_t(d)) / 16)
        return -1;
      count = count * 16 + d;
    }
    if (!i || !rc_chunk_extensions(line, i))
      return -1;
    p = e + 2;
    if (!count) {
      size_t start = p;
      for (;;) {
        e = wire.find("\r\n", p);
        if (e == std::string::npos)
          return wire.size() - start > 16384 ? -1 : 0;
        if (e - start > 16384)
          return -1;
        if (e == p) {
          if (e + 2 != wire.size())
            return -1;
          out[n] = 0;
          if (binary_size)
            *binary_size = n;
          if (meta)
            *meta = headers;
          return status;
        }
        std::string key, v;
        if (!rc_http_field(wire, p, e, key, v) || key == "content-length" ||
            key == "transfer-encoding" || key == "content-encoding" ||
            key == "authorization" || key == "host")
          return -1;
        p = e + 2;
      }
    }
    if (count >= cap - n)
      return -1;
    if (wire.size() - p < count + 2)
      return 0;
    if (wire.compare(p + count, 2, "\r\n") ||
        (!binary_size && memchr(wire.data() + p, 0, count)))
      return -1;
    memcpy(out + n, wire.data() + p, count);
    n += count;
    p += count + 2;
  }
}
