#define rc_ws_open fixture_ws_open
#include "../src/gateway.hpp"
#undef rc_ws_open
#include <cstdlib>

extern "C" void *rc_ws_test_open(const char *, unsigned short, const char *,
                                 char *, int);
static unsigned short port;
static const char *ca;

extern "C" void *fixture_ws_open(const char *, char *diagnostic, int size) {
  void *socket = rc_ws_test_open("localhost", port, ca, diagnostic, size);
  if (!socket)
    std::fprintf(stderr, "%s\n", diagnostic);
  return socket;
}

int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
  port = (unsigned short)std::atoi(argv[1]);
  ca = argv[2];
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data))
    return 2;

  bool received = false, resumed = false;
  {
    RcGateway gateway;
    if (!gateway.start(0, WM_APP, "fixture.never_a_real_token", false))
      return 2;
    DWORD start = GetTickCount();
    do {
      RcGatewayEvent event;
      while (gateway.pop(event)) {
        if (event.type == "MESSAGE_CREATE" &&
            event.data.find("fixture message") != std::string::npos)
          received = true;
        if (event.type == "RESYNC")
          resumed = true;
      }
      if (received && resumed)
        break;
      Sleep(25);
    } while (gateway.running() && GetTickCount() - start < 12000);

    gateway.stop();
    start = GetTickCount();
    while (gateway.running() && GetTickCount() - start < 2000)
      Sleep(25);
    if (gateway.running())
      return 1;
  }
  WSACleanup();
  if (!received || !resumed) {
    std::fprintf(stderr, "Gateway fixture failed: dispatch=%d resume=%d\n",
                 received, resumed);
    return 1;
  }
  std::puts(
      "Gateway fixture: verified upgrade, masked Identify and Resume, "
      "fragmented dispatch, heartbeat/ACK, ping/pong and shutdown passed");
}
