#include "../src/websocket.hpp"
#include <cassert>
#include <cstdio>

int main() {
  const std::string accept = "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=";
  const std::string response =
      "HTTP/1.1 101 Switching Protocols\r\n"
      "Upgrade: WebSocket\r\nConnection: keep-alive, Upgrade\r\n"
      "Sec-WebSocket-Accept: " +
      accept + "\r\n\r\n";
  size_t used = 0;
  assert(rc_ws_upgrade(response.substr(0, response.size() - 3), accept, used) ==
         0);
  assert(rc_ws_upgrade(response + "prefetched", accept, used) == 1);
  assert(used == response.size());
  assert(rc_ws_upgrade(response, "wrong", used) < 0);
  assert(
      rc_ws_upgrade(response.substr(0, response.size() - 2) +
                        "Sec-WebSocket-Extensions: permessage-deflate\r\n\r\n",
                    accept, used) < 0);
  assert(rc_ws_upgrade(
             "HTTP/1.1 302 Found\r\nLocation: https://example.com/\r\n\r\n",
             accept, used) < 0);
  const unsigned char mask[] = {0x37, 0xfa, 0x21, 0x3d};
  const std::string encoded("\x81\x85\x37\xfa\x21\x3d\x7f\x9f\x4d\x51\x58", 11);
  assert(rc_ws_frame(1, "Hello", mask) == encoded);

  RcWebSocket ws;
  std::string body;
  unsigned op = 0;
  // A fragmented emoji split across frame boundaries, with a ping in between.
  assert(ws.feed("\x01\x02\xf0", 3));
  assert(ws.next(body, op) == 0);
  assert(ws.feed("\x9f\x89\x01?", 4));
  assert(ws.next(body, op) == 1 && op == 9 && body == "?");
  assert(ws.feed("\x80\x02\x98\x80", 4));
  assert(ws.next(body, op) == 1 && op == 1 && body == "\xf0\x9f\x98\x80");

  const std::string invalid[] = {
      std::string("\x81\x80", 2),         // server masking
      std::string("\xc1\x00", 2),         // unnegotiated compression
      std::string("\x80\x00", 2),         // unexpected continuation
      std::string("\x09\x00", 2),         // fragmented control frame
      std::string("\x81\x7e\x00\x7d", 4), // noncanonical length
      std::string("\x81\x7f\x80\x00\x00\x00\x00\x00\x00\x00", 10),
      std::string("\x81\x02\xc0\x80", 4), // overlong UTF-8
      std::string("\x88\x02\x03\xed", 4), // reserved close code 1005
      std::string("\x88\x01\x03", 3)};
  for (const auto &frame : invalid) {
    RcWebSocket reject;
    assert(reject.feed(frame.data(), frame.size()));
    assert(reject.next(body, op) < 0);
  }
  std::string large(270401, 'x');
  assert(!ws.feed(large.data(), large.size()));
  std::puts("WebSocket upgrade, masks, fragments, controls, bounds and invalid "
            "inputs passed");
}
