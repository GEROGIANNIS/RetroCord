#include "../src/oauth_protocol.hpp"
#include <cassert>
#include <cstdio>

int main() {
  const std::string callback = std::string(RC_OAUTH_REDIRECT) + '?';
  char code[RC_OAUTH_SECRET_LIMIT + 1];
  assert(rc_oauth_callback((callback + "ignored=0&state=state&code=a%2Bb%2Fz%"
                                       "3D&iss=https%3A%2F%2Fdiscord.com")
                               .c_str(),
                           "state", code) == RC_OAUTH_CODE);
  assert(!strcmp(code, "a+b/z="));
  assert(
      rc_oauth_callback((callback + "error=access_denied&state=state").c_str(),
                        "state", code) == RC_OAUTH_DENIED);
  const char *reject[] = {"state=other&code=ok",
                          "state=state&code=ok&state=state",
                          "state=state&code=ok&%63ode=duplicate",
                          "state=state&code=ok&iss=https%3A%2F%2Fexample.com",
                          "state=state&error=access_denied&code=ok",
                          "code=ok",
                          "state=state&code=%0D%0A",
                          "state=state&code=%00abcd",
                          "state=state&code=%1",
                          "state=state&code=ok#fragment",
                          "state=state&code=exact+space"};
  for (const char *query : reject) {
    assert(rc_oauth_callback((callback + query).c_str(), "state", code) ==
           RC_OAUTH_INVALID);
    assert(!code[0]);
  }
  assert(rc_oauth_callback(
             "http://127.0.0.1:99/oauth2/callback?state=state&code=ok", "state",
             code) == RC_OAUTH_INVALID);
  assert(rc_oauth_callback(
             (callback + "state=state&code=" + std::string(2200, 'a')).c_str(),
             "state", code) == RC_OAUTH_INVALID);
  assert(rc_oauth_token("a.b+c/z=="));
  assert(!rc_oauth_token("=abc") && !rc_oauth_token("a=b") &&
         !rc_oauth_token("header\r\nvalue"));
  assert(rc_session_token("MTIxMjM0NTY3ODk4MDEyMzQ1.abcdefg_HI-") &&
         rc_session_token("ab=c=d"));
  assert(!rc_session_token("") && !rc_session_token("=") &&
         !rc_session_token("token with space") && !rc_session_token("a\rb"));
  assert(rc_url_encode("http://127.0.0.1:48731/oauth2/callback") ==
         "http%3A%2F%2F127.0.0.1%3A48731%2Foauth2%2Fcallback");
  std::puts(
      "OAuth callback origin, state, issuer, bounds and form encoding passed");
}
