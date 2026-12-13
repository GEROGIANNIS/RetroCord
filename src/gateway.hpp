#pragma once
#include "diagnostics.hpp"
#include "win.hpp"
#include "json.hpp"
#include "websocket.hpp"
#include <process.h>
#include <deque>
#include <string>
#include <cstring>
#include <cstdio>
extern "C" void *rc_ws_open(const char *, char *, int);
extern "C" int rc_ws_read(void *, char *, int);
extern "C" int rc_ws_send(void *, unsigned, const char *, int);
extern "C" void rc_ws_close(void *);
extern "C" int rc_ws_random(void *, unsigned *);
extern "C" void rc_ws_cancel();
extern "C" void rc_ws_reset();
struct RcGatewayEvent {
  std::string type, data;
};
// One owner thread handles TLS, frames, heartbeat and session state. The UI
// receives only bounded copied dispatches; no parser state or HWND is shared.
class RcGateway {
  CRITICAL_SECTION lock_;
  HANDLE thread_;
  HWND window_;
  UINT notification_;
  volatile LONG stop_, alive_;
  char credential_[256];
  bool content_;
  std::deque<RcGatewayEvent> events_;
  std::string status_;
  bool lost_, notified_;
  void signal_locked() {
    if (!notified_)
      notified_ = PostMessageW(window_, notification_, 0, 0) != FALSE;
  }
  static unsigned __stdcall entry(void *p) { return ((RcGateway *)p)->run(); }
  bool stopping() { return InterlockedCompareExchange(&stop_, 0, 0) != 0; }
  void status(const char *text) {
    rc_log("Gateway", "%s", text);
    EnterCriticalSection(&lock_);
    status_ = text;
    signal_locked();
    LeaveCriticalSection(&lock_);
  }
  bool delay(DWORD ms) {
    DWORD start = GetTickCount();
    while (!stopping() && GetTickCount() - start < ms)
      Sleep(50);
    return !stopping();
  }
  bool backoff(unsigned failures) {
    DWORD ms = 1000u << (failures > 5 ? 5 : failures - 1);
    rc_log("Gateway", "Retry attempt %u in %lu ms", failures, ms);
    return delay(ms);
  }
  static int field(const std::string &s, RcJsonToken *t, int count, int root,
                   const char *name) {
    if (root < 0 || root >= count || t[root].type != '{')
      return -1;
    for (int i = root + 1; i < t[root].end;) {
      int v = i + 1;
      if (v >= count)
        return -1;
      if (t[i].b - t[i].a == (int)strlen(name) + 2 &&
          s.compare(t[i].a + 1, strlen(name), name) == 0)
        return v;
      i = t[v].end;
    }
    return -1;
  }
  static std::string ascii(const std::string &s, RcJsonToken *t, int index,
                           size_t max) {
    if (index < 0 || t[index].type != '"' || t[index].b - t[index].a < 2)
      return "";
    std::string value = s.substr(t[index].a + 1, t[index].b - t[index].a - 2);
    if (value.size() > max)
      return "";
    for (size_t i = 0; i < value.size(); ++i)
      if (!((value[i] >= 'a' && value[i] <= 'z') ||
            (value[i] >= 'A' && value[i] <= 'Z') ||
            (value[i] >= '0' && value[i] <= '9') || value[i] == '_' ||
            value[i] == '-' || value[i] == '.'))
        return "";
    return value;
  }
  static bool integer(const std::string &s, RcJsonToken *t, int index,
                      uint64_t &value) {
    if (index < 0 || t[index].type < '0' || t[index].type > '9')
      return false;
    value = 0;
    for (int i = t[index].a; i < t[index].b; ++i) {
      unsigned d = (unsigned char)s[i] - '0';
      if (d > 9 || value > (UINT64_MAX - d) / 10)
        return false;
      value = value * 10 + d;
    }
    return true;
  }
  static bool send(void *socket, const std::string &text) {
    return rc_ws_send(socket, 1, text.data(), (int)text.size()) != 0;
  }
  static std::string sequence_json(const std::string &seq) {
    return "{\"op\":1,\"d\":" + (seq.empty() ? "null" : seq) + "}";
  }
  void queue(const std::string &type, const std::string &data) {
    EnterCriticalSection(&lock_);
    bool dropped = events_.size() == 16 || data.size() > 65536;
    bool overflow = dropped && !lost_;
    if (dropped)
      lost_ = true;
    else
      events_.push_back(RcGatewayEvent{type, data});
    signal_locked();
    LeaveCriticalSection(&lock_);
    if (overflow)
      rc_log("Gateway", "Dispatch queue limit reached. History may need a refresh");
    if (!dropped)
      rc_log("Gateway", "Dispatch %s", type.c_str());
  }
  unsigned run() {
    rc_log("Gateway", "Worker started with Message Content intent %s",
           content_ ? "enabled" : "disabled");
    std::string session, seq, resume_host = "gateway.discord.gg";
    RcJsonToken *tokens = new RcJsonToken[16000];
    unsigned failures = 0;
    DWORD last_identify = 0;
    bool identified_before = false;
    while (!stopping() && failures < 10) {
      status(session.empty() ? "Gateway connecting..." : "Gateway resuming...");
      char diagnostic[256] = {};
      void *socket = rc_ws_open(resume_host.c_str(), diagnostic, 256);
      if (!socket) {
        status("Gateway verified connection failed; retrying.");
        ++failures;
        if (!backoff(failures))
          break;
        continue;
      }
      RcWebSocket ws;
      bool reconnect = true, fatal = false, hello = false, acked = true,
           ready = false;
      DWORD interval = 0, next_heartbeat = 0, opened = GetTickCount();
      while (!stopping() && reconnect && !fatal) {
        DWORD now = GetTickCount();
        if (!hello && now - opened > 30000) {
          status("Gateway Hello timeout.");
          break;
        }
        if (hello && (LONG)(now - next_heartbeat) >= 0) {
          if (!acked) {
            status("Gateway heartbeat ACK missing; reconnecting.");
            break;
          }
          if (!send(socket, sequence_json(seq)))
            break;
          rc_log("Gateway", "Heartbeat sent");
          acked = false;
          next_heartbeat = GetTickCount() + interval;
        }
        char bytes[8192];
        int count = rc_ws_read(socket, bytes, sizeof bytes);
        if (count < 0)
          break;
        if (count && !ws.feed(bytes, count)) {
          status("Gateway frame buffer limit; stopped.");
          fatal = true;
          break;
        }
        for (;;) {
          std::string body;
          unsigned frame = 0;
          int decoded = ws.next(body, frame);
          if (!decoded)
            break;
          if (decoded < 0) {
            status("Malformed or oversized WebSocket frame; stopped.");
            fatal = true;
            break;
          }
          if (frame == 9) {
            if (!rc_ws_send(socket, 10, body.data(), (int)body.size()))
              reconnect = false;
            continue;
          }
          if (frame == 10)
            continue;
          if (frame == 8) {
            rc_ws_send(socket, 8, body.data(), (int)body.size());
            unsigned code = body.size() < 2 ? 1000
                                            : ((unsigned char)body[0] << 8) |
                                                  (unsigned char)body[1];
            rc_log("Gateway", "Received WebSocket close code %u", code);
            if (code == 4004 || code == 4010 || code == 4011 || code == 4012 ||
                code == 4013 || code == 4014) {
              status(code == 4014 ? "Gateway intent not enabled. Enable it in "
                                    "the Developer Portal, then reconnect."
                     : code == 4004 ? "Gateway rejected the bot token."
                                    : "Gateway configuration rejected. "
                                      "Reconnect after correcting it.");
              fatal = true;
            } else if (code == 4007 || code == 4009 || code == 1000) {
              session.clear();
              seq.clear();
              resume_host = "gateway.discord.gg";
            }
            reconnect = false;
            break;
          }
          if (frame != 1) {
            status("Unnegotiated binary Gateway data; stopped.");
            fatal = true;
            break;
          }
          RcJson parser(tokens, 16000);
          if (!parser.parse(body.data(), (int)body.size()) ||
              tokens[0].type != '{') {
            status("Malformed or oversized Gateway JSON; stopped.");
            fatal = true;
            break;
          }
          int n = parser.count();
          uint64_t opcode = 99;
          if (!integer(body, tokens, field(body, tokens, n, 0, "op"), opcode)) {
            fatal = true;
            status("Invalid Gateway opcode; stopped.");
            break;
          }
          int d = field(body, tokens, n, 0, "d"),
              s = field(body, tokens, n, 0, "s");
          uint64_t sequence = 0;
          if (s >= 0 && tokens[s].type != 'n') {
            if (!integer(body, tokens, s, sequence)) {
              fatal = true;
              status("Invalid Gateway sequence; stopped.");
              break;
            }
            seq = body.substr(tokens[s].a, tokens[s].b - tokens[s].a);
          }
          if (opcode == 10) {
            uint64_t heartbeat = 0;
            if (hello ||
                !integer(body, tokens,
                         field(body, tokens, n, d, "heartbeat_interval"),
                         heartbeat) ||
                heartbeat < 1000 || heartbeat > 300000) {
              fatal = true;
              status("Invalid Gateway Hello; stopped.");
              break;
            }
            hello = true;
            interval = (DWORD)heartbeat;
            rc_log("Gateway", "Hello received (heartbeat every %lu ms)", interval);
            // System cryptographic RNG supplies the first-heartbeat jitter.
            unsigned random = 0;
            if (!rc_ws_random(socket, &random)) {
              fatal = true;
              status("Gateway RNG failed; stopped.");
              break;
            }
            next_heartbeat = GetTickCount() + random % interval;
            if (session.empty() && identified_before &&
                GetTickCount() - last_identify < 5500 &&
                !delay(5500 - (GetTickCount() - last_identify)))
              break;
            std::string identify;
            identify.reserve(1024);
            if (session.empty()) {
              identify = "{\"op\":2,\"d\":{\"token\":\"";
              identify += credential_;
              identify += "\",\"intents\":";
              identify += content_ ? "36353" : "3585";
              identify += ",\"properties\":{\"os\":\"windows\",\"browser\":"
                          "\"RetroCord\",\"device\":\"RetroCord\"},"
                          "\"compress\":false,\"large_threshold\":50}}";
              last_identify = GetTickCount();
              identified_before = true;
            } else {
              identify = "{\"op\":6,\"d\":{\"token\":\"";
              identify += credential_;
              identify +=
                  "\",\"session_id\":\"" + session + "\",\"seq\":" + seq + "}}";
            }
            bool sent = send(socket, identify);
            SecureZeroMemory(&identify[0], identify.size());
            rc_log("Gateway", "%s %s", session.empty() ? "Identify" : "Resume",
                   sent ? "sent" : "failed");
            if (!sent) {
              reconnect = false;
              break;
            }
          } else if (opcode == 11) {
            acked = true;
            rc_log("Gateway", "Heartbeat acknowledged");
          } else if (opcode == 1) {
            if (!send(socket, sequence_json(seq))) {
              reconnect = false;
              break;
            }
            acked = false;
            rc_log("Gateway", "Heartbeat sent on server request");
          } else if (opcode == 7) {
            rc_log("Gateway", "Server requested reconnect");
            reconnect = false;
            break;
          } else if (opcode == 9) {
            rc_log("Gateway", "Server reported an invalid session");
            if (d < 0 || !(body.compare(tokens[d].a, tokens[d].b - tokens[d].a,
                                        "true") == 0)) {
              session.clear();
              seq.clear();
              resume_host = "gateway.discord.gg";
            }
            delay(1000 + GetTickCount() % 4001);
            reconnect = false;
            break;
          } else if (opcode == 0) {
            std::string event =
                ascii(body, tokens, field(body, tokens, n, 0, "t"), 64);
            if (!hello || event.empty() || d < 0) {
              fatal = true;
              status("Invalid Gateway dispatch; stopped.");
              break;
            }
            if (event == "READY") {
              session = ascii(body, tokens,
                              field(body, tokens, n, d, "session_id"), 128);
              int host = field(body, tokens, n, d, "resume_gateway_url");
              if (host >= 0 && tokens[host].type == '"') {
                std::string url = body.substr(
                    tokens[host].a + 1, tokens[host].b - tokens[host].a - 2);
                if (url.compare(0, 6, "wss://") == 0) {
                  url.erase(0, 6);
                  if (!url.empty() && url[url.size() - 1] == '/')
                    url.resize(url.size() - 1);
                  if (url.find_first_not_of(
                          "abcdefghijklmnopqrstuvwxyz0123456789-.") ==
                          std::string::npos &&
                      url.size() > 11 &&
                      url.compare(url.size() - 11, 11, ".discord.gg") == 0)
                    resume_host = url;
                }
              }
              if (session.empty() || seq.empty()) {
                fatal = true;
                status("Invalid Gateway session; stopped.");
                break;
              }
              ready = true;
              failures = 0;
              status("Gateway live");
            } else if (event == "RESUMED") {
              ready = true;
              failures = 0;
              status("Gateway resumed");
              queue("RESYNC", "{}");
            } else if (event == "MESSAGE_CREATE" || event == "MESSAGE_UPDATE" ||
                       event == "MESSAGE_DELETE" ||
                       event == "MESSAGE_DELETE_BULK" ||
                       event == "MESSAGE_REACTION_ADD" ||
                       event == "MESSAGE_REACTION_REMOVE" ||
                       event == "TYPING_START" ||
                       event == "CHANNEL_PINS_UPDATE")
              queue(event, body.substr(tokens[d].a, tokens[d].b - tokens[d].a));
          }
        }
        if (!ready && GetTickCount() - opened > 60000) {
          status("Gateway Ready timeout.");
          break;
        }
      }
      rc_ws_close(socket);
      if (fatal)
        break;
      ++failures;
      if (!stopping()) {
        status("Gateway disconnected; reconnecting.");
        if (!backoff(failures))
          break;
      }
    }
    delete[] tokens;
    SecureZeroMemory(credential_, sizeof credential_);
    if (stopping())
      status("Gateway stopped");
    else if (failures >= 10)
      status("Gateway reconnect limit reached. Reconnect manually.");
    rc_log("Gateway", "Worker exited");
    InterlockedExchange(&alive_, 0);
    PostMessageW(window_, notification_, 0, 0);
    return 0;
  }

public:
  RcGateway()
      : thread_(0), window_(0), notification_(0), stop_(0), alive_(0),
        content_(false), lost_(false), notified_(false) {
    InitializeCriticalSection(&lock_);
    credential_[0] = 0;
  }
  ~RcGateway() {
    stop();
    if (thread_) {
      WaitForSingleObject(thread_, INFINITE);
      CloseHandle(thread_);
    }
    DeleteCriticalSection(&lock_);
  }
  bool start(HWND window, UINT message, const char *token, bool content) {
    if (running())
      return false;
    if (thread_) {
      WaitForSingleObject(thread_, INFINITE);
      CloseHandle(thread_);
      thread_ = 0;
    }
    window_ = window;
    notification_ = message;
    content_ = content;
    strncpy(credential_, token, 255);
    credential_[255] = 0;
    EnterCriticalSection(&lock_);
    events_.clear();
    lost_ = false;
    notified_ = false;
    status_ = "Gateway connecting...";
    LeaveCriticalSection(&lock_);
    InterlockedExchange(&stop_, 0);
    InterlockedExchange(&alive_, 1);
    rc_ws_reset();
    thread_ = (HANDLE)_beginthreadex(0, 0, entry, this, 0, 0);
    if (!thread_) {
      rc_log("Gateway", "Could not start the Gateway worker");
      InterlockedExchange(&alive_, 0);
      SecureZeroMemory(credential_, sizeof credential_);
      return false;
    }
    return true;
  }
  void stop() {
    InterlockedExchange(&stop_, 1);
    rc_ws_cancel();
  }
  bool running() { return InterlockedCompareExchange(&alive_, 0, 0) != 0; }
  void acknowledge() {
    EnterCriticalSection(&lock_);
    notified_ = false;
    LeaveCriticalSection(&lock_);
  }
  bool pop(RcGatewayEvent &event) {
    EnterCriticalSection(&lock_);
    bool any = !events_.empty();
    if (any) {
      event = events_.front();
      events_.pop_front();
    }
    LeaveCriticalSection(&lock_);
    return any;
  }
  std::string state() {
    EnterCriticalSection(&lock_);
    std::string value = status_;
    LeaveCriticalSection(&lock_);
    return value;
  }
  bool lost() {
    EnterCriticalSection(&lock_);
    bool value = lost_;
    lost_ = false;
    LeaveCriticalSection(&lock_);
    return value;
  }
};
