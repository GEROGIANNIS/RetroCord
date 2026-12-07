#include "../src/http.hpp"
#include <cassert>
#include <iostream>
static int checks = 0;
static void check(const std::string &s, int expected,
                  const std::string &body = "") {
  char out[128];
  int r = rc_http(s, out, sizeof out);
  if (r != expected || (r > 0 && out != body)) {
    std::cerr << "HTTP case " << checks << " failed: " << r << " expected "
              << expected << "\n";
    std::abort();
  }
  ++checks;
}
int main() {
  const std::string blob("a\0b\xff", 4);
  char binary[8];
  size_t binary_size = 0;
  std::string fixed = "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\n" + blob;
  assert(rc_http(fixed, binary, sizeof binary, 0, &binary_size) == 200);
  assert(binary_size == blob.size() &&
         std::string(binary, binary_size) == blob);
  assert(rc_http(fixed, binary, 4, 0, &binary_size) == -1);
  assert(rc_http(fixed, binary, sizeof binary) == -1);
  std::string chunks =
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\n" + blob +
      "\r\n0\r\n\r\n";
  assert(rc_http(chunks, binary, sizeof binary, 0, &binary_size) == 200);
  assert(binary_size == blob.size() &&
         std::string(binary, binary_size) == blob);

  const std::string h = "HTTP/1.1 200 OK\r\n",
                    c = h + "Transfer-Encoding: chunked\r\n\r\n";
  check(h + "Content-Length: 3\r\n\r\nabc", 200, "abc");
  check(h + "Content-Length: 3\r\n\r\nab", 0);
  check(h + "Content-Length: 3\r\n\r\nabcd", -1);
  check(c + "2\r\nab\r\n1\r\nc\r\n0\r\n\r\n", 200, "abc");
  check(c + "2\r\nab\r\n0\r\n", 0);
  check(h + "Content-Encoding: gzip\r\nContent-Length: 3\r\n\r\nabc", -1);
  check(h + "Content-Length: 3\r\nTransfer-Encoding: chunked\r\n\r\n", -1);
  check(h + "Content-Length: 3\r\nContent-Length: 3\r\n\r\nabc", -1);
  for (auto n : {"99999", "184467440737095516160", "-1", "+1", "1,1", "", "1x"})
    check(h + "Content-Length: " + n + "\r\n\r\n", -1);
  check("HTTP/1.1 204 No Content\r\n\r\n", 204);
  check("HTTP/1.1 204 No Content\r\n\r\nx", -1);
  check("HTTP/1.1 304 Not Modified\r\nContent-Length: 3\r\n\r\n", 304);
  check(h + "\r\nabc", -1);
  check("HTTP/1.1 200X\r\nContent-Length: 0\r\n\r\n", -1);
  check("HTTP/1.1 099 Bad\r\n\r\n", -1);
  check(h + "Content-Length : 0\r\n\r\n", -1);
  check(h + " Content-Length: 0\r\n\r\n", -1);
  check(h + "X: a\nb\r\nContent-Length: 0\r\n\r\n", -1);
  check(h + "X: a\rb\r\nContent-Length: 0\r\n\r\n", -1);
  check(h + "content-length:\t3 \t\r\n\r\nabc", 200, "abc");
  check(h + "Content-Length: 0\r\n\r\n", 200);
  check(c + "3;name=\"value\\\"x\"\r\nabc\r\n0\r\nX-Checksum: yes\r\n\r\n", 200,
        "abc");
  for (auto chunk :
       {";x", "x", "1;", "1;x=", "1;x=\"", "fffffffffffffffff", "80", "1\n"})
    check(c + chunk + "\r\nx\r\n0\r\n\r\n", -1);
  for (auto trailer : {"Content-Length: 0", "Transfer-Encoding: chunked",
                       "Content-Encoding: gzip", "Authorization: secret",
                       "Host: other", "bad"})
    check(c + "0\r\n" + trailer + "\r\n\r\n", -1);
  check(c + "0\r\n\r\nx", -1);
  check(c + "1\r\nx!\r\n0\r\n\r\n", -1);
  check(h + "Content-Length: 3\r\n\r\n" + std::string("a\0b", 3), -1);
  check(std::string(16385, 'x'), -1);
  check(h + "X: " + std::string(16385, 'x') + "\r\n\r\n", -1);
  std::string complete = c + "1\r\na\r\n0\r\n\r\n";
  for (size_t i = 0; i < complete.size(); ++i)
    check(complete.substr(0, i), 0);
  char out[128];
  assert(rc_http(complete, out, 0) == -1);
  assert(rc_http(complete, out, (size_t)-1) == -1);
  assert(rc_http(complete, 0, 128) == -1);
  assert(rc_http(h + "Content-Length: 0\r\n\r\n", out, 1) == 200);
  RcHttpMeta m;
  assert(
      rc_http("HTTP/1.1 429 Rate Limited\r\nRetry-After: "
              "1.25\r\nX-RateLimit-Global: true\r\nContent-Length: 2\r\n\r\n{}",
              out, sizeof out, &m) == 429);
  assert(m.retry_after == "1.25" && m.global == "true");
  std::cout
      << checks
      << " HTTP cases plus output-bound and rate-limit-header checks passed\n";
}
