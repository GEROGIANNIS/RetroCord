#pragma once
#include "http.hpp"
#include <stdint.h>
#include <string>
// Discord fractional seconds -> milliseconds, rounded up. Bounds keep all
// deadlines below half the 32-bit tick range, making wrap-safe subtraction
// valid.
inline bool rc_retry_ms(const std::string &value, uint32_t &result) {
  if (value.empty())
    return false;
  size_t dot = value.find('.');
  std::string seconds = value.substr(0, dot);
  size_t whole;
  if (!rc_http_uint(seconds, 604800, whole))
    return false;
  uint32_t fraction = 0;
  bool round = false;
  if (dot != std::string::npos) {
    if (dot + 1 == value.size())
      return false;
    unsigned digits = 0;
    for (size_t i = dot + 1; i < value.size(); ++i) {
      char c = value[i];
      if (c < '0' || c > '9')
        return false;
      if (digits < 3) {
        fraction = fraction * 10 + c - '0';
        ++digits;
      } else if (c != '0')
        round = true;
    }
    while (digits++ < 3)
      fraction *= 10;
  }
  if (whole == 604800 && (fraction || round))
    return false;
  result = (uint32_t)whole * 1000 + fraction + (round ? 1 : 0);
  return true;
}
class RcRateLimit {
  struct Entry {
    std::string route, bucket, major;
    uint32_t until;
    bool used;
    Entry() : until(0), used(false) {}
  };
  Entry entries_[32];
  uint32_t global_until_;
  bool global_active_;
  static uint32_t left(uint32_t now, uint32_t until) {
    uint32_t diff = until - now;
    return diff < 0x80000000u ? diff : 0;
  }

public:
  RcRateLimit() : global_until_(0), global_active_(false) {}
  uint32_t wait(const std::string &route, const std::string &major,
                uint32_t now) const {
    uint32_t delay = global_active_ ? left(now, global_until_) : 0;
    for (unsigned i = 0; i < 32; ++i)
      if (entries_[i].used && entries_[i].route == route &&
          entries_[i].major == major) {
        uint32_t d = left(now, entries_[i].until);
        if (d > delay)
          delay = d;
      }
    return delay;
  }
  void update(const std::string &route, const std::string &major, int status,
              const RcHttpMeta &meta, uint32_t now) {
    uint32_t delay = 0;
    bool limited = false;
    if (status == 429) {
      if (!rc_retry_ms(meta.retry_after, delay) || !delay)
        delay = 60000;
      limited = true;
    } else if (meta.remaining == "0" && rc_retry_ms(meta.reset_after, delay))
      limited = true;
    if (!limited && meta.bucket.empty())
      return;
    if (limited && meta.global == "true") {
      uint32_t old = global_active_ ? left(now, global_until_) : 0;
      if (delay > old)
        global_until_ = now + delay;
      global_active_ = true;
      return;
    }
    unsigned slot = 32, expired = 32;
    for (unsigned i = 0; i < 32; ++i) {
      Entry &e = entries_[i];
      if (e.used && e.route == route && e.major == major) {
        slot = i;
        break;
      }
      if (slot == 32 && !e.used)
        slot = i;
      if (expired == 32 && e.used && !left(now, e.until))
        expired = i;
    }
    if (slot == 32)
      slot = expired;
    if (slot ==
        32) { // Never evict a live restriction: temporarily gate all routes.
      if (limited) {
        uint32_t old = global_active_ ? left(now, global_until_) : 0;
        if (delay > old)
          global_until_ = now + delay;
        global_active_ = true;
      }
      return;
    }
    Entry &e = entries_[slot];
    uint32_t old = (e.used && e.route == route && e.major == major)
                       ? left(now, e.until)
                       : 0;
    bool same = e.used && e.route == route && e.major == major;
    e.route = route;
    e.major = major;
    if (!same || !meta.bucket.empty())
      e.bucket = meta.bucket;
    if (old > delay)
      delay = old;
    if (!e.bucket.empty())
      for (unsigned i = 0; i < 32; ++i) {
        Entry &other = entries_[i];
        if (other.used && other.major == major && other.bucket == e.bucket &&
            left(now, other.until) > delay)
          delay = left(now, other.until);
      }
    e.until = now + delay;
    e.used = true;
    if (!meta.bucket.empty())
      for (unsigned i = 0; i < 32; ++i) {
        Entry &other = entries_[i];
        if (other.used && other.major == major && other.bucket == meta.bucket &&
            left(now, other.until) < delay)
          other.until = now + delay;
      }
  }
};
