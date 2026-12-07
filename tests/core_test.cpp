#define RC_WOLFSSL
#include "../src/browser.hpp"
#include <cassert>
#include <cstdio>
#include <cwchar>
#include <string>
static const char *response = "{}", *next_response = 0;
static int response_status = 200, calls = 0;
static std::string called_path, called_post;
extern "C" int rc_https(const char *path, const char *, const char *post,
                        char *out, int cap, char *diagnostic, int dc) {
  ++calls;
  called_path = path;
  called_post = post ? post : "";
  cp(out, response, cap);
  if (next_response) {
    response = next_response;
    next_response = 0;
  }
  cp(diagnostic, "Test transport diagnostic", dc);
  return response_status;
}
static std::string called_method;
extern "C" int rc_request(const char *method, const char *path,
                          const char *token, const char *post, char *out,
                          int cap, char *diag, int dc) {
  called_method = method;
  return rc_https(path, token, post, out, cap, diag, dc);
}
static const char *identity =
    "{\"id\":\"123456789012345678\",\"bot\":true,\"username\":\"FixtureBot\"}";
static const char *history_response =
    "[{\"id\":\"423456789012345679\",\"author\":{\"id\":\"123456789012345678\","
    "\"username\":\"FixtureBot\"},\"timestamp\":\"2026-12-07T09:00:00Z\","
    "\"content\":\"newer "
    "\\ud83d\\ude00\"},{\"id\":\"423456789012345678\",\"author\":{\"id\":"
    "\"123456789012345678\",\"username\":\"FixtureBot\"},\"timestamp\":\"2026-"
    "12-07T08:00:00Z\",\"content\":\"older\"}]";
int main() {
  const char *bot = "fixture.dummy_token_never_real";
  const char *channel_id = "223456789012345678";
  assert(!verify("bad", channel_id) && calls == 0);
  response = "{\"bot\":false,\"id\":\"123456789012345678\"}";
  assert(!verify(bot, channel_id));
  response = "{\"bot\":true,\"id\":123456789012345678}";
  assert(!verify(bot, channel_id));
  // The same reply for both identity/channel calls must not bypass channel
  // validation.
  response = identity;
  assert(!verify(bot, channel_id));
  assert(std::wcscmp(account, L"FixtureBot") == 0);
  response = identity;
  next_response = "{\"id\":\"223456789012345678\",\"guild_id\":"
                  "\"323456789012345678\",\"type\":0}";
  assert(verify(bot, channel_id));
  response = history_response;
  assert(history(bot, channel_id));
  assert(eq(oldest, "423456789012345678"));
  const W *older = std::wcsstr(result, L"older");
  const W *newer = std::wcsstr(result, L"newer");
  assert(older && newer && older < newer);
  response = "[]";
  assert(history(bot, channel_id, true));
  assert(called_path.find("&before=423456789012345678") != std::string::npos);
  assert(!oldest[0]);
  int previous = calls;
  assert(!history(bot, channel_id, true) && calls == previous);
  response = "[{\"id\":\"423456789012345678\"}]";
  assert(!history(bot, channel_id));
  response = "{}";
  assert(sendmsg(bot, channel_id, "quoted \" \\ \n"));
  assert(called_post.find("\"allowed_mentions\":{\"parse\":[]}") !=
         std::string::npos);
  assert(called_post.find("\\\"") != std::string::npos);
  assert(payload[0] == 0);
  authfailed = false;
  response_status = 401;
  assert(!discord("/api/v10/users/@me", bot, 0));
  assert(authfailed);
  response_status = 429;
  authfailed = false;
  assert(!discord("/api/v10/users/@me", bot, 0));
  assert(!authfailed && std::wcsstr(result, L"Test transport diagnostic"));
  response_status = 200;
  response = R"([{"id":"323456789012345678","name":"Server"}])";
  assert(load_guilds(bot) && guild_count == 1);
  response =
      R"([{"id":"1234","type":0,"parent_id":"1235","position":2,"name":"text"},
                  {"id":"1235","type":4,"position":1,"name":"category"}])";
  assert(load_channels(bot, guilds[0].id) && channel_count == 2);
  assert(channels[0].type == 4 && eq(channels[1].parent, channels[0].id));
  response = history_response;
  assert(load_messages(bot, channel_id) && message_count == 2);
  RcMessage newer_message = messages[1];
  insert_message(newer_message);
  assert(message_count == 2 && remove_message(newer_message.id) &&
         message_count == 1);
  response = "{}";
  assert(
      message_action(bot, channel_id, "", "POST", "reply", newer_message.id));
  assert(called_post.find(
             "\"message_reference\":{\"message_id\":\"423456789012345679\"") !=
         std::string::npos);
  assert(message_action(bot, channel_id, newer_message.id, "PATCH", "edited"));
  assert(called_method == "PATCH" &&
         called_path.find(newer_message.id) != std::string::npos);
  response_status = 204;
  assert(react_message(bot, channel_id, newer_message.id, "\xf0\x9f\x91\x8d",
                       false));
  assert(called_method == "PUT" &&
         called_path.find("%F0%9F%91%8D/@me") != std::string::npos);
  response_status = 200;
  response =
      R"({"items":[{"message":{"id":"9922","author":{"id":"111","username":"fixture"},
              "timestamp":"2026-12-07T10:00:00Z","content":"","pinned":true,
              "attachments":[{"filename":"fixture.bin","url":"https://cdn.discordapp.com/attachments/1/2/file"}]}}]})";
  assert(load_pins(bot, channel_id) && pins_page && message_count == 1);
  assert(messages[0].pinned &&
         eq(messages[0].attachment_url,
            "https://cdn.discordapp.com/attachments/1/2/file"));
  std::puts("Core: rejected accounts, channel validation, paged Unicode "
            "history, message actions, listed attachments, pins, and 401/429 "
            "handling passed");
  return 0;
}
