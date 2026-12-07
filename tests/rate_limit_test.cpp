#include "../src/rate_limit.hpp"
#include <cassert>
#include <iostream>
int main() {
  uint32_t ms = 0;
  assert(rc_retry_ms("0.0001", ms) && ms == 1);
  assert(rc_retry_ms("1.25", ms) && ms == 1250);
  assert(rc_retry_ms("1.2500", ms) && ms == 1250);
  assert(rc_retry_ms("604800", ms) && ms == 604800000);
  for (auto s : {"", "-1", "NaN", "1e2", "1.", ".5", "1.x", "604800.001",
                 "99999999999999999999"})
    assert(!rc_retry_ms(s, ms));
  RcRateLimit r;
  RcHttpMeta m;
  m.retry_after = "1.25";
  m.bucket = "shared";
  r.update("GET/messages", "123", 429, m, 100);
  assert(r.wait("GET/messages", "123", 100) == 1250);
  assert(r.wait("POST/messages", "123", 100) == 0);
  assert(r.wait("GET/messages", "456", 100) == 0);
  assert(r.wait("GET/messages", "123", 1350) == 0);
  m.global = "true";
  r.update("GET/messages", "123", 429, m, 100);
  assert(r.wait("other", "456", 200) == 1150);
  RcRateLimit wrap;
  wrap.update("GET/messages", "123", 429, m, 0xffffff00u);
  assert(wrap.wait("other", "456", 0x100u) == 738);
  assert(wrap.wait("other", "456", 0x1000u) == 0);
  RcRateLimit missing;
  m = RcHttpMeta();
  missing.update("a", "b", 429, m, 100);
  assert(missing.wait("a", "b", 100) == 60000);
  RcRateLimit bucket;
  m.remaining = "0";
  m.reset_after = "1";
  m.bucket = "shared";
  bucket.update("one", "1", 200, m, 100);
  m.reset_after = "2";
  bucket.update("two", "1", 200, m, 200);
  assert(bucket.wait("one", "1", 200) == 2000);
  RcRateLimit learned;
  m.remaining = "1";
  m.bucket = "shared";
  learned.update("one", "1", 200, m, 100);
  m.retry_after = "2";
  learned.update("two", "1", 429, m, 200);
  assert(learned.wait("one", "1", 200) == 2000);
  m.retry_after = "";
  RcRateLimit full;
  for (unsigned i = 0; i < 33; ++i)
    full.update(std::to_string(i), "1", 429, m, 100);
  assert(full.wait("new", "2", 100) == 60000);
  std::cout << "Rate-limit decimals, route isolation, shared buckets, global "
               "limits, tick wrap and saturation passed\n";
}
