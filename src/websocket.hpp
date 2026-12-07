#pragma once
#include "http.hpp"
#include <stdint.h>
// RFC 6455, no negotiated extensions. Server masking, RSV bits, noncanonical
// lengths, invalid UTF-8 and unbounded fragments are rejected before dispatch.
inline std::string rc_ws_base64(const unsigned char *data, size_t size) {
  static const char alphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string encoded;
  encoded.reserve(((size + 2) / 3) * 4);
  for (size_t i = 0; i < size; i += 3) {
    unsigned value = data[i] << 16;
    if (i + 1 < size)
      value |= data[i + 1] << 8;
    if (i + 2 < size)
      value |= data[i + 2];
    encoded += alphabet[value >> 18];
    encoded += alphabet[(value >> 12) & 63];
    encoded += i + 1 < size ? alphabet[(value >> 6) & 63] : '=';
    encoded += i + 2 < size ? alphabet[value & 63] : '=';
  }
  return encoded;
}
inline bool rc_ws_utf8(const std::string &s) {
  for (size_t i = 0; i < s.size();) {
    unsigned char a = s[i++];
    if (a < 0x80)
      continue;
    int n;
    uint32_t value, min;
    if (a >= 0xc2 && a <= 0xdf) {
      n = 1;
      value = a & 31;
      min = 0x80;
    } else if (a >= 0xe0 && a <= 0xef) {
      n = 2;
      value = a & 15;
      min = 0x800;
    } else if (a >= 0xf0 && a <= 0xf4) {
      n = 3;
      value = a & 7;
      min = 0x10000;
    } else
      return false;
    if (s.size() - i < (size_t)n)
      return false;
    while (n--) {
      unsigned char b = s[i++];
      if ((b & 0xc0) != 0x80)
        return false;
      value = (value << 6) | (b & 63);
    }
    if (value < min || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
      return false;
  }
  return true;
}
inline bool rc_ws_close_code(unsigned code) {
  return (code >= 1000 && code <= 1014 && code != 1004 && code != 1005 &&
          code != 1006) ||
         (code >= 3000 && code <= 4999);
}
inline bool rc_ws_connection_token(std::string value) {
  value = rc_http_lower(value);
  size_t start = 0;
  while (start < value.size()) {
    size_t end = value.find(',', start);
    if (end == std::string::npos)
      end = value.size();
    size_t a = start, b = end;
    while (a < b && (value[a] == ' ' || value[a] == '\t'))
      ++a;
    while (b > a && (value[b - 1] == ' ' || value[b - 1] == '\t'))
      --b;
    if (value.substr(a, b - a) == "upgrade")
      return true;
    start = end + 1;
  }
  return false;
}
inline int rc_ws_upgrade(const std::string &wire, const std::string &accept,
                         size_t &consumed) {
  size_t end = wire.find("\r\n\r\n");
  if (end == std::string::npos)
    return wire.size() > 16384 ? -1 : 0;
  if (end > 16384 || wire.compare(0, 13, "HTTP/1.1 101 ") != 0)
    return -1;
  size_t p = wire.find("\r\n");
  if (p == std::string::npos || p > end)
    return -1;
  p += 2;
  bool upgrade = false, connection = false, key = false;
  while (p < end) {
    size_t e = wire.find("\r\n", p);
    std::string name, value;
    if (e == std::string::npos || e > end ||
        !rc_http_field(wire, p, e, name, value))
      return -1;
    if (name == "upgrade") {
      if (upgrade || rc_http_lower(value) != "websocket")
        return -1;
      upgrade = true;
    }
    if (name == "connection") {
      if (connection || !rc_ws_connection_token(value))
        return -1;
      connection = true;
    }
    if (name == "sec-websocket-accept") {
      if (key || value != accept)
        return -1;
      key = true;
    }
    if (name == "sec-websocket-extensions" ||
        name == "sec-websocket-protocol" || name == "transfer-encoding" ||
        name == "content-length")
      return -1;
    p = e + 2;
  }
  consumed = end + 4;
  return upgrade && connection && key ? 1 : -1;
}
inline std::string rc_ws_frame(unsigned op, const std::string &body,
                               const unsigned char mask[4]) {
  if (body.size() > 262144 || (op >= 8 && body.size() > 125))
    return std::string();
  std::string frame;
  frame.reserve(body.size() + 14);
  frame += (char)(0x80 | op);
  if (body.size() < 126)
    frame += (char)(0x80 | body.size());
  else if (body.size() <= 65535) {
    frame += (char)0xfe;
    frame += (char)(body.size() >> 8);
    frame += (char)body.size();
  } else {
    frame += (char)0xff;
    for (int i = 7; i >= 0; --i)
      frame += (char)((uint64_t)body.size() >> (8 * i));
  }
  frame.append((const char *)mask, 4);
  for (size_t i = 0; i < body.size(); ++i)
    frame += (char)((unsigned char)body[i] ^ mask[i % 4]);
  return frame;
}
class RcWebSocket {
  std::string wire_, fragments_;
  unsigned fragmented_;

public:
  RcWebSocket() : fragmented_(0) {}
  bool feed(const char *p, size_t n) {
    if (n > 270400 || wire_.size() + n > 270400)
      return false;
    wire_.append(p, n);
    return true;
  }
  int next(std::string &body, unsigned &op) {
    for (;;) {
      if (wire_.size() < 2)
        return 0;
      unsigned a = (unsigned char)wire_[0], b = (unsigned char)wire_[1];
      op = a & 15;
      bool fin = (a & 128) != 0;
      if ((a & 112) || (b & 128) ||
          !(op == 0 || op == 1 || op == 2 || op == 8 || op == 9 || op == 10))
        return -1;
      size_t header = 2;
      uint64_t n = b & 127;
      if (n == 126) {
        if (wire_.size() < 4)
          return 0;
        n = ((unsigned char)wire_[2] << 8) | (unsigned char)wire_[3];
        header = 4;
        if (n < 126)
          return -1;
      } else if (n == 127) {
        if (wire_.size() < 10)
          return 0;
        n = 0;
        for (int i = 2; i < 10; ++i)
          n = (n << 8) | (unsigned char)wire_[i];
        header = 10;
        if (n <= 65535)
          return -1;
      }
      if (n > 262144 || (op >= 8 && (!fin || n > 125)))
        return -1;
      if (op < 8 && ((op == 0 && !fragmented_) || (op != 0 && fragmented_)))
        return -1;
      if (wire_.size() - header < n)
        return 0;
      body.assign(wire_, header, (size_t)n);
      wire_.erase(0, header + (size_t)n);
      if (op >= 8) {
        if (op == 8) {
          if (body.size() == 1)
            return -1;
          if (body.size() >= 2) {
            unsigned code =
                ((unsigned char)body[0] << 8) | (unsigned char)body[1];
            if (!rc_ws_close_code(code) || !rc_ws_utf8(body.substr(2)))
              return -1;
          }
        }
        return 1;
      }
      if (op == 0) {
        if (fragments_.size() + body.size() > 262144)
          return -1;
        fragments_ += body;
        if (!fin)
          continue;
        op = fragmented_;
        body.swap(fragments_);
        fragments_.clear();
        fragmented_ = 0;
      } else if (!fin) {
        fragmented_ = op;
        fragments_ = body;
        continue;
      }
      if (op == 1 && !rc_ws_utf8(body))
        return -1;
      return 1;
    }
  }
};
