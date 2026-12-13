#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <shlobj.h>
#include <string>
#include "../src/oauth_protocol.hpp"
#include <cstdio>
#include <cwchar>
#include <cstring>
struct Child {
  PROCESS_INFORMATION process;
  HWND window;
  Child() : process(), window(0) {}
  ~Child() {
    if (window)
      PostMessageW(window, WM_CLOSE, 0, 0);
    if (process.hProcess) {
      if (WaitForSingleObject(process.hProcess, 5000) == WAIT_TIMEOUT)
        TerminateProcess(process.hProcess, 2);
      CloseHandle(process.hProcess);
      CloseHandle(process.hThread);
    }
  }
};
static BOOL CALLBACK find_window(HWND window, LPARAM argument) {
  Child &child = *(Child *)argument;
  DWORD pid = 0;
  GetWindowThreadProcessId(window, &pid);
  wchar_t cls[64];
  GetClassNameW(window, cls, 64);
  if (pid == child.process.dwProcessId &&
      std::wcscmp(cls, L"RetroCordTLS01") == 0) {
    child.window = window;
    return FALSE;
  }
  return TRUE;
}
static bool set_text(HWND control, const wchar_t *text) {
  // The controls belong to the separate application process.
  return SendMessageW(control, WM_SETTEXT, 0, (LPARAM)text) != FALSE;
}
static bool contains(HWND control, const wchar_t *expected) {
  wchar_t text[8192] = {};
  SendMessageW(control, WM_GETTEXT, 8192, (LPARAM)text);
  return std::wcsstr(text, expected) != 0;
}
static bool wait_text(HWND control, const wchar_t *text) {
  DWORD begin = GetTickCount();
  while (GetTickCount() - begin < 5000) {
    if (contains(control, text))
      return true;
    Sleep(10);
  }
  return false;
}
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::fprintf(stderr, "UI check failed at line %d\n", __LINE__);          \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static RECT client_bounds(HWND app, HWND child) {
  RECT bounds = {};
  if (GetWindowRect(child, &bounds))
    MapWindowPoints(HWND_DESKTOP, app, reinterpret_cast<POINT *>(&bounds), 2);
  return bounds;
}

static bool fits(HWND app, HWND child) {
  if (!IsWindowVisible(child))
    return false;
  RECT bounds = client_bounds(app, child), client = {};
  return GetClientRect(app, &client) && bounds.left >= 0 && bounds.top >= 0 &&
         bounds.right > bounds.left && bounds.bottom > bounds.top &&
         bounds.right <= client.right && bounds.bottom <= client.bottom;
}

static bool resize(HWND app, int width, int height) {
  RECT r;
  return SetWindowPos(app, 0, 0, 0, width, height,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) &&
         GetWindowRect(app, &r) && r.right - r.left == width &&
         r.bottom - r.top == height;
}

static int resize_chat(HWND app, HWND chat, HWND compose) {
  HWND send = GetDlgItem(app, 109), servers = GetDlgItem(app, 120),
       channels = GetDlgItem(app, 121), members = GetDlgItem(app, 122);
  CHECK(set_text(compose, L"Draft survives resizing"));
  CHECK(resize(app, 460, 360));
  CHECK(fits(app, chat) && fits(app, compose) && fits(app, send));
  CHECK(fits(app, servers) && fits(app, channels));
  RECT compact_chat = client_bounds(app, chat);
  RECT compact_servers = client_bounds(app, servers);
  RECT compact_channels = client_bounds(app, channels);
  CHECK(compact_servers.left == compact_channels.left);
  CHECK(compact_servers.bottom <= compact_channels.top);
  CHECK(compact_chat.right - compact_chat.left >= 225);
  CHECK(!IsWindowVisible(members));
  CHECK(IsWindowEnabled(compose) &&
        contains(compose, L"Draft survives resizing"));

  CHECK(resize(app, 840, 560));
  CHECK(fits(app, chat) && fits(app, compose) && fits(app, send));
  CHECK(fits(app, servers) && fits(app, channels) && fits(app, members));
  RECT wide_chat = client_bounds(app, chat);
  RECT wide_servers = client_bounds(app, servers);
  RECT wide_channels = client_bounds(app, channels);
  CHECK(wide_servers.right < wide_channels.left);
  CHECK(wide_chat.right - wide_chat.left >
        compact_chat.right - compact_chat.left);
  CHECK(wide_chat.bottom - wide_chat.top >
        compact_chat.bottom - compact_chat.top);
  CHECK(contains(compose, L"Draft survives resizing"));

  ShowWindow(app, SW_MAXIMIZE);
  CHECK(IsZoomed(app) && fits(app, chat) && fits(app, compose) &&
        fits(app, send));
  ShowWindow(app, SW_RESTORE);
  CHECK(!IsZoomed(app) && fits(app, compose));
  CHECK(contains(compose, L"Draft survives resizing"));
  CHECK(resize(app, 640, 480));
  CHECK(set_text(compose, L""));
  std::puts("Native UI: compact and wide layouts, member pane, maximize, "
            "restore and draft retention passed");
  return 0;
}

static bool test_callback(const std::string &query) {
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data))
    return false;
  SOCKET socket_id = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  sockaddr_in address = {};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = htons(RC_OAUTH_PORT);
  std::string request = std::string("GET ") + RC_OAUTH_PATH + query +
                        " HTTP/1.1\r\nHost: " + RC_OAUTH_HOST + "\r\n\r\n";
  DWORD timeout = 4000;
  bool connected =
      socket_id != INVALID_SOCKET &&
      setsockopt(socket_id, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout,
                 sizeof timeout) == 0 &&
      connect(socket_id, (const sockaddr *)&address, sizeof address) == 0;
  char out[400] = {};
  int count = 0;
  if (connected && send(socket_id, request.data(), (int)request.size(), 0) ==
                       (int)request.size())
    count = recv(socket_id, out, sizeof out - 1, 0);
  if (socket_id != INVALID_SOCKET)
    closesocket(socket_id);
  WSACleanup();
  return count > 0 && strstr(out, "HTTP/1.1 200 OK");
}

static std::string clipboard_url(HWND owner) {
  std::string out;
  if (!OpenClipboard(owner))
    return out;
  HANDLE data = GetClipboardData(CF_UNICODETEXT);
  if (data) {
    const wchar_t *text = (const wchar_t *)GlobalLock(data);
    char url[1024] = {};
    if (text) {
      if (WideCharToMultiByte(CP_UTF8, 0, text, -1, url, sizeof url, 0, 0))
        out = url;
      GlobalUnlock(data);
    }
  }
  CloseClipboard();
  return out;
}

static std::string diagnostic_log(DWORD process) {
  wchar_t directory[MAX_PATH];
  if (FAILED(SHGetFolderPathW(0, CSIDL_LOCAL_APPDATA, 0, SHGFP_TYPE_CURRENT,
                              directory)))
    return "";
  std::wstring base = std::wstring(directory) + L"\\RetroCord\\";
  const wchar_t *names[] = {L"RetroCord.previous.log", L"RetroCord.log"};
  char prefix[32];
  std::snprintf(prefix, sizeof prefix, " [%lu:", process);
  std::string log;
  for (const wchar_t *name : names) {
    FILE *file = _wfopen((base + name).c_str(), L"rb");
    if (!file)
      continue;
    char line[1024];
    while (std::fgets(line, sizeof line, file))
      if (std::strstr(line, prefix))
        log += line;
    std::fclose(file);
  }
  return log;
}

static int account_modes(HWND app) {
  HWND mode = GetDlgItem(app, 100), app_id = GetDlgItem(app, 102),
       key = GetDlgItem(app, 103), status = GetDlgItem(app, 112),
       servers = GetDlgItem(app, 120), account = GetDlgItem(app, 145),
       chat = GetDlgItem(app, 107), compose = GetDlgItem(app, 108);
  SendMessageW(mode, CB_SETCURSEL, 4, 0);
  SendMessageW(app, WM_COMMAND, MAKEWPARAM(100, CBN_SELCHANGE), (LPARAM)mode);
  CHECK(set_text(key, L"fixture.rejected-cookie"));
  SendMessageW(app, WM_COMMAND, 104, 0);
  CHECK(wait_text(status, L"Discord rejected the session cookie (HTTP 401)"));
  CHECK(contains(chat, L"Choose Discord email (browser) to sign in."));
  CHECK(SendMessageW(key, WM_GETTEXTLENGTH, 0, 0) == 0);
  CHECK(set_text(key, L"fixture.accepted-cookie"));
  SendMessageW(app, WM_COMMAND, 104, 0);
  CHECK(wait_text(account, L"FixtureSession"));
  CHECK(wait_text(status, L"Signed in. Select a server"));
  CHECK(SendMessageW(key, WM_GETTEXTLENGTH, 0, 0) == 0);
  CHECK(SendMessageW(servers, LB_GETCOUNT, 0, 0) == 1);
  SendMessageW(app, WM_COMMAND, 125, 0);
  CHECK(wait_text(status, L"Server memberships refreshed."));
  CHECK(SendMessageW(servers, LB_GETCOUNT, 0, 0) == 1);
  SendMessageW(app, WM_COMMAND, 106, 0);
  CHECK(wait_text(status, L"Disconnected"));
  CHECK(SendMessageW(servers, LB_GETCOUNT, 0, 0) == 0);
  std::puts("Session token UI: rejection, sign-in, membership reload and "
            "sign-out passed");

  SendMessageW(mode, CB_SETCURSEL, 3, 0);
  SendMessageW(app, WM_COMMAND, MAKEWPARAM(100, CBN_SELCHANGE), (LPARAM)mode);
  CHECK(set_text(key, L"fixture.invalid-token"));
  SendMessageW(app, WM_COMMAND, 104, 0);
  CHECK(wait_text(status, L"Discord rejected or expired this OAuth2 access token."));
  CHECK(SendMessageW(key, WM_GETTEXTLENGTH, 0, 0) == 0);
  CHECK(set_text(key, L"fixture.pasted+token/="));
  SendMessageW(app, WM_COMMAND, 104, 0);
  CHECK(wait_text(account, L"FixtureAccount"));
  CHECK(wait_text(status, L"guilds scope"));
  CHECK(!IsWindowEnabled(compose));
  CHECK(SendMessageW(servers, LB_GETCOUNT, 0, 0) == 0);
  SendMessageW(app, WM_COMMAND, 106, 0);
  CHECK(wait_text(status, L"Disconnected"));

  SendMessageW(mode, CB_SETCURSEL, 2, 0);
  SendMessageW(app, WM_COMMAND, MAKEWPARAM(100, CBN_SELCHANGE), (LPARAM)mode);
  CHECK(set_text(app_id, L"123456789012345678"));
  SendMessageW(app, WM_COMMAND, 110, 0);
  CHECK(wait_text(status, L"Link copied"));
  std::string uri = clipboard_url(app);
  CHECK(uri.find("https://discord.com/oauth2/authorize?") == 0);
  size_t s = uri.find("&state="), c = uri.find("&code_challenge=");
  CHECK(s != std::string::npos && c != std::string::npos);
  std::string state = uri.substr(s + 7, 43), challenge = uri.substr(c + 16, 43);
  CHECK(state.size() == 43 && challenge.size() == 43 && state != challenge);
  CHECK(set_text(
      key, L"http://127.0.0.1:48731/oauth2/callback?state=wrong&code=fixture"));
  SendMessageW(app, WM_COMMAND, 104, 0);
  CHECK(wait_text(status, L"Paste the full callback URL"));
  CHECK(test_callback("?code=fixture_" + challenge + "&state=" + state +
                      "&iss=https%3A%2F%2Fdiscord.com"));
  CHECK(wait_text(chat, L"Signed in to your Discord account"));
  CHECK(wait_text(status, L"Discord sign-in renewed"));
  CHECK(SendMessageW(servers, LB_GETCOUNT, 0, 0) == 1);
  CHECK(!IsWindowEnabled(compose));
  SendMessageW(servers, LB_SETCURSEL, 0, 0);
  SendMessageW(app, WM_COMMAND, MAKEWPARAM(120, LBN_SELCHANGE),
               (LPARAM)servers);
  CHECK(contains(GetDlgItem(app, 143), L"Fixture Guild"));
  SendMessageW(app, WM_COMMAND, 106, 0);
  CHECK(wait_text(status, L"Disconnected"));
  // Complete a new request using only the manual callback field.
  SendMessageW(app, WM_COMMAND, 110, 0);
  CHECK(wait_text(status, L"Link copied"));
  uri = clipboard_url(app);
  s = uri.find("&state=");
  c = uri.find("&code_challenge=");
  CHECK(s != std::string::npos && c != std::string::npos);
  std::string manual = std::string(RC_OAUTH_REDIRECT) +
                       "?state=" + uri.substr(s + 7, 43) + "&code=fixture_" +
                       uri.substr(c + 16, 43);
  wchar_t callback[1024];
  CHECK(MultiByteToWideChar(CP_UTF8, 0, manual.c_str(), -1, callback, 1024));
  CHECK(set_text(key, callback));
  SendMessageW(app, WM_COMMAND, 104, 0);
  CHECK(wait_text(status, L"Discord sign-in renewed"));
  SendMessageW(app, WM_COMMAND, 106, 0);
  CHECK(wait_text(status, L"Disconnected"));
  std::puts("OAuth UI: rejected token, paste sign-in, PKCE callback, refresh, "
            "scope and sign-out passed");
  return 0;
}

int main(int argc, char **argv) {
  bool oauth = argc == 4 && std::strcmp(argv[1], "--oauth") == 0;
  bool preview = argc == 2 && std::strcmp(argv[1], "--preview") == 0;
  Child child;
  STARTUPINFOW startup = {};
  startup.cb = sizeof startup;
  wchar_t command[1024];
  if (oauth) {
    wchar_t port[16], ca[512];
    CHECK(MultiByteToWideChar(CP_ACP, 0, argv[2], -1, port, 16));
    CHECK(MultiByteToWideChar(CP_ACP, 0, argv[3], -1, ca, 512));
    int count = _snwprintf(
        command, 1024,
        L"build\\tests\\oauth-fixture.exe --oauth-fixture %ls \"%ls\"", port,
        ca);
    CHECK(count > 0 && count < 1024);
  } else {
    std::wcscpy(command, preview ? L"preview\\RetroCord-Offline-Preview.exe"
                                 : L"dist\\release\\RetroCord.exe");
  }
  CHECK(CreateProcessW(0, command, 0, 0, FALSE, 0, 0, 0, &startup,
                       &child.process));
  CHECK(WaitForInputIdle(child.process.hProcess, 10000) == 0);
  DWORD begin = GetTickCount();
  while (!child.window && GetTickCount() - begin < 10000) {
    EnumWindows(find_window, (LPARAM)&child);
    Sleep(20);
  }
  CHECK(child.window);
  HWND app = child.window, chat = GetDlgItem(app, 107),
       compose = GetDlgItem(app, 108), status = GetDlgItem(app, 112);
  CHECK(chat && compose && status);
  RECT r;
  CHECK(GetWindowRect(app, &r));
  if (preview) {
    CHECK(r.right - r.left == 640 && r.bottom - r.top == 480);
  } else {
    LONG style = GetWindowLongW(app, GWL_STYLE);
    CHECK((style & (WS_THICKFRAME | WS_MAXIMIZEBOX)) ==
          (WS_THICKFRAME | WS_MAXIMIZEBOX));
    CHECK(resize(app, 640, 480));
  }
  if (oauth) {
    CHECK(resize(app, 460, 360));
    CHECK(fits(app, GetDlgItem(app, 100)) && fits(app, GetDlgItem(app, 104)));
    CHECK(account_modes(app) == 0);
    PostMessageW(app, WM_CLOSE, 0, 0);
    CHECK(WaitForSingleObject(child.process.hProcess, 5000) == WAIT_OBJECT_0);
    child.window = 0;
    std::string log = diagnostic_log(child.process.dwProcessId);
    CHECK(log.find("GET User identity: HTTP 401") != std::string::npos);
    CHECK(log.find("Discord rejected the session cookie (HTTP 401)") !=
          std::string::npos);
    CHECK(log.find("GET User identity: HTTP 200") != std::string::npos);
    CHECK(log.find("Connected in Session token (cookie) mode") !=
          std::string::npos);
    CHECK(log.find("GET OAuth authorization: HTTP 401") != std::string::npos);
    CHECK(log.find("Connect: authentication rejected") != std::string::npos);
    CHECK(log.find("Browser callback accepted") != std::string::npos);
    CHECK(log.find("POST OAuth token exchange: HTTP 200") != std::string::npos);
    CHECK(log.find("Refresh sign-in: completed") != std::string::npos);
    CHECK(log.find("RetroCord exited") != std::string::npos);
    CHECK(log.find("fixture.rejected-cookie") == std::string::npos);
    CHECK(log.find("fixture.accepted-cookie") == std::string::npos);
    CHECK(log.find("FixtureSession") == std::string::npos);
    CHECK(log.find("fixture.invalid-token") == std::string::npos);
    CHECK(log.find("fixture.pasted+token/=") == std::string::npos);
    CHECK(log.find("fixture_") == std::string::npos);
    CHECK(log.find("FixtureAccount") == std::string::npos);
    CHECK(log.find("Fixture Guild") == std::string::npos);
    CHECK(log.find("123456789012345678") == std::string::npos);
    CHECK(log.find("Authorization:") == std::string::npos);
    CHECK(log.find("code=") == std::string::npos);
    std::puts("Diagnostics: OAuth status and lifecycle logged without secrets");
    return 0;
  }
  CHECK(!IsWindowEnabled(compose));
  SendMessageW(app, WM_COMMAND, 104, 0);
  CHECK(wait_text(status, L"Offline demo connected"));
  CHECK(IsWindowEnabled(compose));
  if (!preview) {
    HWND servers = GetDlgItem(app, 120), channels = GetDlgItem(app, 121),
         members = GetDlgItem(app, 122);
    CHECK(IsWindowVisible(servers) && IsWindowVisible(channels));
    CHECK(SendMessageW(servers, LB_GETCOUNT, 0, 0) == 2);
    CHECK(SendMessageW(channels, LB_GETCOUNT, 0, 0) == 4);
    SendMessageW(channels, LB_SETCURSEL, 1, 0);
    SendMessageW(app, WM_COMMAND, MAKEWPARAM(121, LBN_SELCHANGE),
                 (LPARAM)channels);
    CHECK(SendMessageW(channels, LB_GETCOUNT, 0, 0) == 2);
    SendMessageW(app, WM_COMMAND, MAKEWPARAM(121, LBN_SELCHANGE),
                 (LPARAM)channels);
    CHECK(SendMessageW(channels, LB_GETCOUNT, 0, 0) == 4);
    SendMessageW(app, WM_COMMAND, 301, 0);
    CHECK(IsWindowVisible(members));
    CHECK(SendMessageW(members, LB_GETCOUNT, 0, 0) == 2);
    SendMessageW(app, WM_COMMAND, 300, 0);
    CHECK(!IsWindowVisible(channels));
    SendMessageW(app, WM_COMMAND, 300, 0);
    CHECK(IsWindowVisible(channels));
    SendMessageW(app, WM_COMMAND, 310, 0);
    SendMessageW(app, WM_COMMAND, 312, 0);
    SendMessageW(app, WM_COMMAND, 311, 0);
    SendMessageW(app, WM_COMMAND, 322, 0);
    SendMessageW(app, WM_COMMAND, 320, 0);
    CHECK(resize_chat(app, chat, compose) == 0);
    std::puts("Native UI: server/channel/member panels, 640x480 sidebar "
              "toggles and theme/font commands passed");
  }
  const wchar_t *message = L"RetroCord offline Unicode \u03b1\u03b2 test";
  CHECK(set_text(compose, message));
  SendMessageW(app, WM_COMMAND, 109, 0);
  CHECK(wait_text(chat, message));
  CHECK(wait_text(status, L"Offline demo connected"));
  CHECK(SendMessageW(compose, WM_GETTEXTLENGTH, 0, 0) == 0);
  SendMessageW(app, WM_COMMAND, 106, 0);
  CHECK(wait_text(status, L"Disconnected"));
  CHECK(!IsWindowEnabled(compose));
  if (!preview) {
    HWND mode = GetDlgItem(app, 100), key = GetDlgItem(app, 103);
    SendMessageW(mode, CB_SETCURSEL, 1, 0);
    SendMessageW(app, WM_COMMAND, MAKEWPARAM(100, CBN_SELCHANGE), (LPARAM)mode);
    CHECK(set_text(key, L"test.invalid.no-secret"));
    CHECK(set_text(GetDlgItem(app, 102), L"invalid channel"));
    SendMessageW(app, WM_COMMAND, 104, 0);
    CHECK(wait_text(status, L"Enter an official bot token"));
    CHECK(SendMessageW(key, WM_GETTEXTLENGTH, 0, 0) == 0);
  }
  PostMessageW(app, WM_CLOSE, 0, 0);
  CHECK(WaitForSingleObject(child.process.hProcess, 5000) == WAIT_OBJECT_0);
  child.window = 0;
  DWORD code = 1;
  GetExitCodeProcess(child.process.hProcess, &code);
  CHECK(code == 0);
  std::printf("%s: ", preview ? "Freestanding preview" : "Release candidate");
  std::puts("Native UI: 640x480, offline connect/send Unicode/disconnect "
            "and close passed");
  if (!preview) {
    std::string log = diagnostic_log(child.process.dwProcessId);
    CHECK(log.find("Connected in Offline demo mode") != std::string::npos);
    CHECK(log.find("Send message: completed") != std::string::npos);
    CHECK(log.find("Enter an official bot token") != std::string::npos);
    CHECK(log.find("test.invalid.no-secret") == std::string::npos);
    CHECK(log.find("RetroCord offline Unicode") == std::string::npos);
    std::puts("Native UI: rejected credential clearing passed");
    std::puts("Diagnostics: actions logged without draft text or credentials");
  }
  return 0;
}
