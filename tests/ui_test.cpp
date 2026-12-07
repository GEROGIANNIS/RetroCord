#define WIN32_LEAN_AND_MEAN
#include <windows.h>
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
static bool contains(HWND control, const wchar_t *expected) {
  wchar_t text[8192];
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
int main(int argc, char **argv) {
  bool preview = argc == 2 && std::strcmp(argv[1], "--preview") == 0;
  Child child;
  STARTUPINFOW startup = {};
  startup.cb = sizeof startup;
  wchar_t command[260];
  std::wcscpy(command, preview ? L"preview\\RetroCord-Offline-Preview.exe"
                               : L"dist\\release\\RetroCord.exe");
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
  GetWindowRect(app, &r);
  CHECK(r.right - r.left == 640 && r.bottom - r.top == 480);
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
    std::puts("Native UI: server/channel/member panels, 640x480 sidebar "
              "toggles and theme/font commands passed");
  }
  const wchar_t *message = L"RetroCord offline Unicode \u03b1\u03b2 test";
  SetWindowTextW(compose, message);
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
    SetWindowTextW(key, L"test.invalid.no-secret");
    SetWindowTextW(GetDlgItem(app, 102), L"invalid channel");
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
  if (!preview)
    std::puts("Native UI: rejected credential clearing passed");
  return 0;
}
