#include "../src/json.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
static int checks = 0;
static void check(const std::string &s, bool expected) {
  RcJsonToken tokens[256];
  RcJson p(tokens, 256);
  bool ok = p.parse(s.data(), (int)s.size());
  if (ok != expected) {
    std::cerr << "JSON case failed, bytes=" << s.size() << "\n";
    std::abort();
  }
  assert(ok || p.count() == 0);
  ++checks;
}
int main() {
  const char *good[] = {"{}",
                        "[]",
                        "null",
                        "true",
                        "false",
                        "0",
                        "-0",
                        "1",
                        "-123.4e+25",
                        "[{},[],true,false,null,0]",
                        "{\"a\":{\"b\":[1,2]},\"c\":\"ok\"}",
                        "\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"",
                        "\"\\u20ac\"",
                        "\"\\ud83d\\ude00\"",
                        "\"Ελληνικά 😀\"",
                        " \r\n\t[1] \n"};
  for (auto s : good)
    check(s, true);
  const char *bad[] = {"",
                       " ",
                       "[",
                       "{",
                       "\"",
                       "[1,]",
                       "{\"a\":1,}",
                       "{a:1}",
                       "{\"a\" 1}",
                       "[1 2]",
                       "truefalse",
                       "nul",
                       "undefined",
                       "NaN",
                       "+1",
                       "01",
                       "-01",
                       "-",
                       "1.",
                       "1e",
                       "1e+",
                       ".5",
                       "1x",
                       "\"\\x\"",
                       "\"\\u00fg\"",
                       "\"\\ud800\"",
                       "\"\\udc00\"",
                       "\"\\ud800\\u0041\"",
                       "\"line\n\"",
                       "{} {}",
                       "\"\x80\"",
                       "\"\xc0\xaf\"",
                       "\"\xed\xa0\x80\"",
                       "\"\xf4\x90\x80\x80\"",
                       "\"\xf0\x9f\""};
  for (auto s : bad)
    check(s, false);
  check(std::string("[0\0]", 4), false);
  check(std::string(41, '[') + "0" + std::string(41, ']'), false);
  check(std::string(40, '[') + "0" + std::string(40, ']'), true);
  check(std::string(262145, ' '), false);
  RcJsonToken t[2];
  RcJson p(t, 2);
  assert(!p.parse("[0,1]", 5));
  assert(!p.parse(0, 0));
  assert(!p.parse("", -1));
  assert(rc_snowflake("1"));
  assert(rc_snowflake("18446744073709551615"));
  assert(!rc_snowflake("18446744073709551616"));
  assert(!rc_snowflake("999999999999999999999"));
  assert(!rc_snowflake("0"));
  assert(!rc_snowflake("01"));
  assert(!rc_snowflake("12.3"));
  const std::string emoji = "\"\\ud83d\\ude00\"";
  RcJsonToken emoji_token[1];
  RcJson emoji_parser(emoji_token, 1);
  assert(emoji_parser.parse(emoji.data(), (int)emoji.size()));
  unsigned short decoded[4];
  assert(rc_json_string16(emoji.data(), (int)emoji.size(), emoji_token[0],
                          decoded, 3));
  assert(decoded[0] == 0xd83d && decoded[1] == 0xde00 && decoded[2] == 0);
  assert(!rc_json_string16(emoji.data(), (int)emoji.size(), emoji_token[0],
                           decoded, 2) &&
         decoded[0] == 0);
  std::cout << checks
            << " JSON cases plus token-budget and snowflake checks passed\n";
}
