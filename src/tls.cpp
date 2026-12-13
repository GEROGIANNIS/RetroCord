#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
// wolfSSL options must precede every wolfSSL header (ABI/configuration).
#include <wolfssl/options.h>
#include <wolfssl/ssl.h>
#include <wolfssl/error-ssl.h>
#include <wolfssl/wolfcrypt/random.h>
#include <wolfssl/wolfcrypt/sha.h>
#include <wolfssl/wolfcrypt/sha256.h>
#include <wolfssl/wolfcrypt/hash.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "diagnostics.hpp"
#include "http.hpp"
#include "json.hpp"
#include "rate_limit.hpp"
#include "websocket.hpp"
#include "transfer.hpp"
#include "oauth_protocol.hpp"
static const char host[] = "discord.com";
static volatile LONG cancelled = 0;
extern "C" void rc_cancel() { InterlockedExchange(&cancelled, 1); }
extern "C" void rc_reset_cancel() { InterlockedExchange(&cancelled, 0); }
static bool is_cancelled() {
  return InterlockedCompareExchange(&cancelled, 0, 0) != 0;
}
struct Net {
  SOCKET s;
  DWORD start, timeout;
  volatile LONG *cancel;
  bool polling, socket_error;
};
static bool stopped(const Net &n) {
  return InterlockedCompareExchange(n.cancel, 0, 0) != 0;
}
// Poll select at most four times a second while blocked, so Cancel/Close can
// interrupt TCP/TLS I/O without spinning or terminating a worker thread.
static bool ready(Net &n, bool write) {
  n.socket_error = false;
  while (!stopped(n)) {
    DWORD elapsed = GetTickCount() - n.start;
    if (elapsed >= n.timeout)
      return false;
    DWORD left = n.timeout - elapsed;
    if (left > 250)
      left = 250;
    timeval t = {0, (long)(left * 1000)};
    fd_set f, errors;
    FD_ZERO(&f);
    FD_SET(n.s, &f);
    FD_ZERO(&errors);
    FD_SET(n.s, &errors);
    int result = select(0, write ? 0 : &f, write ? &f : 0, &errors, &t);
    if (result == SOCKET_ERROR || FD_ISSET(n.s, &errors)) {
      n.socket_error = true;
      return false;
    }
    if (result > 0)
      return true;
  }
  return false;
}
static int recv_cb(WOLFSSL *, char *b, int len, void *arg) {
  Net &n = *(Net *)arg;
  if (!ready(n, false))
    return n.polling && !n.socket_error && !stopped(n)
               ? WOLFSSL_CBIO_ERR_WANT_READ
               : WOLFSSL_CBIO_ERR_TIMEOUT;
  int k = recv(n.s, b, len, 0);
  if (k > 0)
    return k;
  if (!k)
    return WOLFSSL_CBIO_ERR_CONN_CLOSE;
  int e = WSAGetLastError();
  return e == WSAEWOULDBLOCK || e == WSAEINTR ? WOLFSSL_CBIO_ERR_WANT_READ
                                              : WOLFSSL_CBIO_ERR_GENERAL;
}
static int send_cb(WOLFSSL *, char *b, int len, void *arg) {
  Net &n = *(Net *)arg;
  if (!ready(n, true))
    return WOLFSSL_CBIO_ERR_TIMEOUT;
  int k = send(n.s, b, len, 0);
  if (k > 0)
    return k;
  int e = WSAGetLastError();
  return e == WSAEWOULDBLOCK || e == WSAEINTR ? WOLFSSL_CBIO_ERR_WANT_WRITE
                                              : WOLFSSL_CBIO_ERR_GENERAL;
}
static int fail(char *d, int cap, const char *stage, int code = 0,
                bool cancelled = is_cancelled()) {
  const char *outcome = cancelled ? "cancelled" : "failed";
  if (code)
    rc_log("Transport", "%s: %s (code %d)", stage, outcome, code);
  else
    rc_log("Transport", "%s: %s", stage, outcome);
  if (cancelled)
    stage = "Operation cancelled";
  if (d && cap > 0) {
    if (code)
      snprintf(d, cap, "%s failed (code %d).", stage, code);
    else
      snprintf(d, cap, "%s.", stage);
  }
  return -1;
}
struct Session {
  Net net;
  WOLFSSL_CTX *ctx;
  WOLFSSL *ssl;
  Session() : ctx(0), ssl(0) {
    net.s = INVALID_SOCKET;
    net.start = GetTickCount();
    net.timeout = 30000;
    net.cancel = &cancelled;
    net.polling = false;
  }
  ~Session() {
    if (ssl)
      wolfSSL_free(ssl);
    if (ctx)
      wolfSSL_CTX_free(ctx);
    if (net.s != INVALID_SOCKET)
      closesocket(net.s);
  }
};
static bool open_tcp(Session &t, const char *destination, unsigned short port) {
  // Legacy resolver is worker-only. Its OS-controlled DNS deadline cannot be
  // cancelled; cancellation is checked immediately after the resolver returns.
  DWORD started = GetTickCount();
  hostent *h = gethostbyname(destination);
  if (!h) {
    rc_log("DNS", "Lookup failed (Winsock %d)", WSAGetLastError());
    return false;
  }
  if (h->h_addrtype != AF_INET || h->h_length != 4) {
    rc_log("DNS", "Lookup did not return IPv4 addresses");
    return false;
  }
  rc_log("DNS", "IPv4 lookup completed in %lu ms", GetTickCount() - started);
  if (stopped(t.net))
    return false;
  t.net.start = GetTickCount();
  for (int i = 0; h->h_addr_list[i] && i < 8 && !stopped(t.net) &&
                  GetTickCount() - t.net.start < 30000;
       i++) {
    if (t.net.s != INVALID_SOCKET)
      closesocket(t.net.s);
    t.net.s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (t.net.s == INVALID_SOCKET) {
      rc_log("TCP", "Socket creation failed (Winsock %d)", WSAGetLastError());
      continue;
    }
    u_long m = 1;
    if (ioctlsocket(t.net.s, FIONBIO, &m)) {
      rc_log("TCP", "Could not set nonblocking mode (Winsock %d)",
             WSAGetLastError());
      continue;
    }
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    memcpy(&a.sin_addr, h->h_addr_list[i], 4);
    if (connect(t.net.s, (sockaddr *)&a, sizeof a) != 0) {
      int error = WSAGetLastError();
      if (error != WSAEWOULDBLOCK && error != WSAEINPROGRESS) {
        rc_log("TCP", "Connect failed (Winsock %d)", error);
        continue;
      }
      if (!ready(t.net, true)) {
        const char *reason = stopped(t.net) ? "cancelled"
                             : t.net.socket_error ? "socket error"
                                                  : "timed out";
        rc_log("TCP", "Connect wait ended: %s", reason);
        continue;
      }
      int len = sizeof error;
      if (getsockopt(t.net.s, SOL_SOCKET, SO_ERROR, (char *)&error, &len)) {
        rc_log("TCP", "Could not read connect status (Winsock %d)",
               WSAGetLastError());
        continue;
      }
      if (error) {
        rc_log("TCP", "Connect failed (Winsock %d)", error);
        continue;
      }
    }
    rc_log("TCP", "Connected on port %u in %lu ms", (unsigned)port,
           GetTickCount() - t.net.start);
    return true;
  }
  return false;
}
static bool trust_path(char *path, DWORD cap) {
  DWORD n = GetModuleFileNameA(0, path, cap);
  if (!n || n >= cap)
    return false;
  char *p = strrchr(path, '\\');
  if (!p || size_t(p - path) + sizeof("\\trust.pem") > cap)
    return false;
  strcpy(p + 1, "trust.pem");
  return true;
}
static bool retry(Session &t, int k) {
  if (stopped(t.net) || GetTickCount() - t.net.start >= t.net.timeout)
    return false;
  int e = wolfSSL_get_error(t.ssl, k);
  return e == WOLFSSL_ERROR_WANT_READ || e == WOLFSSL_ERROR_WANT_WRITE;
}
// Keep one process reference alive across both transport workers.
static bool initialize_wolfssl() {
  static volatile LONG state = 0;
  LONG prior = InterlockedCompareExchange(&state, 1, 0);
  if (prior == 0)
    InterlockedExchange(&state, wolfSSL_Init() == WOLFSSL_SUCCESS ? 2 : 3);
  while (InterlockedCompareExchange(&state, 0, 0) == 1)
    Sleep(1);
  if (InterlockedCompareExchange(&state, 0, 0) != 2)
    return false;
  return true;
}
static bool setup_tls(Session &t, const char *name, const char *ca) {
  t.net.start = GetTickCount();
  if (!initialize_wolfssl()) {
    rc_log("TLS", "wolfSSL initialization failed");
    return false;
  }
  t.ctx = wolfSSL_CTX_new(wolfTLSv1_2_client_method());
  if (!t.ctx) {
    rc_log("TLS", "Could not allocate a TLS 1.2 context");
    return false;
  }
  int trust = wolfSSL_CTX_load_verify_locations(t.ctx, ca, 0);
  if (trust != WOLFSSL_SUCCESS) {
    rc_log("TLS", "Could not load the trust bundle (wolfSSL %d)", trust);
    return false;
  }
  wolfSSL_CTX_set_verify(t.ctx, WOLFSSL_VERIFY_PEER, 0);
  wolfSSL_CTX_SetIORecv(t.ctx, recv_cb);
  wolfSSL_CTX_SetIOSend(t.ctx, send_cb);
  t.ssl = wolfSSL_new(t.ctx);
  if (!t.ssl) {
    rc_log("TLS", "Could not allocate a TLS session");
    return false;
  }
  wolfSSL_SetIOReadCtx(t.ssl, &t.net);
  wolfSSL_SetIOWriteCtx(t.ssl, &t.net);
  if (wolfSSL_UseSNI(t.ssl, WOLFSSL_SNI_HOST_NAME, name,
                     (unsigned short)strlen(name)) != WOLFSSL_SUCCESS ||
      wolfSSL_check_domain_name(t.ssl, name) != WOLFSSL_SUCCESS) {
    rc_log("TLS", "Could not configure SNI or hostname verification");
    return false;
  }
  rc_log("TLS", "Trust bundle loaded. Starting verified TLS 1.2 handshake");
  return true;
}
struct ResponseWire {
  std::string bytes;
  bool sensitive;
  explicit ResponseWire(bool sensitive) : sensitive(sensitive) {
    if (sensitive)
      bytes.reserve(32768);
  }
  ~ResponseWire() {
    if (sensitive && !bytes.empty())
      SecureZeroMemory(&bytes[0], bytes.size());
  }
};

static int exchange(Session &t, std::string &req, char *out, int cap,
                    RcHttpMeta &meta, char *diagnostic, int dc,
                    size_t *binary_size = 0, const char *file = 0,
                    size_t file_size = 0, const char *trailer = "",
                    RcTransferProgress progress = 0, bool sensitive = false) {
  int k;
  do {
    k = wolfSSL_connect(t.ssl);
  } while (k != WOLFSSL_SUCCESS && retry(t, k));
  if (k != WOLFSSL_SUCCESS) {
    if (!req.empty())
      SecureZeroMemory(&req[0], req.size());
    return fail(diagnostic, dc, "TLS / certificate / hostname",
                wolfSSL_get_error(t.ssl, k));
  }
  rc_log("TLS", "Handshake completed with peer and hostname verification");
  t.net.start = GetTickCount();
  const char *parts[] = {req.data(), file, trailer};
  size_t lengths[] = {req.size(), file_size, strlen(trailer)};
  bool written = true;
  for (int i = 0; i < 3 && written; ++i) {
    size_t pos = 0, last_progress = 0;
    while (pos < lengths[i]) {
      size_t remaining = lengths[i] - pos;
      int count = remaining > 16384 ? 16384 : (int)remaining;
      k = wolfSSL_write(t.ssl, parts[i] + pos, count);
      if (k > 0)
        pos += k;
      else if (!retry(t, k))
        break;
      if (i == 1 && progress &&
          (pos - last_progress >= 262144 || pos == lengths[i])) {
        progress(pos, lengths[i]);
        last_progress = pos;
      }
    }
    written = pos == lengths[i];
  }
  if (!req.empty())
    SecureZeroMemory(&req[0], req.size());
  if (!written)
    return fail(diagnostic, dc, "HTTPS write", wolfSSL_get_error(t.ssl, k));
  ResponseWire response(sensitive);
  std::string &wire = response.bytes;
  size_t last_progress = 0;
  char buf[8192];
  t.net.start = GetTickCount();
  while (!is_cancelled() && GetTickCount() - t.net.start < 30000) {
    k = wolfSSL_read(t.ssl, buf, sizeof buf);
    if (k <= 0) {
      if (retry(t, k))
        continue;
      return fail(diagnostic, dc, "HTTPS incomplete response",
                  wolfSSL_get_error(t.ssl, k));
    }
    if (sensitive && wire.size() + k > 32768) {
      SecureZeroMemory(buf, sizeof buf);
      return fail(diagnostic, dc, "OAuth response limit");
    }
    wire.append(buf, k);
    if (binary_size && progress && wire.size() - last_progress >= 262144) {
      progress(wire.size(), 0);
      last_progress = wire.size();
    }
    SecureZeroMemory(buf, sizeof buf);
    int r = rc_http(wire, out, cap, &meta, binary_size);
    if (r > 0)
      return r;
    if (r < 0)
      return fail(diagnostic, dc, "HTTP framing / encoding");
  }
  return fail(diagnostic, dc, "HTTPS timeout");
}
static bool valid_request(const char *path, const char *token, bool bearer) {
  if (!path || !token || strncmp(path, "/api/v10/", 9) != 0 ||
      strlen(path) > 512 || (!bearer && strlen(token) > 200))
    return false;
  for (const unsigned char *p = (const unsigned char *)path; *p; ++p)
    if (*p <= 32 || *p >= 127 || *p == '#' || *p == '\\')
      return false;
 if (bearer) {
    // Session tokens (cookie values) are used on /api/v10/users/@me endpoints
    // and allow '=' anywhere after the first character. OAuth2 tokens only
    // allow '=' as trailing padding.
    const char user_prefix[] = "/api/v10/users/@me";
    if (strncmp(path, user_prefix, sizeof user_prefix - 1) == 0)
      return rc_session_token(token);
    return rc_oauth_token(token);
  }
  for (const char *p = token; *p; ++p)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
          (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' || *p == '-'))
      return false;
  return true;
}
static void rate_body(RcHttpMeta &meta, const char *body) {
  RcJsonToken tokens[128];
  RcJson parser(tokens, 128);
  int size = (int)strlen(body);
  if (size > 4096 || !parser.parse(body, size) || tokens[0].type != '{')
    return;
  for (int i = 1; i < tokens[0].end;) {
    int v = i + 1;
    if (v >= parser.count())
      break;
    std::string key(body + tokens[i].a, tokens[i].b - tokens[i].a);
    if (key == "\"retry_after\"" && meta.retry_after.empty())
      meta.retry_after.assign(body + tokens[v].a, tokens[v].b - tokens[v].a);
    if (key == "\"global\"" &&
        std::string(body + tokens[v].a, tokens[v].b - tokens[v].a) == "true")
      meta.global = "true";
    i = tokens[v].end;
  }
}
static RcRateLimit limits;
#ifdef RC_TLS_TEST
static unsigned short fixture_port;
static const char *fixture_ca;
extern "C" void rc_fixture_transport(unsigned short port, const char *ca) {
  fixture_port = port;
  fixture_ca = ca;
}

#endif
static const char *request_name(const char *path, bool bearer, bool form,
                                bool upload) {
  // Match fixed resources for diagnostics. Never emit path or query text.
  if (form)
    return "OAuth token exchange";
  if (upload)
    return "Attachment upload";
  if (!strcmp(path, "/api/v10/oauth2/@me"))
    return "OAuth authorization";
  if (!strcmp(path, "/api/v10/users/@me"))
    return bearer ? "User identity" : "Bot identity";
  const char guilds[] = "/api/v10/users/@me/guilds";
  if (!strncmp(path, guilds, sizeof guilds - 1))
    return bearer ? "User memberships" : "Bot memberships";
  if (!strcmp(path, "/api/v10/gateway"))
    return "TLS test";
  return "Discord API";
}

static int request(const char *method, const char *path, const char *token,
                   const char *post, char *out, int cap, char *diagnostic,
                   int dc, const char *file = 0, size_t file_size = 0,
                   const char *boundary = 0, RcTransferProgress progress = 0,
                   bool bearer = false, bool form = false) {
  if (!out || cap < 1)
    return fail(diagnostic, dc, "Invalid output buffer");
  out[0] = 0;
  if (!method ||
      (strcmp(method, "GET") && strcmp(method, "POST") &&
       strcmp(method, "PATCH") && strcmp(method, "DELETE") &&
       strcmp(method, "PUT")) ||
      !valid_request(path, token, bearer) || (post && strlen(post) > 50000))
    return fail(diagnostic, dc, "Invalid request");
  const char *name = request_name(path, bearer, form, boundary != 0);
  DWORD started = GetTickCount();
  rc_log("REST", "%s %s started", method, name);
  std::string route = bearer || form ? "OAuth " : "";
  route += method;
  route += ' ';
  route += path;
  size_t query = route.find('?');
  if (query != std::string::npos)
    route.resize(query);
  // Discord bucket paths share non-major IDs. Keep major guild/channel IDs
  // separate so a cooldown for one server does not block another one.
  std::string major;
  size_t segment = route.find('/', route.find("/api/v10/") + 1);
  std::string previous;
  while (segment != std::string::npos) {
    size_t end = route.find('/', segment + 1);
    std::string part = route.substr(segment + 1, end - segment - 1);
    if (previous == "channels" || previous == "guilds")
      major = part;
    if (rc_snowflake(part.c_str())) {
      route.replace(segment + 1, part.size(), ":id");
      if (end != std::string::npos)
        end = segment + 4;
    } else if (previous == "reactions") {
      route.replace(segment + 1, part.size(), ":emoji");
      if (end != std::string::npos)
        end = segment + 7;
    }
    previous = part;
    segment = end;
  }
  uint32_t wait = limits.wait(route, major, GetTickCount());
  if (wait) {
    rc_log("REST", "%s %s delayed by rate limit (%lu ms remaining)", method,
           name, (unsigned long)wait);
    if (diagnostic && dc > 0)
      snprintf(diagnostic, dc, "Discord rate limit: retry in %lu seconds.",
               (unsigned long)((wait + 999) / 1000));
    return 429;
  }
  Session t;
  char ca[MAX_PATH];
  const char *destination = host, *identity = host, *roots = ca;
  unsigned short port = 443;
#ifdef RC_TLS_TEST
  if (fixture_port) {
    destination = "127.0.0.1";
    identity = "localhost";
    port = fixture_port;
    roots = fixture_ca;
  }
#endif
  if (!open_tcp(t, destination, port))
    return fail(diagnostic, dc, "DNS / TCP");
  if ((roots == ca && !trust_path(ca, sizeof ca)) ||
      !setup_tls(t, identity, roots))
    return fail(diagnostic, dc, "TLS setup / trust bundle (trust.pem)");
  std::string req;
  req.reserve(52000); // Avoid reallocating buffers containing Authorization.
  req = method;
  req += ' ';
  req += path;
  req +=
      " HTTP/1.1\r\nHost: discord.com\r\nUser-Agent: DiscordBot "
      "(https://github.com/GEROGIANNIS/RetroCord, 0.4)\r\nAccept: "
      "application/json\r\nAccept-Encoding: identity\r\nConnection: close\r\n";
  if (*token) {
    req += bearer ? "Authorization: Bearer " : "Authorization: Bot ";
    req += token;
    req += "\r\n";
  }
  std::string trailer;
  if (post) {
    char length[40];
    size_t count = strlen(post);
    req += "Content-Type: ";
    if (boundary) {
      req += "multipart/form-data; boundary=";
      req += boundary;
      trailer = "\r\n--";
      trailer += boundary;
      trailer += "--\r\n";
      count += file_size + trailer.size();
    } else
      req += form ? "application/x-www-form-urlencoded" : "application/json";
    snprintf(length, sizeof length, "%u", (unsigned)count);
    req += "\r\nContent-Length: ";
    req += length;
    req += "\r\n";
  }
  req += "\r\n";
  if (post)
    req += post;
  RcHttpMeta meta;
  int status = exchange(t, req, out, cap, meta, diagnostic, dc, 0, file,
                        file_size, trailer.c_str(), progress, form);
  if (status > 0) {
    rc_log("REST", "%s %s: HTTP %d (%lu ms)", method, name, status,
           GetTickCount() - started);
    if (status == 429)
      rate_body(meta, out);
    limits.update(route, major, status, meta, GetTickCount());
    if (status == 429) {
      unsigned long seconds =
          (unsigned long)((limits.wait(route, major, GetTickCount()) + 999) / 1000);
      rc_log("REST", "Discord rate limit: retry in %lu seconds", seconds);
      if (diagnostic && dc > 0)
        snprintf(diagnostic, dc, "Discord rate limit: retry in %lu seconds.",
                 seconds);
    }
  } else {
    rc_log("REST", "%s %s ended without an HTTP response (%lu ms)", method, name,
           GetTickCount() - started);
  }
  return status;
}
extern "C" int rc_request(const char *method, const char *path,
                          const char *token, const char *post, char *out,
                          int cap, char *diagnostic, int dc) {
  return request(method, path, token, post, out, cap, diagnostic, dc);
}
extern "C" int rc_https(const char *path, const char *token, const char *post,
                        char *out, int cap, char *diagnostic, int dc) {
  return rc_request(post ? "POST" : "GET", path, token, post, out, cap,
                    diagnostic, dc);
}
// Keep bearer credentials on the documented identity endpoints. The user
// prefix covers the session-token identity and membership calls.
extern "C" int rc_oauth_get(const char *path, const char *access, char *out,
                            int cap, char *diagnostic, int dc) {
  const char user[] = "/api/v10/users/@me";
  if (!path || (strcmp(path, "/api/v10/oauth2/@me") &&
                strncmp(path, user, sizeof user - 1)))
    return fail(diagnostic, dc, "Unsupported OAuth resource");
  return request("GET", path, access, 0, out, cap, diagnostic, dc, 0, 0, 0, 0,
                 true);
}

extern "C" int rc_oauth_exchange(const char *form, char *out, int cap,
                                 char *diagnostic, int dc) {
  return request("POST", "/api/v10/oauth2/token", "", form, out, cap,
                 diagnostic, dc, 0, 0, 0, 0, false, true);
}

static void base64url32(const unsigned char bytes[32], char *out) {
  std::string encoded = rc_ws_base64(bytes, 32);
  for (size_t i = 0; i < 43; ++i)
    out[i] = encoded[i] == '+' ? '-' : encoded[i] == '/' ? '_' : encoded[i];
  out[43] = 0;
  SecureZeroMemory(&encoded[0], encoded.size());
}

extern "C" int rc_oauth_pkce(char *state, char *verifier, char *challenge) {
  if (!initialize_wolfssl())
    return 0;
  WC_RNG rng;
  if (wc_InitRng(&rng))
    return 0;
  unsigned char bytes[64], hash[32];
  int rc = wc_RNG_GenerateBlock(&rng, bytes, sizeof bytes);
  wc_FreeRng(&rng);
  if (!rc) {
    base64url32(bytes, state);
    base64url32(bytes + 32, verifier);
    rc = wc_Sha256Hash((const byte *)verifier, 43, hash);
    if (!rc)
      base64url32(hash, challenge);
  }
  SecureZeroMemory(bytes, sizeof bytes);
  SecureZeroMemory(hash, sizeof hash);
  return rc == 0;
}

extern "C" int rc_crypto_selftest() {
  if (wolfSSL_Init() != WOLFSSL_SUCCESS)
    return 1;
  WC_RNG rng;
  int r = wc_InitRng(&rng);
  unsigned char a[32] = {}, b[32] = {};
  if (!r) {
    r = wc_RNG_GenerateBlock(&rng, a, sizeof a);
    if (!r)
      r = wc_RNG_GenerateBlock(&rng, b, sizeof b);
    if (!r && memcmp(a, b, sizeof a) == 0)
      r = -1;
    wc_FreeRng(&rng);
  }
  SecureZeroMemory(a, sizeof a);
  SecureZeroMemory(b, sizeof b);
  wolfSSL_Cleanup();
  fprintf(stderr, "wolfSSL RNG self-test: %s\n", r ? "FAIL" : "PASS");
  return r ? 1 : 0;
}
#ifdef RC_TLS_TEST
// Only the test executable can override host/port/trust. No token is accepted.
extern "C" int rc_tls_probe(const char *destination, const char *name,
                            unsigned short port, const char *ca) {
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data))
    return 1;
  int status = -1;
  {
    Session t;
    if (open_tcp(t, destination, port) && setup_tls(t, name, ca)) {
      char body[8192], diag[256] = {};
      RcHttpMeta m;
      std::string req = "GET / HTTP/1.1\r\nHost: ";
      req += name;
      req += "\r\nConnection: close\r\n\r\n";
      status = exchange(t, req, body, sizeof body, m, diag, sizeof diag);
      fprintf(stderr, "TLS probe: HTTP %d %s\n", status, diag);
    }
  }
  WSACleanup();
  return status == 200 ? 0 : 1;
}
#endif

// Independent cancellation for the long-lived Gateway; REST Cancel never
// tears down its session. Every connection still uses the same verified TLS.
static volatile LONG gateway_cancelled = 0;
extern "C" void rc_ws_cancel() { InterlockedExchange(&gateway_cancelled, 1); }
extern "C" void rc_ws_reset() { InterlockedExchange(&gateway_cancelled, 0); }
struct WsSession {
  Session tls;
  WC_RNG rng;
  bool rng_ok;
  std::string pending;
  WsSession() : rng_ok(false) { tls.net.cancel = &gateway_cancelled; }
  ~WsSession() {
    if (rng_ok)
      wc_FreeRng(&rng);
  }
};
static bool ws_write(WsSession &s, const std::string &bytes) {
  s.tls.net.polling = false;
  s.tls.net.timeout = 30000;
  s.tls.net.start = GetTickCount();
  size_t sent = 0;
  while (sent < bytes.size()) {
    int n = wolfSSL_write(s.tls.ssl, bytes.data() + sent,
                          (int)(bytes.size() - sent));
    if (n > 0)
      sent += n;
    else if (!retry(s.tls, n)) {
      rc_log("Gateway", "TLS write %s (wolfSSL %d)",
             stopped(s.tls.net) ? "cancelled" : "failed",
             wolfSSL_get_error(s.tls.ssl, n));
      return false;
    }
  }
  return true;
}
static bool gateway_host(const char *name) {
  size_t n = strlen(name);
  if (n < 11 || n > 120 || strcmp(name + n - 11, ".discord.gg"))
    return false;
  for (size_t i = 0; i < n; ++i)
    if (!((name[i] >= 'a' && name[i] <= 'z') ||
          (name[i] >= '0' && name[i] <= '9') || name[i] == '-' ||
          name[i] == '.'))
      return false;
  return true;
}
static void *ws_open_at(const char *destination, const char *name,
                        unsigned short port, const char *ca, char *diagnostic,
                        int dc) {
  WsSession *s = new WsSession;
  rc_log("Gateway", "Opening verified WebSocket connection");
  if (!open_tcp(s->tls, destination, port) || !setup_tls(s->tls, name, ca)) {
    fail(diagnostic, dc, "Gateway DNS / TCP / TLS setup", 0, stopped(s->tls.net));
    delete s;
    return 0;
  }
  int k;
  do {
    k = wolfSSL_connect(s->tls.ssl);
  } while (k != WOLFSSL_SUCCESS && retry(s->tls, k));
  if (k != WOLFSSL_SUCCESS) {
    fail(diagnostic, dc, "Gateway certificate / hostname / TLS",
         wolfSSL_get_error(s->tls.ssl, k), stopped(s->tls.net));
    delete s;
    return 0;
  }
  rc_log("TLS", "Gateway handshake completed with peer and hostname verification");
  int rng_error = wc_InitRng(&s->rng);
  if (rng_error) {
    fail(diagnostic, dc, "Gateway RNG setup", rng_error, stopped(s->tls.net));
    delete s;
    return 0;
  }
  s->rng_ok = true;
  unsigned char random[16], digest[20];
  rng_error = wc_RNG_GenerateBlock(&s->rng, random, sizeof random);
  if (rng_error) {
    fail(diagnostic, dc, "WebSocket key generation", rng_error, stopped(s->tls.net));
    delete s;
    return 0;
  }
  std::string key = rc_ws_base64(random, sizeof random);
  std::string input = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  wc_Sha sha;
  int hash = wc_InitSha(&sha);
  if (!hash) {
    hash = wc_ShaUpdate(&sha, (const byte *)input.data(), (word32)input.size());
    if (!hash)
      hash = wc_ShaFinal(&sha, digest);
    wc_ShaFree(&sha);
  }
  if (hash) {
    fail(diagnostic, dc, "WebSocket accept digest", hash, stopped(s->tls.net));
    delete s;
    return 0;
  }
  std::string accept = rc_ws_base64(digest, sizeof digest);
  std::string request = "GET /?v=10&encoding=json HTTP/1.1\r\nHost: ";
  request += name;
  request += "\r\nUpgrade: websocket\r\nConnection: "
             "Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
             key + "\r\nUser-Agent: RetroCord/0.3\r\n\r\n";
  if (!ws_write(*s, request)) {
    fail(diagnostic, dc, "WebSocket upgrade write", 0, stopped(s->tls.net));
    delete s;
    return 0;
  }
  std::string wire;
  s->tls.net.start = GetTickCount();
  for (;;) {
    char buf[8192];
    int n = wolfSSL_read(s->tls.ssl, buf, sizeof buf);
    if (n <= 0) {
      if (retry(s->tls, n))
        continue;
      fail(diagnostic, dc, "WebSocket upgrade read",
           wolfSSL_get_error(s->tls.ssl, n), stopped(s->tls.net));
      delete s;
      return 0;
    }
    wire.append(buf, n);
    size_t consumed = 0;
    int result = rc_ws_upgrade(wire, accept, consumed);
    if (result < 0) {
      fail(diagnostic, dc, "WebSocket upgrade validation", 0, stopped(s->tls.net));
      delete s;
      return 0;
    }
    if (result > 0) {
      rc_log("Gateway", "WebSocket upgrade completed (HTTP 101)");
      s->pending = wire.substr(consumed);
      return s;
    }
  }
}
extern "C" void *rc_ws_open(const char *name, char *diagnostic, int dc) {
  char ca[MAX_PATH];
  if (!gateway_host(name) || !trust_path(ca, sizeof ca)) {
    fail(diagnostic, dc, "Invalid Gateway host / trust path", 0,
         InterlockedCompareExchange(&gateway_cancelled, 0, 0) != 0);
    return 0;
  }
  return ws_open_at(name, name, 443, ca, diagnostic, dc);
}
extern "C" int rc_ws_read(void *connection, char *out, int cap) {
  WsSession &s = *(WsSession *)connection;
  if (stopped(s.tls.net))
    return -1;
  if (!s.pending.empty()) {
    int n = (int)s.pending.size();
    if (n > cap)
      n = cap;
    memcpy(out, s.pending.data(), n);
    s.pending.erase(0, n);
    return n;
  }
  s.tls.net.start = GetTickCount();
  s.tls.net.timeout = 200;
  s.tls.net.polling = true;
  int n = wolfSSL_read(s.tls.ssl, out, cap);
  if (n > 0)
    return n;
  int error = wolfSSL_get_error(s.tls.ssl, n);
  bool cancelled = stopped(s.tls.net);
  if (!cancelled &&
      (error == WOLFSSL_ERROR_WANT_READ || error == WOLFSSL_ERROR_WANT_WRITE))
    return 0;
  rc_log("Gateway", "TLS read %s (wolfSSL %d)", cancelled ? "cancelled" : "ended",
         error);
  return -1;
}
extern "C" int rc_ws_send(void *connection, unsigned op, const char *body,
                          int size) {
  if (size < 0 || size > 262144)
    return 0;
  WsSession &s = *(WsSession *)connection;
  unsigned char mask[4];
  int error = wc_RNG_GenerateBlock(&s.rng, mask, 4);
  if (error) {
    rc_log("Gateway", "Could not generate WebSocket frame mask (wolfSSL %d)",
           error);
    return 0;
  }
  std::string payload(body, size);
  std::string frame = rc_ws_frame(op, payload, mask);
  if (!payload.empty())
    SecureZeroMemory(&payload[0], payload.size());
  bool ok = !frame.empty() && ws_write(s, frame);
  if (!frame.empty())
    SecureZeroMemory(&frame[0], frame.size());
  return ok ? 1 : 0;
}
extern "C" int rc_ws_random(void *connection, unsigned *out) {
  return wc_RNG_GenerateBlock(&((WsSession *)connection)->rng, (byte *)out,
                              sizeof *out) == 0;
}
extern "C" void rc_ws_close(void *connection) {
  delete (WsSession *)connection;
}
#ifdef RC_TLS_TEST
extern "C" void *rc_ws_test_open(const char *name, unsigned short port,
                                 const char *ca, char *diagnostic, int dc) {
  return ws_open_at("127.0.0.1", name, port, ca, diagnostic, dc);
}
#endif

extern "C" int rc_upload(const char *path, const char *token, const char *json,
                         const char *name, const char *file, unsigned size,
                         char *out, int cap, char *diag, int dc,
                         RcTransferProgress progress) {
  if (!name || !*name || strlen(name) > 120 || size > RC_FILE_LIMIT || !json ||
      strlen(json) > 40000 || !file)
    return fail(diag, dc, "Invalid attachment");
  for (const char *p = name; *p; ++p)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
          (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' || *p == '-'))
      return fail(diag, dc, "Invalid attachment name");
  unsigned char nonce[24];
  WC_RNG rng;
  if (!initialize_wolfssl() || wc_InitRng(&rng))
    return fail(diag, dc, "Attachment RNG");
  int generated = wc_RNG_GenerateBlock(&rng, nonce, sizeof nonce);
  wc_FreeRng(&rng);
  if (generated)
    return fail(diag, dc, "Attachment RNG");
  static const char hex[] = "0123456789abcdef";
  std::string boundary = "RetroCord";
  for (unsigned char c : nonce) {
    boundary += hex[c >> 4];
    boundary += hex[c & 15];
  }
  std::string body =
      "--" + boundary +
      "\r\nContent-Disposition: form-data; name=\"payload_json\"\r\n"
      "Content-Type: application/json\r\n\r\n";
  body += json;
  body += "\r\n--" + boundary +
          "\r\nContent-Disposition: form-data; name=\"files[0]\"; filename=\"";
  body += name;
  body += "\"\r\nContent-Type: application/octet-stream\r\n\r\n";
  return request("POST", path, token, body.c_str(), out, cap, diag, dc, file,
                 size, boundary.c_str(), progress);
}

extern "C" int rc_download(const char *url, char *out, int cap, size_t *size,
                           char *diagnostic, int dc,
                           RcTransferProgress progress) {
  const char prefix[] = "https://cdn.discordapp.com";
  if (!url || !size || strlen(url) >= 2048 ||
      strncmp(url, prefix, sizeof prefix - 1) ||
      strncmp(url + sizeof prefix - 1, "/attachments/", 13))
    return fail(diagnostic, dc, "Unsupported Discord CDN URL");
  const char *path = url + sizeof prefix - 1;
  for (const unsigned char *p = (const unsigned char *)path; *p; ++p)
    if (*p <= 32 || *p >= 127 || *p == '#' || *p == '\\')
      return fail(diagnostic, dc, "Invalid Discord CDN path");
  const char cdn[] = "cdn.discordapp.com";
  DWORD started = GetTickCount();
  rc_log("Transfer", "Discord CDN download started");
  Session tls;
  char ca[MAX_PATH];
  const char *destination = cdn, *identity = cdn, *roots = ca;
  unsigned short port = 443;
#ifdef RC_TLS_TEST
  if (fixture_port) {
    destination = "127.0.0.1";
    identity = "localhost";
    port = fixture_port;
    roots = fixture_ca;
  }
#endif
  if (!open_tcp(tls, destination, port) ||
      (roots == ca && !trust_path(ca, sizeof ca)) ||
      !setup_tls(tls, identity, roots))
    return fail(diagnostic, dc, "CDN DNS / TCP / TLS setup");
  std::string header = "GET ";
  header += path;
  header += " HTTP/1.1\r\nHost: cdn.discordapp.com\r\n"
            "Accept-Encoding: identity\r\nConnection: close\r\n\r\n";
  RcHttpMeta meta;
  int status = exchange(tls, header, out, cap, meta, diagnostic, dc, size, 0, 0,
                        "", progress);
  if (status > 0)
    rc_log("Transfer", "Discord CDN download: HTTP %d (%lu ms)", status,
           GetTickCount() - started);
  return status;
}

#ifdef RC_TLS_TEST
extern "C" int rc_file_probe(unsigned short port, const char *ca) {
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data))
    return 2;
  fixture_port = port;
  fixture_ca = ca;
  const char fixture[] = {'A', 0, (char)0xff, 'Z'};
  char out[1024], diagnostic[256] = {};
  int upload = rc_upload("/api/v10/channels/123/messages", "fixture_bot",
                         "{\"content\":\"fixture\"}", "fixture.bin", fixture,
                         sizeof fixture, out, sizeof out, diagnostic, 256, 0);
  size_t size = 0;
  int download =
      rc_download("https://cdn.discordapp.com/attachments/1/2/fixture.bin", out,
                  sizeof out, &size, diagnostic, 256, 0);
  fixture_port = 0;
  WSACleanup();
  bool ok = upload == 200 && download == 200 && size == sizeof fixture &&
            !memcmp(out, fixture, size);
  std::fprintf(
      stderr,
      "Binary attachment HTTPS fixture: %s (%d upload, %d download) %s\n",
      ok ? "PASS" : "FAIL", upload, download, diagnostic);
  return ok ? 0 : 1;
}
#endif
