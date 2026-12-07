#include "core.hpp"
#ifdef RC_WOLFSSL
#include <process.h>
#endif
static HWND testbtn, mainw, mode, hostlabel, hostedit, chlabel, chedit,
    keylabel, keyedit, login, refresh, olderbtn, logout, chat, compose, sendbtn,
    status;
static HINSTANCE inst;
static bool connected = false, busy = false, closing = false;
static HANDLE worker_thread = 0;
static int selected = 0, active = 0, job = 0;
static bool success = false;
static char token[256], channel[32], message[8192];
static W demo[65536], temp[8200];
static HWND ctl(PCW cls, PCW text, DWORD style, int id, DWORD ex = 0) {
  HWND h = CreateWindowExW(ex, cls, text, 0x50000000 | style, 0, 0, 1, 1, mainw,
                           (HMENU)(WPARAM)id, inst, 0);
  SendMessageW(h, 0x0030, (WPARAM)GetStockObject(17), 1);
  return h;
}
static void place(HWND h, int x, int y, int w, int hgt) {
  MoveWindow(h, x, y, w > 1 ? w : 1, hgt > 1 ? hgt : 1, 1);
}
static void layout() {
  RECT r;
  GetClientRect(mainw, &r);
  int w = r.right, h = r.bottom;
  place(mode, 12, 12, 230, 110);
  place(hostlabel, 12, 46, 130, 20);
  place(hostedit, 146, 43, w - 158, 23);
  place(chlabel, 12, 75, 130, 20);
  place(chedit, 146, 72, w - 158, 23);
  place(keylabel, 12, 104, 130, 20);
  place(keyedit, 146, 101, w - 158, 23);
  int bw = (w - 72) / 5;
  place(login, 12, 132, bw, 27);
  place(refresh, 24 + bw, 132, bw, 27);
  place(olderbtn, 36 + 2 * bw, 132, bw, 27);
  place(logout, 48 + 3 * bw, 132, bw, 27);
  place(testbtn, 60 + 4 * bw, 132, bw, 27);
  place(chat, 12, 168, w - 24, h - 268);
  place(compose, 12, h - 91, w - 112, 58);
  place(sendbtn, w - 92, h - 91, 80, 58);
  place(status, 12, h - 26, w - 24, 20);
}
static void controls() {
  bool live = connected && !busy;
  EnableWindow(mode, !connected && !busy);
  EnableWindow(hostedit, 0);
  EnableWindow(chedit, !connected && !busy && selected == 1);
  EnableWindow(keyedit, !connected && !busy && selected != 0);
  EnableWindow(login, !connected && !busy);
  EnableWindow(refresh, live);
  EnableWindow(olderbtn, live && active == 1 && oldest[0]);
  EnableWindow(logout, live || busy);
  SetWindowTextW(logout, busy ? L"Cancel" : L"Disconnect");
  EnableWindow(compose, live);
  EnableWindow(sendbtn, live);
  EnableWindow(testbtn, !busy && !connected && selected == 1);
}
static void setmode() {
  selected = (int)SendMessageW(mode, 0x0147, 0, 0);
  SetWindowTextW(keylabel, selected == 1 ? L"Discord bot token"
                                         : L"Bot token (unused in demo)");
  SetWindowTextW(status,
                 selected == 0 ? L"Offline demo - no Internet required."
                 : selected == 1
                     ? L"Direct Winsock / wolfSSL TLS 1.2. Official bots only."
                     : L"Offline demo.");
  SetWindowTextW(keyedit, L"");
  controls();
}
static DWORD CALL worker(void *) {
  success = false;
  authfailed = false;
  if (active == 0) {
    if (job == 3) {
      if (wl(demo) > 55000)
        wc(demo, L"Demo history cleared.\r\n\r\n", 65536);
      toW(message, temp, 8200);
      wa(demo, L"You (offline)\r\n", 65536);
      wa(demo, temp, 65536);
      wa(demo, L"\r\n\r\n", 65536);
    }
    wc(result, demo, 65536);
    success = true;
  } else {
    if (job == 1) {
      success = verify(token, channel) && history(token, channel);
    } else if (job == 2)
      success = history(token, channel);
    else if (job == 3)
      success = sendmsg(token, channel, message);
    else if (job == 5)
      success = history(token, channel, true);
    else {
      success = discord("/api/v10/gateway", "", 0);
      if (success)
        err(L"DNS / TCP / TLS 1.2 / certificate / hostname / HTTPS: OK");
    }
  }
  wipe(message, sizeof message);
  PostMessageW(mainw, 0x8001, 0, 0);
  return 0;
}
#ifdef RC_WOLFSSL
static unsigned CALL worker_entry(void *p) { return (unsigned)worker(p); }
#endif
static void startjob(int j) {
#ifdef RC_WOLFSSL
  rc_reset_cancel();
#endif
  job = j;
  busy = true;
  controls();
  SetWindowTextW(status, L"Working... ");
#ifdef RC_WOLFSSL
  worker_thread = (HANDLE)_beginthreadex(0, 0, worker_entry, 0, 0, 0);
#else
  worker_thread = CreateThread(0, 0, worker, 0, 0, 0);
#endif
  if (!worker_thread) {
    busy = false;
    controls();
    SetWindowTextW(status, L"Could not start worker.");
  }
}
static void readedit(HWND h, char *out, int cap) {
  out[0] = 0;
  GetWindowTextW(h, temp, 8200);
  to8(temp, out, cap);
  wipe(temp, sizeof temp);
}
static void connectui() {
  active = selected;
  if (active == 1) {
    readedit(chedit, channel, sizeof channel);
    readedit(keyedit, token, sizeof token);
    SetWindowTextW(keyedit, L"");
    if (!secretok(token) || !idok(channel)) {
      SetWindowTextW(status, L"Enter an official bot token and channel ID.");
      wipe(token, sizeof token);
      return;
    }
  }
  SetWindowTextW(keyedit, L"");
  startjob(1);
}
static LRESULT CALL wnd(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
  case 1:
    mainw = h;
    mode = ctl(L"COMBOBOX", L"", 0x0003 | 0x00200000, 100);
    SendMessageW(mode, 0x0143, 0, (LPARAM)L"Offline demo");
#ifdef RC_WOLFSSL
    SendMessageW(mode, 0x0143, 0, (LPARAM)L"Direct bot (wolfSSL TLS 1.2)");
#endif
    SendMessageW(mode, 0x014e, 0, 0);
    hostlabel = ctl(L"STATIC", L"Network transport", 0, 0);
    hostedit =
        ctl(L"EDIT", L"Winsock + wolfSSL", 0x0080 | 0x00010000, 101, 0x200);
    chlabel = ctl(L"STATIC", L"Discord channel ID", 0, 0);
    chedit = ctl(L"EDIT", L"", 0x0080 | 0x00010000, 102, 0x200);
    keylabel = ctl(L"STATIC", L"Bot token (unused in demo)", 0, 0);
    keyedit = ctl(L"EDIT", L"", 0x0080 | 0x0020 | 0x00010000, 103, 0x200);
    SendMessageW(hostedit, 0x00c5, 63, 0);
    SendMessageW(chedit, 0x00c5, 25, 0);
    SendMessageW(keyedit, 0x00c5, 200, 0);
    login = ctl(L"BUTTON", L"Connect", 0x00010000, 104);
    refresh = ctl(L"BUTTON", L"Latest", 0x00010000, 105);
    olderbtn = ctl(L"BUTTON", L"Older", 0x00010000, 111);
    logout = ctl(L"BUTTON", L"Disconnect", 0x00010000, 106);
    testbtn = ctl(L"BUTTON", L"Test TLS", 0x00010000, 110);
    chat =
        ctl(L"EDIT",
            L"RetroCord TLS 0.2\r\nChoose a connection mode and click Connect.",
            0x0004 | 0x0040 | 0x0800 | 0x00200000 | 0x00010000, 107, 0x200);
    SendMessageW(chat, 0x00c5, 65535, 0);
    compose =
        ctl(L"EDIT", L"", 0x0004 | 0x0040 | 0x1000 | 0x00200000 | 0x00010000,
            108, 0x200);
    SendMessageW(compose, 0x00c5, 2000, 0);
    sendbtn = ctl(L"BUTTON", L"Send", 0x00010000, 109);
    status = ctl(L"STATIC", L"", 0, 112);
    wc(demo,
       L"RetroCord\r\nOffline demo. Messages stay in memory and are not sent "
       L"to Discord.\r\n\r\n",
       65536);
    setmode();
    layout();
    return 0;
  case 5:
    layout();
    return 0;
  case 0x24: { // MINMAXINFO: minimum tracking size
    LONG *p = (LONG *)l;
    p[6] = 460;
    p[7] = 400;
    return 0;
  }
  case 0x111: {
    int id = w & 0xffff, notify = (w >> 16) & 0xffff;
    if (id == 106 && notify == 0 && busy) {
#ifdef RC_WOLFSSL
      rc_cancel();
#endif
      SetWindowTextW(status, L"Cancelling... DNS may need to finish first.");
      return 0;
    }
    if (id == 100 && notify == 1 && !connected && !busy)
      setmode();
    else if (notify == 0 && !busy) {
      if (id == 110 && !connected && selected == 1) {
        active = 1;
        startjob(4);
      } else if (id == 104 && !connected)
        connectui();
      else if (id == 105 && connected)
        startjob(2);
      else if (id == 111 && connected && active == 1)
        startjob(5);
      else if (id == 106 && connected) {
        connected = false;
        wipe(token, sizeof token);
        SetWindowTextW(chat, L"Disconnected.");
        SetWindowTextW(compose, L"");
        SetWindowTextW(status, L"Disconnected. Choose a mode to reconnect.");
        controls();
      } else if (id == 109 && connected) {
        readedit(compose, message, sizeof message);
        if (message[0])
          startjob(3);
      }
    }
    return 0;
  }
  case 0x8001:
    if (worker_thread) {
      WaitForSingleObject(worker_thread, 0xffffffff);
      CloseHandle(worker_thread);
      worker_thread = 0;
    }
    busy = false;
    if (closing) {
      DestroyWindow(h);
      return 0;
    }
    if (authfailed) {
      connected = false;
      wipe(token, sizeof token);
      SetWindowTextW(compose, L"");
    }
    if (job == 4) {
      SetWindowTextW(status, result);
      MessageBoxW(h, result, L"TLS test", success ? 0x40 : 0x30);
      controls();
      return 0;
    }
    if (success) {
      if (job == 1)
        connected = true;
      if (job != 3 || active == 0) {
        SetWindowTextW(chat, result);
        SendMessageW(chat, 0x00b1, (WPARAM)-1, -1);
        SendMessageW(chat, 0x00b7, 0, 0);
      }
      if (job == 3)
        SetWindowTextW(compose, L"");
      SetWindowTextW(
          status, job == 3 && active != 0 ? L"Sent as bot. Click Latest."
                  : active == 0           ? L"Offline demo connected."
                                : L"Connected as bot. Load Latest manually.");
      if (active == 1 && job != 3) {
        W label[512];
        wc(label, L"Bot: ", 512);
        wa(label, account, 512);
        wa(label, L". Latest / Older loads 20 messages.", 512);
        SetWindowTextW(status, label);
      }
    } else {
      if (job == 1) {
        connected = false;
        wipe(token, sizeof token);
      }
      SetWindowTextW(status, result);
      MessageBoxW(h, result, L"RetroCord", 0x30);
    }
    controls();
    return 0;
  case 0x10:
    if (busy) {
      closing = true;
#ifdef RC_WOLFSSL
      rc_cancel();
#endif
      EnableWindow(mainw, 0);
      SetWindowTextW(
          status, L"Closing when the worker finishes (DNS may take longer).");
      return 0;
    }
    break;
  case 2:
    wipe(token, sizeof token);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
#ifdef RC_WOLFSSL
int main(int argc, char **argv) {
  if (argc == 2 && eq(argv[1], "--self-test"))
    return rc_crypto_selftest();
#else
extern "C" void CALL start() {
#endif
  inst = GetModuleHandleW(0);
  if (!sockinit()) {
    MessageBoxW(0, L"Winsock 2 is unavailable.", L"RetroCord", 0x10);
    ExitProcess(1);
  }
  WNDCLASSW c = {};
  c.lpfnWndProc = wnd;
  c.hInstance = inst;
  c.hCursor = LoadCursorW(0, (PCW)32512);
  c.hbrBackground = (HBRUSH)16;
  c.lpszClassName = L"RetroCordTLS01";
  if (!RegisterClassW(&c))
    ExitProcess(2);
  HWND h = CreateWindowExW(0, c.lpszClassName,
                           L"RetroCord TLS 0.2 - Native C++", 0x00cf0000,
                           0x80000000, 0x80000000, 640, 480, 0, 0, inst, 0);
  if (!h)
    ExitProcess(3);
  ShowWindow(h, 5);
  UpdateWindow(h);
  MSG m;
  while (GetMessageW(&m, 0, 0, 0) > 0) {
    if (!IsDialogMessageW(h, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
  WSACleanup();
  ExitProcess(0);
}
