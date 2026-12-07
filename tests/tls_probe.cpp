#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
extern "C" int rc_tls_probe(const char *, const char *, unsigned short,
                            const char *);
extern "C" int rc_crypto_selftest();
extern "C" int rc_https(const char *, const char *, const char *, char *, int,
                        char *, int);
extern "C" int rc_file_probe(unsigned short, const char *);
extern "C" void rc_cancel();
static DWORD WINAPI cancel_later(void *) {
  Sleep(250);
  rc_cancel();
  return 0;
}
int main(int argc, char **argv) {
  if (argc == 2 && std::strcmp(argv[1], "--self-test") == 0)
    return rc_crypto_selftest();
  if (argc == 2 && std::strcmp(argv[1], "--discord") == 0) {
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data))
      return 2;
    char body[8192], diagnostic[256] = {};
    int status = rc_https("/api/v10/gateway", "", 0, body, sizeof body,
                          diagnostic, sizeof diagnostic);
    bool ok = status == 200 && std::strstr(body, "wss://") != 0;
    std::fprintf(stderr, "Public Discord Gateway endpoint: %s (HTTP %d) %s\n",
                 ok ? "PASS" : "FAIL", status, diagnostic);
    WSACleanup();
    return ok ? 0 : 1;
  }
  if (argc == 4 && std::strcmp(argv[1], "--files") == 0)
    return rc_file_probe((unsigned short)std::atoi(argv[2]), argv[3]);
  bool cancel = argc == 6 && std::strcmp(argv[1], "--cancel") == 0;
  if (argc != 5 && !cancel) {
    std::fprintf(
        stderr,
        "usage: tls-probe [--cancel] connect-host verify-host port ca-file\n");
    return 2;
  }
  int first = cancel ? 2 : 1;
  char *end = 0;
  long port = std::strtol(argv[first + 2], &end, 10);
  if (!end || *end || port < 1 || port > 65535)
    return 2;
  HANDLE thread = 0;
  DWORD begin = GetTickCount();
  if (cancel) {
    thread = CreateThread(0, 0, cancel_later, 0, 0, 0);
    if (!thread)
      return 2;
  }
  int result = rc_tls_probe(argv[first], argv[first + 1], (unsigned short)port,
                            argv[first + 3]);
  DWORD elapsed = GetTickCount() - begin;
  if (thread) {
    WaitForSingleObject(thread, 5000);
    CloseHandle(thread);
    bool ok = result == 1 && elapsed >= 200 && elapsed < 2000;
    std::fprintf(stderr, "TLS cancellation: %s (%lu ms)\n",
                 ok ? "PASS" : "FAIL", (unsigned long)elapsed);
    return ok ? 0 : 1;
  }
  return result;
}
