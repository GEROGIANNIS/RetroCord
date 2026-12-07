#include "../src/http.hpp"
#include "../src/json.hpp"
#include <cassert>
#include <iostream>
#include <stdint.h>
static uint32_t state = 0x9e3779b9;
static uint32_t next() {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}
int main() {
  const std::string seeds[] = {
      "{\"op\":0,\"d\":{\"content\":\"text 😀\"},\"s\":2}",
      "[true,false,null,-1.2e3]",
      "HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabc",
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: "
      "chunked\r\n\r\n3;foo=bar\r\nabc\r\n0\r\n\r\n"};
  for (unsigned trial = 0; trial < 50000; ++trial) {
    std::string s = seeds[next() % 4];
    unsigned mutations = 1 + next() % 8;
    while (mutations--) {
      unsigned action = next() % 3;
      size_t p = next() % (s.size() + 1);
      if (action == 0 && p < s.size())
        s[p] = (char)next();
      else if (action == 1)
        s.insert(p, 1, (char)next());
      else if (p < s.size())
        s.erase(p, 1);
    }
    RcJsonToken tokens[256];
    RcJson parser(tokens, 256);
    if (parser.parse(s.data(), (int)s.size()))
      for (int i = 0; i < parser.count(); ++i) {
        assert(tokens[i].a >= 0 && tokens[i].b <= int(s.size()) &&
               tokens[i].a < tokens[i].b);
        assert(tokens[i].end > i && tokens[i].end <= parser.count());
        if (tokens[i].type == '"') {
          unsigned short decoded[34];
          for (unsigned j = 0; j < 34; ++j)
            decoded[j] = 0x5555;
          rc_json_string16(s.data(), (int)s.size(), tokens[i], decoded + 1, 32);
          assert(decoded[0] == 0x5555 && decoded[33] == 0x5555);
        }
      }
    char guarded[130];
    memset(guarded, 0x55, sizeof guarded);
    rc_http(s, guarded + 1, 128);
    assert(guarded[0] == 0x55 && guarded[129] == 0x55);
  }
  std::cout << "50000 deterministic malformed-input mutations passed\n";
}
