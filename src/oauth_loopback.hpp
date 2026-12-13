#pragma once
#include "diagnostics.hpp"
#include "oauth_protocol.hpp"
#include "win.hpp"
#include <cstdio>

class RcOAuthLoopback {
  SOCKET listener_ = INVALID_SOCKET, peer_ = INVALID_SOCKET;
  DWORD accepted_ = 0;
  char header_[4096];
  int used_ = 0;

  void close_peer() {
    if (peer_ != INVALID_SOCKET)
      closesocket(peer_);
    peer_ = INVALID_SOCKET;
    SecureZeroMemory(header_, sizeof header_);
    used_ = 0;
  }

  static bool nonblocking(SOCKET s) {
    u_long mode = 1;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
  }

  bool callback_url(char *url, size_t capacity) const {
    // Accept a single origin-form GET with the exact loopback Host.
    if (strncmp(header_, "GET ", 4))
      return false;
    const char *path = header_ + 4;
    const char *line = strstr(path, "\r\n");
    const char *end = strchr(path, ' ');
    if (!line || !end || end >= line || line - end != 9 ||
        (strncmp(end, " HTTP/1.1", 9) && strncmp(end, " HTTP/1.0", 9)))
      return false;
    bool host = false;
    for (const char *p = line + 2; *p && *p != '\r';) {
      const char *next = strstr(p, "\r\n");
      if (!next)
        return false;
      if (next - p >= 5 && !_strnicmp(p, "Host:", 5)) {
        if (host)
          return false;
        const char *value = p + 5;
        while (value < next && (*value == ' ' || *value == '\t'))
          ++value;
        const char *tail = next;
        while (tail > value && (tail[-1] == ' ' || tail[-1] == '\t'))
          --tail;
        if (tail - value != sizeof RC_OAUTH_HOST - 1 ||
            memcmp(value, RC_OAUTH_HOST, sizeof RC_OAUTH_HOST - 1))
          return false;
        host = true;
      }
      p = next + 2;
    }
    const char scheme[] = "http://";
    size_t prefix = sizeof scheme - 1 + sizeof RC_OAUTH_HOST - 1;
    size_t count = (size_t)(end - path);
    if (!host || prefix + count >= capacity)
      return false;
    memcpy(url, scheme, sizeof scheme - 1);
    memcpy(url + sizeof scheme - 1, RC_OAUTH_HOST, sizeof RC_OAUTH_HOST - 1);
    memcpy(url + prefix, path, count);
    url[prefix + count] = 0;
    return true;
  }

public:
  RcOAuthLoopback() = default;
  RcOAuthLoopback(const RcOAuthLoopback &) = delete;
  RcOAuthLoopback &operator=(const RcOAuthLoopback &) = delete;
  ~RcOAuthLoopback() { close(); }

  bool open() {
    close();
    listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener_ == INVALID_SOCKET) {
      rc_log("Auth", "Could not create the callback socket (Winsock %d)",
             WSAGetLastError());
      return false;
    }
    sockaddr_in local = {};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    local.sin_port = htons(RC_OAUTH_PORT);
    BOOL exclusive = TRUE;
    // Some XP configurations restrict this option. Never enable address reuse.
    setsockopt(listener_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
               (const char *)&exclusive, sizeof exclusive);
    if (!nonblocking(listener_) ||
        bind(listener_, (const sockaddr *)&local, sizeof local) ||
        listen(listener_, 2)) {
      rc_log("Auth", "Could not listen for the browser callback (Winsock %d)",
             WSAGetLastError());
      close();
      return false;
    }
    rc_log("Auth", "Listening for the browser callback on loopback port %u",
           (unsigned)RC_OAUTH_PORT);
    return true;
  }

  void close() {
    close_peer();
    if (listener_ != INVALID_SOCKET)
      closesocket(listener_);
    listener_ = INVALID_SOCKET;
  }

  RcOAuthCallback poll(const char *state,
                       char (&code)[RC_OAUTH_SECRET_LIMIT + 1]) {
    if (listener_ == INVALID_SOCKET)
      return RC_OAUTH_INVALID;
    if (peer_ == INVALID_SOCKET) {
      peer_ = accept(listener_, 0, 0);
      if (peer_ == INVALID_SOCKET)
        return RC_OAUTH_INVALID;
      accepted_ = GetTickCount();
      if (!nonblocking(peer_)) {
        rc_log("Auth", "Could not read the callback connection (Winsock %d)",
               WSAGetLastError());
        close_peer();
        return RC_OAUTH_INVALID;
      }
    }
    if (GetTickCount() - accepted_ >= 2000 ||
        used_ >= (int)sizeof header_ - 1) {
      rc_log("Auth", "Browser callback was incomplete or too large");
      close_peer();
      return RC_OAUTH_INVALID;
    }
    int read = recv(peer_, header_ + used_, sizeof header_ - 1 - used_, 0);
    if (read <= 0) {
      if (read == 0 || WSAGetLastError() != WSAEWOULDBLOCK)
        close_peer();
      return RC_OAUTH_INVALID;
    }
    if (memchr(header_ + used_, 0, read)) {
      rc_log("Auth", "Browser callback contained invalid request data");
      close_peer();
      return RC_OAUTH_INVALID;
    }
    used_ += read;
    header_[used_] = 0;
    if (!strstr(header_, "\r\n\r\n"))
      return RC_OAUTH_INVALID;

    char url[RC_OAUTH_CALLBACK_LIMIT + 1] = {};
    RcOAuthCallback result = callback_url(url, sizeof url)
                                 ? rc_oauth_callback(url, state, code)
                                 : RC_OAUTH_INVALID;
    SecureZeroMemory(url, sizeof url);
    if (result == RC_OAUTH_INVALID)
      rc_log("Auth", "Rejected callback request or mismatched OAuth state");
    const char *body = result == RC_OAUTH_CODE
                           ? "Discord returned to RetroCord. You can close "
                             "this tab and check the app."
                           : "Sign-in did not complete. Return to RetroCord.";
    char response[400];
    int length =
        snprintf(response, sizeof response,
                 "HTTP/1.1 %s\r\nContent-Type: text/plain; charset=utf-8\r\n"
                 "Cache-Control: no-store\r\nReferrer-Policy: no-referrer\r\n"
                 "Connection: close\r\nContent-Length: %u\r\n\r\n%s",
                 result == RC_OAUTH_INVALID ? "400 Bad Request" : "200 OK",
                 (unsigned)strlen(body), body);
    if (length > 0 && length < (int)sizeof response)
      send(peer_, response, length, 0);
    close_peer();
    return result;
  }
};
