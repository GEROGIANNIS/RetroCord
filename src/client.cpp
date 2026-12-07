#define UNICODE
#define _UNICODE
#include "files.hpp"
#include <commdlg.h>
#include <shellapi.h>
#include "gateway.hpp"
#include <process.h>
#include <windowsx.h>
// The production UI uses XP SDK controls. The separately built freestanding
// preview retains the small original demo, without linking a C++ runtime.
static HWND mainw, mode, chedit, keyedit, login, refresh, olderbtn, logout,
    chat, compose, sendbtn, status, testbtn, serverlist, channellist,
    memberlist, serverlabel, channellabel, memberlabel, heading, topic,
    accountlabel, actionbar, reactionedit, actionlabel, gateway_label;
static HINSTANCE inst;
static HFONT font, textfont;
static HBRUSH bgbrush, fieldbrush;
static COLORREF bg, fg, fieldbg;
static bool connected, busy, closing, success,
    show_servers = true, show_members = false, channel_ready, editing,
    thread_view, request_threads, historical, content_intent, modal_action,
    restart_gateway;
static HANDLE worker_thread;
static int selected, active, job, theme = 1, fontpoints = 10, serverwidth = 110,
                                  channelwidth = 145, splitdrag,
                                  channel_rows[501], selected_message = -1;
static char token[256], channel[32], guild[32], message[8192], target[32],
    reply_to[32], emoji[512] = "\xF0\x9F\x91\x8D", reaction[512], action_id[32],
                  channel_guild[32];
static W file_path[MAX_PATH];
static char file_url[2048];
static char unread_channels[128][32];
static unsigned unread_cursor;
static W demo[65536], temp[8200], saved_history[65536];
static const UINT DONE = WM_APP + 1, GATEWAY = WM_APP + 2,
                  TRANSFER = WM_APP + 3;
static RcGateway gateway;
static DWORD typing_started;
static void handle_gateway();
static void disconnectui();
static void layout();
static void controls();
static HWND ctl(PCW cls, PCW text, DWORD style, int id, DWORD ex = 0) {
  HWND h = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0,
                           1, 1, mainw, (HMENU)(INT_PTR)id, inst, 0);
  SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
  return h;
}
static HWND button(PCW text, int id) {
  return ctl(L"BUTTON", text, WS_TABSTOP | BS_OWNERDRAW, id);
}
static void place(HWND h, int x, int y, int w, int height) {
  MoveWindow(h, x, y, w > 1 ? w : 1, height > 1 ? height : 1, TRUE);
}
static void status_text(PCW text) { SetWindowTextW(status, text); }
static BOOL CALLBACK apply_font(HWND h, LPARAM) {
  SendMessageW(h, WM_SETFONT,
               (WPARAM)((h == chat || h == compose) ? textfont : font), TRUE);
  return TRUE;
}
static void colors() {
  if (bgbrush)
    DeleteObject(bgbrush);
  if (fieldbrush)
    DeleteObject(fieldbrush);
  bg = theme == 1   ? RGB(39, 42, 48)
       : theme == 2 ? RGB(241, 243, 247)
                    : GetSysColor(COLOR_BTNFACE);
  fieldbg = theme == 1   ? RGB(50, 54, 62)
            : theme == 2 ? RGB(255, 255, 255)
                         : GetSysColor(COLOR_WINDOW);
  fg = theme == 1 ? RGB(235, 237, 240) : GetSysColor(COLOR_WINDOWTEXT);
  bgbrush = CreateSolidBrush(bg);
  fieldbrush = CreateSolidBrush(fieldbg);
  InvalidateRect(mainw, 0, TRUE);
  EnumChildWindows(mainw, apply_font, 0);
  RedrawWindow(mainw, 0, 0, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
}
static HFONT make_font(int points, int dpi) {
  return CreateFontW(-MulDiv(points, dpi ? dpi : 96, 72), 0, 0, 0, FW_NORMAL,
                     FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                     CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH,
                     L"Tahoma");
}

static void setfont() {
  HDC dc = GetDC(mainw);
  int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
  if (dc)
    ReleaseDC(mainw, dc);
  if (!font)
    font = make_font(10, dpi);
  HFONT old = textfont;
  textfont = make_font(fontpoints, dpi);
  if (chat)
    SendMessageW(chat, WM_SETFONT, (WPARAM)textfont, TRUE);
  if (compose)
    SendMessageW(compose, WM_SETFONT, (WPARAM)textfont, TRUE);
  if (old)
    DeleteObject(old);
}
static void layout() {
  RECT r;
  GetClientRect(mainw, &r);
  int w = r.right, h = r.bottom;
  bool logged = connected;
  int top = logged ? 39 : 100;
  ShowWindow(chedit, !logged);
  ShowWindow(keyedit, !logged);
  ShowWindow(GetDlgItem(mainw, 170), !logged);
  ShowWindow(GetDlgItem(mainw, 171), !logged);
  ShowWindow(mode, !logged);
  ShowWindow(login, !logged);
  ShowWindow(testbtn, !logged);
  ShowWindow(logout, logged || busy);
  place(mode, 8, 8, 210, 100);
  place(login, 224, 8, 80, 26);
  place(testbtn, 310, 8, 80, 26);
  place(logout, w - 100, 8, 92, 26);
  place(GetDlgItem(mainw, 170), 8, 43, 104, 22);
  place(chedit, 112, 40, w - 124, 24);
  place(GetDlgItem(mainw, 171), 8, 73, 104, 22);
  place(keyedit, 112, 70, w - 124, 24);
  place(accountlabel, 8, 8, (w - 112) / 2, 26);
  place(gateway_label, (w - 112) / 2 + 14, 8, (w - 122) / 2, 26);
  ShowWindow(gateway_label, logged && active == 1);
  ShowWindow(accountlabel, logged);
  int mw = show_members ? 130 : 0;
  bool sidebars = show_servers && w - mw >= 470;
  int sw = sidebars ? serverwidth : 0, cw = sidebars ? channelwidth : 0;
  if (sw + cw > w - mw - 260) {
    sw = 86;
    cw = 110;
  }
  int x = sidebars ? sw + cw + 20 : 8, right = w - mw - 8;
  place(serverlabel, 8, top, sw, 21);
  place(serverlist, 8, top + 24, sw, h - top - 84);
  place(channellabel, sw + 14, top, cw, 21);
  place(channellist, sw + 14, top + 24, cw, h - top - 84);
  ShowWindow(serverlabel, sidebars);
  ShowWindow(serverlist, sidebars);
  ShowWindow(channellabel, sidebars);
  ShowWindow(channellist, sidebars);
  place(GetDlgItem(mainw, 125), 8, h - 53, sw, 24);
  ShowWindow(GetDlgItem(mainw, 125), sidebars);
  place(GetDlgItem(mainw, 126), sw + 14, h - 53, cw, 24);
  ShowWindow(GetDlgItem(mainw, 126), sidebars);
  place(heading, x, top, right - x, 22);
  place(topic, x, top + 24, right - x, 20);
  place(refresh, x, top + 46, 65, 25);
  place(olderbtn, x + 69, top + 46, 65, 25);
  place(actionbar, x + 138, top + 46, right - x - 138, 200);
  place(chat, x, top + 77, right - x, h - top - 210);
  place(actionlabel, x, h - 127, right - x, 20);
  place(compose, x, h - 105, right - x - 69, 70);
  place(sendbtn, right - 65, h - 105, 65, 70);
  place(memberlabel, w - mw, top, mw - 8, 21);
  place(memberlist, w - mw, top + 24, mw - 8, h - top - 84);
  place(GetDlgItem(mainw, 127), w - mw, h - 53, mw - 8, 24);
  ShowWindow(memberlabel, mw != 0);
  ShowWindow(memberlist, mw != 0);
  ShowWindow(GetDlgItem(mainw, 127), mw != 0);
  place(status, 8, h - 25, w - 16, 20);
}
static void controls() {
  bool live = connected && !busy, chatlive = live && channel_ready;
  if (!busy)
    EnableWindow(mode, !connected);
  EnableWindow(chedit, !connected && !busy && selected == 1);
  EnableWindow(keyedit, !connected && !busy && selected == 1);
  EnableWindow(login, !connected && !busy);
  EnableWindow(testbtn, !connected && !busy && selected == 1);
  EnableWindow(logout, connected || busy);
  SetWindowTextW(logout, busy ? L"Cancel" : L"Disconnect");
  EnableWindow(refresh, chatlive);
  EnableWindow(olderbtn, chatlive && active == 1 && oldest[0] && !pins_page);
  EnableWindow(compose, chatlive);
  EnableWindow(sendbtn, chatlive);
  EnableWindow(serverlist, live);
  EnableWindow(channellist, live);
  EnableWindow(memberlist, live);
  EnableWindow(actionbar, chatlive);
  EnableWindow(GetDlgItem(mainw, 125), live && active == 1);
  EnableWindow(GetDlgItem(mainw, 126), live && active == 1 && guild[0]);
  EnableWindow(GetDlgItem(mainw, 127), live && active == 1 && guild[0]);
}
static void readedit(HWND h, char *out, int cap) {
  GetWindowTextW(h, temp, 8200);
  to8(temp, out, cap);
  wipe(temp, sizeof temp);
}
static void clear_action() {
  reply_to[0] = target[0] = 0;
  editing = false;
  selected_message = -1;
  SetWindowTextW(
      actionlabel,
      L"Ctrl+Enter: send   |   Right-click history: message actions");
  SetWindowTextW(sendbtn, L"Send");
}
static void display_history(bool bottom = true) {
  SetWindowTextW(chat, saved_history);
  if (bottom) {
    int end = (int)SendMessageW(chat, WM_GETTEXTLENGTH, 0, 0);
    SendMessageW(chat, EM_SETSEL, end, end);
    SendMessageW(chat, EM_SCROLLCARET, 0, 0);
  }
}
static void fill_servers() {
  SendMessageW(serverlist, LB_RESETCONTENT, 0, 0);
  for (int i = 0; i < guild_count; ++i)
    SendMessageW(serverlist, LB_ADDSTRING, 0, (LPARAM)guilds[i].name);
}
static void channel_row(int i, bool indent = false) {
  W label[180] = {};
  RcChannel &c = channels[i];
  for (const auto &unread : unread_channels)
    if (eq(unread, c.id)) {
      wc(label, L"* ", 180);
      break;
    }
  if (indent)
    wa(label, L"  ", 180);
  wa(label,
     c.type == 4                    ? (c.folded ? L"+ " : L"- ")
     : text_channel(c.type)         ? L"# "
     : c.type == 2 || c.type == 13  ? L"(voice) "
     : c.type == 15 || c.type == 16 ? L"(forum) "
                                    : L"(other) ",
     180);
  wa(label, c.name, 180);
  int row = (int)SendMessageW(channellist, LB_ADDSTRING, 0, (LPARAM)label);
  if (row >= 0 && row < 501)
    channel_rows[row] = i;
}
static void fill_channels() {
  SendMessageW(channellist, LB_RESETCONTENT, 0, 0);
  bool shown[500] = {};
  for (int i = 0; i < channel_count; ++i)
    if (!channels[i].parent[0] && channels[i].type != 4) {
      channel_row(i);
      shown[i] = true;
    }
  for (int i = 0; i < channel_count; ++i)
    if (channels[i].type == 4) {
      channel_row(i);
      shown[i] = true;
      for (int j = 0; j < channel_count; ++j)
        if (!shown[j] && channels[j].type != 4 &&
            eq(channels[j].parent, channels[i].id)) {
          if (!channels[i].folded)
            channel_row(j, true);
          shown[j] = true;
        }
    }
  for (int i = 0; i < channel_count; ++i)
    if (!shown[i])
      channel_row(i);
}
static void update_channel_rows() {
  int selection = (int)SendMessageW(channellist, LB_GETCURSEL, 0, 0);
  int top = (int)SendMessageW(channellist, LB_GETTOPINDEX, 0, 0);
  SendMessageW(channellist, WM_SETREDRAW, FALSE, 0);
  fill_channels();
  SendMessageW(channellist, LB_SETCURSEL, selection, 0);
  SendMessageW(channellist, LB_SETTOPINDEX, top, 0);
  SendMessageW(channellist, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(channellist, 0, TRUE);
}

static bool mark_unread(PC id) {
  for (const auto &unread : unread_channels)
    if (eq(unread, id))
      return false;
  cp(unread_channels[unread_cursor++ % 128], id, 32);
  return true;
}

static void clear_unread(PC id) {
  for (auto &unread : unread_channels)
    if (eq(unread, id))
      unread[0] = 0;
}

struct HistoryAnchor {
  char id[32];
  int offset;
  HistoryAnchor(int position) : id(), offset(0) {
    for (int i = 0; i < message_count; ++i)
      if (position >= messages[i].start && position < messages[i].end) {
        cp(id, messages[i].id, 32);
        offset = position - messages[i].start;
        break;
      }
  }
  int position() const {
    int index = message_index(id);
    if (index < 0)
      return 0;
    const RcMessage &m = messages[index];
    return m.start + (offset < m.end - m.start ? offset : 0);
  }
};

static void handle_gateway() {
  if (busy || closing || !connected || active != 1 || modal_action)
    return;
  std::string state = gateway.state();
  if (state == "Gateway rejected the bot token.") {
    disconnectui();
    status_text(L"Discord Gateway rejected the bot token.");
    return;
  }
  W label[256];
  toW(state.c_str(), label, 256);
  if (GetTickCount() - typing_started >= 8000 || !typing_started)
    SetWindowTextW(gateway_label, label);

  SCROLLINFO scroll = {sizeof scroll, SIF_POS | SIF_RANGE | SIF_PAGE};
  bool at_bottom = !GetScrollInfo(chat, SB_VERT, &scroll) ||
                   scroll.nPos + (int)scroll.nPage > scroll.nMax;
  int first_line = (int)SendMessageW(chat, EM_GETFIRSTVISIBLELINE, 0, 0);
  HistoryAnchor top((int)SendMessageW(chat, EM_LINEINDEX, first_line, 0));
  DWORD a = 0, b = 0;
  SendMessageW(chat, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
  HistoryAnchor selection_start(a), selection_end(b);
  bool changed = false, channel_changed = false, pending = gateway.lost();
  RcGatewayEvent event;
  while (gateway.pop(event)) {
    if (event.type == "RESYNC") {
      pending = true;
      continue;
    }
    if (!jinit(event.data.c_str()))
      continue;
    char event_channel[32];
    if (!jid(field(0, "channel_id"), event_channel))
      continue;
    if (!channel_ready || !eq(channel, event_channel)) {
      if (event.type == "MESSAGE_CREATE")
        channel_changed |= mark_unread(event_channel);
      continue;
    }
    if (event.type == "TYPING_START") {
      char user[32];
      if (jid(field(0, "user_id"), user) && !eq(user, account_id)) {
        typing_started = GetTickCount();
        SetWindowTextW(gateway_label, L"Someone is typing...");
        SetTimer(mainw, 1, 8100, 0);
      }
      continue;
    }
    char id[32];
    bool has_id = jid(field(0, "id"), id);
    if (event.type == "MESSAGE_CREATE") {
      // If the user is reading an old page or selecting text, keep the page
      // stable. Latest is explicit and recovers any missed events.
      if (historical || !at_bottom || a != b) {
        pending = true;
        continue;
      }
      RcMessage incoming;
      if (parse_message(0, incoming)) {
        insert_message(incoming);
        changed = true;
      }
    } else if (event.type == "MESSAGE_DELETE" && has_id) {
      changed |= remove_message(id);
    } else if (event.type == "MESSAGE_DELETE_BULK") {
      int ids = field(0, "ids");
      if (ids >= 0 && jt[ids].type == '[')
        for (int i = ids + 1; i < jt[ids].end; i = jt[i].end)
          if (jid(i, id))
            changed |= remove_message(id);
    } else if (event.type == "MESSAGE_UPDATE" && has_id) {
      int index = message_index(id);
      if (index < 0)
        continue;
      int content = field(0, "content"), pinned = field(0, "pinned");
      if (content >= 0 && jt[content].type == '"') {
        messages[index].complete = jstr(content, messages[index].text, 4002);
        changed = true;
      }
      if (pinned >= 0) {
        if (pins_page && !jtrue(pinned))
          changed |= remove_message(id);
        else {
          messages[index].pinned = jtrue(pinned);
          changed = true;
        }
      }
      if (field(0, "attachments") >= 0 || field(0, "embeds") >= 0)
        pending = true;
    } else if (event.type == "CHANNEL_PINS_UPDATE" ||
               event.type.compare(0, 17, "MESSAGE_REACTION_") == 0) {
      pending = true;
    }
  }
  if (channel_changed)
    update_channel_rows();
  if (changed) {
    if (!historical)
      cp(oldest, message_count ? messages[0].id : "", 32);
    render_messages();
    wc(saved_history, result, 65536);
    display_history(at_bottom && a == b && !historical);
    if (!at_bottom || a != b || historical) {
      SendMessageW(chat, EM_SETSEL, selection_start.position(),
                   selection_end.position());
      int line = (int)SendMessageW(chat, EM_LINEFROMCHAR, top.position(), 0);
      SendMessageW(chat, EM_LINESCROLL, 0, line);
    }
  }
  if (pending)
    status_text(L"New activity. Choose Latest to refresh.");
}
static void fill_members() {
  SendMessageW(memberlist, LB_RESETCONTENT, 0, 0);
  for (int i = 0; i < member_count; ++i) {
    W label[150];
    wc(label, members[i].name, 150);
    if (members[i].bot)
      wa(label, L" [bot]", 150);
    SendMessageW(memberlist, LB_ADDSTRING, 0, (LPARAM)label);
  }
  SetWindowTextW(memberlabel,
                 member_more ? L"Members (page 100)" : L"Members (page)");
}
static void demo_models() {
  guild_count = 2;
  cp(guilds[0].id, "1", 32);
  wc(guilds[0].name, L"RetroCord", 128);
  cp(guilds[1].id, "2", 32);
  wc(guilds[1].name, L"Legacy Lab", 128);
  channel_count = 4;
  for (int i = 0; i < 4; ++i) {
    memset(&channels[i], 0, sizeof channels[i]);
    char num[16];
    number(num, i + 10);
    cp(channels[i].id, num, 32);
  }
  channels[0].type = 4;
  wc(channels[0].name, L"Text channels", 128);
  channels[1].type = 0;
  wc(channels[1].name, L"general", 128);
  cp(channels[1].parent, "10", 32);
  channels[2].type = 5;
  wc(channels[2].name, L"announcements", 128);
  cp(channels[2].parent, "10", 32);
  channels[3].type = 2;
  wc(channels[3].name, L"Lounge", 128);
  member_count = 2;
  wc(members[0].name, L"You (offline)", 128);
  wc(members[1].name, L"RetroCord demo", 128);
  fill_servers();
  fill_channels();
  fill_members();
  SendMessageW(serverlist, LB_SETCURSEL, 0, 0);
  SendMessageW(channellist, LB_SETCURSEL, 2, 0);
}
static void transfer_progress(size_t transferred, size_t total) {
  PostMessageW(mainw, TRANSFER, transferred, total);
}

static unsigned __stdcall worker_entry(void *) {
  success = false;
  authfailed = false;
  if (active == 0) {
    if (job == 3) {
      if (wl(demo) > 55000)
        wc(demo, L"Demo history cleared.\r\n\r\n", 65536);
      W content[8200];
      toW(message, content, 8200);
      wa(demo, L"You (offline)\r\n", 65536);
      wa(demo, content, 65536);
      wa(demo, L"\r\n\r\n", 65536);
    }
    wc(result, demo, 65536);
    success = true;
  } else
    switch (job) {
    case 1:
      success = verify_account(token) && load_guilds(token);
      break;
    case 2:
      success = load_messages(token, channel);
      break;
    case 3:
      success = message_action(token, channel, editing ? target : "",
                               editing ? "PATCH" : "POST", message,
                               reply_to[0] ? reply_to : 0);
      break;
    case 4:
      success = discord("/api/v10/gateway", "", 0);
      if (success)
        err(L"DNS / TCP / verified TLS 1.2 / HTTPS: OK");
      break;
    case 5:
      success = load_messages(token, channel, true);
      break;
    case 6:
      success = load_channels(token, guild, request_threads);
      break;
    case 7:
      success = verify_channel(token, channel, channel_guild) &&
                load_messages(token, channel);
      break;
    case 8:
      success = load_guilds(token, guild_more);
      break;
    case 9:
      success = load_members(token, guild, member_more);
      break;
    case 10:
      success = message_action(token, channel, action_id, "DELETE");
      break;
    case 11:
      success = react_message(token, channel, action_id, reaction, false);
      break;
    case 12:
      success = react_message(token, channel, action_id, reaction, true);
      break;
    case 13:
      success = load_pins(token, channel);
      break;
    case 14:
    case 15:
      success = pin_message(token, channel, action_id, job == 15);
      break;
    case 16:
      success = jump_message(token, channel, action_id);
      break;
    case 17:
      success = upload_file(token, channel, file_path, message, reply_to,
                            transfer_progress);
      break;
    case 18:
      success = download_file(file_url, file_path, transfer_progress);
      break;
    }
  if (success && active == 1 && (job == 3 || job == 17) && jinit(raw)) {
    RcMessage confirmed;
    if (parse_message(0, confirmed)) {
      if (!historical || message_index(confirmed.id) >= 0)
        insert_message(confirmed);
    }
  }
  if (success && job == 10)
    remove_message(action_id);
  wipe(message, sizeof message);
  PostMessageW(mainw, DONE, 0, 0);
  return 0;
}
static void startjob(int j) {
  rc_reset_cancel();
  job = j;
  busy = true;
  controls();
  layout();
  status_text(L"Working... ");
  worker_thread = (HANDLE)_beginthreadex(0, 0, worker_entry, 0, 0, 0);
  if (!worker_thread) {
    busy = false;
    controls();
    status_text(L"Could not start worker.");
  }
}
static void connectui() {
  active = selected;
  if (active == 1) {
    readedit(chedit, channel, 32);
    readedit(keyedit, token, 256);
    SetWindowTextW(keyedit, L"");
    if (!secretok(token) || (channel[0] && !idok(channel))) {
      status_text(L"Enter an official bot token; the optional channel ID must "
                  L"be numeric.");
      wipe(token, sizeof token);
      return;
    }
  }
  SetWindowTextW(keyedit, L"");
  startjob(1);
}
static void disconnectui() {
  gateway.stop();
  restart_gateway = false;
  KillTimer(mainw, 1);
  connected = channel_ready = historical = false;
  wipe(token, sizeof token);
  guild[0] = channel[0] = channel_guild[0] = 0;
  guild_count = channel_count = message_count = member_count = 0;
  guild_more = member_more = false;
  memset(unread_channels, 0, sizeof unread_channels);
  typing_started = 0;
  SendMessageW(serverlist, LB_RESETCONTENT, 0, 0);
  SendMessageW(channellist, LB_RESETCONTENT, 0, 0);
  SendMessageW(memberlist, LB_RESETCONTENT, 0, 0);
  clear_action();
  SetWindowTextW(chat, L"Disconnected.");
  SetWindowTextW(compose, L"");
  SetWindowTextW(heading, L"RetroCord");
  SetWindowTextW(topic, L"Choose a server and text channel.");
  status_text(L"Disconnected. Choose a mode to reconnect.");
  controls();
  layout();
}
static void copytext(PCW text) {
  size_t bytes = (wl(text) + 1) * sizeof(W);
  HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (!data)
    return;
  void *p = GlobalLock(data);
  if (!p) {
    GlobalFree(data);
    return;
  }
  memcpy(p, text, bytes);
  GlobalUnlock(data);
  if (OpenClipboard(mainw)) {
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, data))
      GlobalFree(data);
    CloseClipboard();
  } else
    GlobalFree(data);
}
static bool select_message() {
  if (active != 1 || !channel_ready || !message_count)
    return false;
  DWORD a = 0, b = 0;
  SendMessageW(chat, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
  for (int i = 0; i < message_count; ++i)
    if (a >= (DWORD)messages[i].start && a < (DWORD)messages[i].end) {
      selected_message = i;
      return true;
    }
  selected_message = message_count - 1;
  return true;
}
static bool choose_file(bool save) {
  OPENFILENAMEW dialog = {};
  dialog.lStructSize = sizeof dialog;
  dialog.hwndOwner = mainw;
  dialog.lpstrFilter = L"All files\0*.*\0";
  dialog.lpstrFile = file_path;
  dialog.nMaxFile = MAX_PATH;
  dialog.lpstrTitle =
      save ? L"Save attachment as" : L"Choose a file to send as bot";
  dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                 (save ? OFN_NOREADONLYRETURN : OFN_FILEMUSTEXIST);
  modal_action = true;
  bool ok = save ? GetSaveFileNameW(&dialog) != FALSE
                 : GetOpenFileNameW(&dialog) != FALSE;
  modal_action = false;
  return ok;
}

static void send_file() {
  if (editing) {
    status_text(L"Finish editing before sending a file.");
    return;
  }
  readedit(compose, message, sizeof message);
  startjob(17);
}

static void action(int command) {
  if (!connected || busy || active != 1 || !channel_ready || modal_action)
    return;
  if (command == 213) {
    file_path[0] = 0;
    if (choose_file(false))
      send_file();
    else
      handle_gateway();
    return;
  }
  if (command == 209) {
    startjob(13);
    return;
  }
  if (command == 205) {
    clear_action();
    SetWindowTextW(compose, L"");
    return;
  }
  if (!select_message()) {
    status_text(L"Select a message in Discord history first.");
    return;
  }
  RcMessage &m = messages[selected_message];
  if (command == 201) {
    copytext(m.text);
    status_text(L"Message text copied.");
    return;
  }
  if (command == 202) {
    if (!channel_guild[0])
      return;
    char url[180] = "https://discord.com/channels/";
    cat(url, channel_guild, 180);
    cat(url, "/", 180);
    cat(url, channel, 180);
    cat(url, "/", 180);
    cat(url, m.id, 180);
    W text[180];
    toW(url, text, 180);
    copytext(text);
    status_text(L"Message link copied.");
    return;
  }
  if (command == 200) {
    clear_action();
    cp(reply_to, m.id, 32);
    W label[256] = L"Replying to ";
    wa(label, m.name, 256);
    wa(label, L" | Actions > Cancel reply/edit", 256);
    SetWindowTextW(actionlabel, label);
    SetFocus(compose);
    return;
  }
  if (command == 203 || command == 204) {
    if (!eq(m.author, account_id)) {
      status_text(L"Edit and Delete are limited to this bot's own messages.");
      return;
    }
    if (command == 203) {
      if (!m.complete || wl(m.text) > 2000) {
        status_text(L"This message cannot fit in the 2000-character editor.");
        return;
      }
      cp(target, m.id, 32);
      editing = true;
      reply_to[0] = 0;
      SetWindowTextW(compose, m.text);
      SetWindowTextW(sendbtn, L"Save");
      SetWindowTextW(actionlabel,
                     L"Editing your message | Actions > Cancel reply/edit");
      SetFocus(compose);
    } else {
      cp(action_id, m.id, 32);
      modal_action = true;
      int answer = MessageBoxW(mainw, L"Delete this bot's selected message?",
                               L"Delete message",
                               MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
      modal_action = false;
      if (answer == IDYES)
        startjob(10);
      else
        handle_gateway();
    }
    return;
  }
  if (command == 206 || command == 207) {
    // Use an editable native child dialog instead of interpreting compose text
    // as a command or silently modifying its draft.
    if (!emoji[0]) {
      status_text(
          L"Set a reaction with Actions > Reaction emoji, then add/remove it.");
      return;
    }
    cp(action_id, m.id, 32);
    cp(reaction, emoji, sizeof reaction);
    startjob(command == 206 ? 11 : 12);
  } else if (command == 210 || command == 211) {
    cp(action_id, m.id, 32);
    startjob(command == 210 ? 14 : 15);
  } else if (command == 212) {
    if (!m.reference[0]) {
      status_text(L"Select a reply to jump to its original message.");
      return;
    }
    cp(action_id, m.reference, 32);
    startjob(16);
  } else if (command == 214) {
    if (!m.attachment_url[0]) {
      status_text(L"This message has no downloadable attachment.");
      return;
    }
    cp(file_url, m.attachment_url, sizeof file_url);
    char safe[121];
    attachment_basename(m.attachment_name, safe);
    W name[121];
    toW(safe, name, 121);
    wc(file_path, L"attachment-", MAX_PATH);
    wa(file_path, name, MAX_PATH);
    if (choose_file(true))
      startjob(18);
    else
      handle_gateway();
  }
}
static void sendui() {
  if (!connected || busy || !channel_ready || modal_action)
    return;
  readedit(compose, message, sizeof message);
  if (message[0])
    startjob(3);
}
static void menus() {
  HMENU bar = CreateMenu(), view = CreatePopupMenu(),
        actions = CreatePopupMenu(), help = CreatePopupMenu();
  AppendMenuW(view, MF_STRING, 300, L"Show/hide sidebars\tCtrl+B");
  AppendMenuW(view, MF_STRING, 301, L"Show/hide members\tCtrl+M");
  AppendMenuW(view, MF_SEPARATOR, 0, 0);
  AppendMenuW(view, MF_STRING, 310, L"Classic Windows");
  AppendMenuW(view, MF_STRING, 311, L"Dark");
  AppendMenuW(view, MF_STRING, 312, L"Light");
  AppendMenuW(view, MF_SEPARATOR, 0, 0);
  AppendMenuW(view, MF_STRING, 320, L"Font 10 pt");
  AppendMenuW(view, MF_STRING, 321, L"Font 12 pt");
  AppendMenuW(view, MF_STRING, 322, L"Font 14 pt");
  AppendMenuW(view, MF_STRING, 323, L"Font 18 pt");
  AppendMenuW(actions, MF_STRING, 200, L"Reply to selected message");
  AppendMenuW(actions, MF_STRING, 201, L"Copy selected message text");
  AppendMenuW(actions, MF_STRING, 202, L"Copy message link");
  AppendMenuW(actions, MF_STRING, 203, L"Edit own message");
  AppendMenuW(actions, MF_STRING, 204, L"Delete own message...");
  AppendMenuW(actions, MF_STRING, 205, L"Cancel reply/edit");
  AppendMenuW(actions, MF_SEPARATOR, 0, 0);
  AppendMenuW(actions, MF_STRING, 208, L"Reaction emoji...");
  AppendMenuW(actions, MF_STRING, 206, L"Add reaction");
  AppendMenuW(actions, MF_STRING, 207, L"Remove own reaction");
  AppendMenuW(actions, MF_SEPARATOR, 0, 0);
  AppendMenuW(actions, MF_STRING, 209, L"View pinned messages");
  AppendMenuW(actions, MF_STRING, 210, L"Pin selected message");
  AppendMenuW(actions, MF_STRING, 211, L"Unpin selected message");
  AppendMenuW(actions, MF_STRING, 212, L"Jump to original message");
  AppendMenuW(actions, MF_SEPARATOR, 0, 0);
  AppendMenuW(actions, MF_STRING, 213, L"Send file...");
  AppendMenuW(actions, MF_STRING, 214, L"Save first attachment...");
  AppendMenuW(view, MF_SEPARATOR, 0, 0);
  AppendMenuW(view, MF_STRING, 324, L"Use Message Content intent");
  AppendMenuW(view, MF_STRING, 325, L"Restart live connection");
  AppendMenuW(help, MF_STRING, 330, L"About / keyboard shortcuts");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, L"View");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)actions, L"Actions");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, L"Help");
  SetMenu(mainw, bar);
}
static HWND reaction_window;
static LRESULT CALLBACK reaction_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_CREATE) {
    CreateWindowW(L"STATIC", L"Unicode emoji or custom name:id",
                  WS_CHILD | WS_VISIBLE, 10, 10, 300, 20, h, 0, inst, 0);
    reactionedit =
        CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 10,
                        37, 300, 26, h, (HMENU)1, inst, 0);
    SendMessageW(reactionedit, EM_SETLIMITTEXT, 128, 0);
    CreateWindowW(L"BUTTON", L"OK",
                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 230,
                  75, 80, 26, h, (HMENU)IDOK, inst, 0);
    return 0;
  }
  if (m == WM_COMMAND && LOWORD(w) == IDOK) {
    ShowWindow(h, SW_HIDE);
    SetFocus(mainw);
    return 0;
  }
  if (m == WM_CLOSE) {
    ShowWindow(h, SW_HIDE);
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
static void reaction_dialog() {
  if (!reaction_window) {
    WNDCLASSW c = {};
    c.lpfnWndProc = reaction_proc;
    c.hInstance = inst;
    c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    c.lpszClassName = L"RetroCordReaction";
    c.hCursor = LoadCursorW(0, IDC_ARROW);
    RegisterClassW(&c);
    reaction_window = CreateWindowW(c.lpszClassName, L"Reaction emoji",
                                    WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                                    100, 100, 340, 155, mainw, 0, inst, 0);
  }
  W current[512];
  toW(emoji, current, 512);
  SetWindowTextW(reactionedit, current);
  ShowWindow(reaction_window, SW_SHOW);
  SetFocus(reactionedit);
}
static void setmode() {
  selected = (int)SendMessageW(mode, CB_GETCURSEL, 0, 0);
  SetWindowTextW(keyedit, L"");
  status_text(selected == 0 ? L"Offline demo - no Internet required."
                            : L"Direct verified TLS. Official bot accounts.");
  controls();
}
static WNDPROC history_proc;
static LRESULT CALLBACK history_context(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_CONTEXTMENU && active == 1 && connected && channel_ready &&
      !busy) {
    POINT where = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    if (where.x != -1) {
      ScreenToClient(h, &where);
      LRESULT hit =
          SendMessageW(h, EM_CHARFROMPOS, 0, MAKELPARAM(where.x, where.y));
      DWORD a = 0, b = 0;
      SendMessageW(h, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
      unsigned position = LOWORD(hit);
      if (position < a || position >= b)
        SendMessageW(h, EM_SETSEL, position, position);
    }
    return SendMessageW(mainw, m, w, l);
  }
  return CallWindowProcW(history_proc, h, m, w, l);
}

static LRESULT CALLBACK wnd(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
  case WM_CREATE: {
    mainw = h;
    setfont();
    menus();
    mode =
        ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 100);
    SendMessageW(mode, CB_ADDSTRING, 0, (LPARAM)L"Offline demo");
    SendMessageW(mode, CB_ADDSTRING, 0,
                 (LPARAM)L"Direct bot (wolfSSL TLS 1.2)");
    SendMessageW(mode, CB_SETCURSEL, 0, 0);
    ctl(L"STATIC", L"Channel (optional)", 0, 170);
    chedit =
        ctl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 102, WS_EX_CLIENTEDGE);
    SendMessageW(chedit, EM_SETLIMITTEXT, 20, 0);
    ctl(L"STATIC", L"Bot token", 0, 171);
    keyedit = ctl(L"EDIT", L"", ES_AUTOHSCROLL | ES_PASSWORD | WS_TABSTOP, 103,
                  WS_EX_CLIENTEDGE);
    SendMessageW(keyedit, EM_SETLIMITTEXT, 200, 0);
    login = button(L"Connect", 104);
    refresh = button(L"Latest", 105);
    olderbtn = button(L"Older", 111);
    logout = button(L"Disconnect", 106);
    testbtn = button(L"Test TLS", 110);
    serverlabel = ctl(L"STATIC", L"Servers", 0, 140);
    channellabel = ctl(L"STATIC", L"Channels", 0, 141);
    memberlabel = ctl(L"STATIC", L"Members", 0, 142);
    serverlist =
        ctl(L"LISTBOX", L"",
            LBS_NOTIFY | WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT, 120,
            WS_EX_CLIENTEDGE);
    channellist =
        ctl(L"LISTBOX", L"",
            LBS_NOTIFY | WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT, 121,
            WS_EX_CLIENTEDGE);
    memberlist =
        ctl(L"LISTBOX", L"",
            LBS_NOTIFY | WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT, 122,
            WS_EX_CLIENTEDGE);
    button(L"Servers / next", 125);
    button(L"Active threads", 126);
    button(L"Members / next", 127);
    heading = ctl(L"STATIC", L"RetroCord", SS_LEFTNOWORDWRAP, 143);
    topic = ctl(L"STATIC", L"Choose a server and text channel.",
                SS_LEFTNOWORDWRAP, 144);
    accountlabel = ctl(L"STATIC", L"", SS_LEFTNOWORDWRAP, 145);
    actionbar =
        ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 130);
    const W *actions[] = {L"Message actions",   L"Reply",
                          L"Copy text",         L"Copy link",
                          L"Edit own",          L"Delete own",
                          L"Cancel reply/edit", L"Add reaction",
                          L"Remove reaction",   L"Reaction emoji..."};
    for (unsigned i = 0; i < sizeof actions / sizeof actions[0]; ++i)
      SendMessageW(actionbar, CB_ADDSTRING, 0, (LPARAM)actions[i]);
    SendMessageW(actionbar, CB_SETCURSEL, 0, 0);
    chat = ctl(L"EDIT",
               L"RetroCord\r\nConnect to explore the offline demo or your "
               L"bot's servers.",
               ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL |
                   WS_TABSTOP,
               107, WS_EX_CLIENTEDGE);
    SendMessageW(chat, EM_SETLIMITTEXT, 65535, 0);
    history_proc = (WNDPROC)SetWindowLongPtrW(chat, GWLP_WNDPROC,
                                              (LONG_PTR)history_context);
    actionlabel = ctl(L"STATIC", L"", SS_LEFTNOWORDWRAP, 146);
    compose = ctl(L"EDIT", L"",
                  ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL |
                      WS_TABSTOP,
                  108, WS_EX_CLIENTEDGE);
    SendMessageW(compose, EM_SETLIMITTEXT, 2000, 0);
    sendbtn = button(L"Send", 109);
    status = ctl(L"STATIC", L"", SS_LEFTNOWORDWRAP, 112);
    gateway_label = ctl(L"STATIC", L"", SS_LEFTNOWORDWRAP, 147);
    wc(demo,
       L"RetroCord\r\nOffline demo. Messages stay in memory and are not sent "
       L"to Discord.\r\n\r\nExplore servers, channels, View themes and font "
       L"sizes.\r\n\r\n",
       65536);
    DragAcceptFiles(h, TRUE);
    clear_action();
    setmode();
    colors();
    layout();
    return 0;
  }
  case WM_SIZE:
    layout();
    return 0;
  case WM_GETMINMAXINFO: {
    MINMAXINFO *p = (MINMAXINFO *)l;
    p->ptMinTrackSize.x = 640;
    p->ptMinTrackSize.y = 480;
    return 0;
  }
  case WM_ERASEBKGND: {
    RECT r;
    GetClientRect(h, &r);
    FillRect((HDC)w, &r, bgbrush);
    return 1;
  }
  case WM_CTLCOLORSTATIC:
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX: {
    HDC dc = (HDC)w;
    SetTextColor(dc, fg);
    bool field = m != WM_CTLCOLORSTATIC || (HWND)l == chat;
    SetBkColor(dc, field ? fieldbg : bg);
    return (LRESULT)(field ? fieldbrush : bgbrush);
  }
  case WM_DRAWITEM: {
    DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)l;
    if (d->CtlType != ODT_BUTTON)
      break;
    bool disabled = (d->itemState & ODS_DISABLED) != 0,
         pressed = (d->itemState & ODS_SELECTED) != 0;
    HBRUSH b = CreateSolidBrush(
        theme == 1 ? (pressed ? RGB(65, 75, 130) : RGB(75, 86, 145))
                   : GetSysColor(COLOR_BTNFACE));
    FillRect(d->hDC, &d->rcItem, b);
    DeleteObject(b);
    DrawEdge(d->hDC, &d->rcItem, pressed ? EDGE_SUNKEN : EDGE_RAISED, BF_RECT);
    W text[128];
    GetWindowTextW(d->hwndItem, text, 128);
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, disabled ? GetSysColor(COLOR_GRAYTEXT) : fg);
    SelectObject(d->hDC, font);
    DrawTextW(d->hDC, text, -1, &d->rcItem,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (d->itemState & ODS_FOCUS) {
      RECT r = d->rcItem;
      InflateRect(&r, -3, -3);
      DrawFocusRect(d->hDC, &r);
    }
    return TRUE;
  }
  case WM_LBUTTONDOWN: {
    int x = GET_X_LPARAM(l);
    if (show_servers && x >= serverwidth + 8 && x < serverwidth + 14)
      splitdrag = 1;
    else if (show_servers && x >= serverwidth + channelwidth + 14 &&
             x < serverwidth + channelwidth + 20)
      splitdrag = 2;
    if (splitdrag)
      SetCapture(h);
    return 0;
  }
  case WM_MOUSEMOVE:
    if (splitdrag) {
      int x = GET_X_LPARAM(l);
      if (splitdrag == 1)
        serverwidth = x < 86 ? 86 : x > 180 ? 180 : x;
      else
        channelwidth = x - serverwidth - 14 < 100   ? 100
                       : x - serverwidth - 14 > 240 ? 240
                                                    : x - serverwidth - 14;
      layout();
    }
    return 0;
  case WM_CAPTURECHANGED:
    splitdrag = 0;
    return 0;
  case WM_LBUTTONUP:
    if (splitdrag) {
      splitdrag = 0;
      ReleaseCapture();
    }
    return 0;
  case WM_CONTEXTMENU:
    if ((HWND)w == chat) {
      HMENU menu = GetSubMenu(GetMenu(h), 1);
      int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
      if (x == -1) {
        POINT p = {10, 10};
        ClientToScreen(chat, &p);
        x = p.x;
        y = p.y;
      }
      modal_action = true;
      int command =
          TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, x, y, 0, h, 0);
      modal_action = false;
      if (command)
        SendMessageW(h, WM_COMMAND, command, 0);
      handle_gateway();
      return 0;
    }
    break;
  case WM_DROPFILES: {
    HDROP drop = (HDROP)w;
    bool allowed = connected && active == 1 && channel_ready && !busy &&
                   !modal_action && !editing;
    bool one = DragQueryFileW(drop, (UINT)-1, 0, 0) == 1;
    UINT size = allowed && one ? DragQueryFileW(drop, 0, 0, 0) : 0;
    if (size && size < MAX_PATH)
      DragQueryFileW(drop, 0, file_path, MAX_PATH);
    DragFinish(drop);
    if (size && size < MAX_PATH) {
      modal_action = true;
      int answer = MessageBoxW(
          h, L"Send this file to the selected channel as the bot?",
          L"Send attachment", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION);
      modal_action = false;
      if (answer == IDYES)
        send_file();
      else
        handle_gateway();
    } else if (!busy)
      status_text(
          L"Open a Discord text channel and drop one file up to 8 MiB.");
    return 0;
  }
  case WM_COMMAND: {
    int id = LOWORD(w), notify = HIWORD(w);
    if (id == 300) {
      show_servers = !show_servers;
      layout();
      return 0;
    }
    if (id == 301) {
      show_members = !show_members;
      layout();
      if (show_members && active == 1)
        status_text(L"Members / next requires the Guild Members intent.");
      return 0;
    }
    if (id >= 310 && id <= 312) {
      theme = id - 310;
      colors();
      return 0;
    }
    if (id >= 320 && id <= 323) {
      const int points[] = {10, 12, 14, 18};
      fontpoints = points[id - 320];
      setfont();
      layout();
      return 0;
    }
    if (id == 324) {
      content_intent = !content_intent;
      CheckMenuItem(GetSubMenu(GetMenu(h), 0), 324,
                    MF_BYCOMMAND |
                        (content_intent ? MF_CHECKED : MF_UNCHECKED));
      status_text(
          L"Message Content intent applies on the next live connection.");
      return 0;
    }
    if (id == 325 && connected && active == 1 && !busy) {
      if (gateway.running()) {
        restart_gateway = true;
        gateway.stop();
        status_text(L"Restarting live connection...");
      } else if (!gateway.start(h, GATEWAY, token, content_intent)) {
        status_text(L"Could not start live connection.");
      }
      return 0;
    }
    if (id == 330) {
      MessageBoxW(
          h,
          L"RetroCord 0.3 development\r\nNative Win32 / verified wolfSSL "
          L"TLS\r\nCtrl+Enter: send; Ctrl+B: sidebars; Ctrl+M: members\r\nF5: "
          L"Latest; Ctrl+L: focus history; Tab: navigate\r\nXP/7 device tests "
          L"pending. Bot accounts only.\r\nVoice/media rendering and full "
          L"reference parity remain in ROADMAP.md.",
          L"RetroCord", MB_OK | MB_ICONINFORMATION);
      return 0;
    }
    if (id == 208) {
      reaction_dialog();
      return 0;
    }
    if (id >= 200 && id <= 214) {
      action(id);
      return 0;
    }
    if (id == 106 && busy) {
      rc_cancel();
      status_text(L"Cancelling... DNS may need to finish first.");
      return 0;
    }
    if (id == 100 && notify == CBN_SELCHANGE && !connected && !busy) {
      setmode();
      return 0;
    }
    if (busy || modal_action)
      return 0;
    if (id == 130 && notify == CBN_SELCHANGE) {
      int a = (int)SendMessageW(actionbar, CB_GETCURSEL, 0, 0);
      SendMessageW(actionbar, CB_SETCURSEL, 0, 0);
      if (a == 9)
        reaction_dialog();
      else if (a > 0)
        action(199 + a);
      return 0;
    }
    if (id == 120 && notify == LBN_SELCHANGE && connected) {
      int i = (int)SendMessageW(serverlist, LB_GETCURSEL, 0, 0);
      if (i >= 0 && i < guild_count) {
        cp(guild, guilds[i].id, 32);
        channel_count = member_count = 0;
        member_more = false;
        fill_channels();
        fill_members();
        SetWindowTextW(topic, L"");
        thread_view = request_threads = false;
        SetWindowTextW(GetDlgItem(h, 126), L"Active threads");
        channel_ready = false;
        clear_action();
        SetWindowTextW(compose, L"");
        SetWindowTextW(heading, guilds[i].name);
        SetWindowTextW(chat, L"Select a channel.");
        if (active == 1)
          startjob(6);
        else {
          fill_channels();
          controls();
        }
      }
      return 0;
    }
    if (id == 121 && notify == LBN_SELCHANGE && connected) {
      int row = (int)SendMessageW(channellist, LB_GETCURSEL, 0, 0);
      if (row < 0 || row >= channel_count ||
          row >= (int)SendMessageW(channellist, LB_GETCOUNT, 0, 0))
        return 0;
      int i = channel_rows[row];
      if (channels[i].type == 4) {
        channels[i].folded = !channels[i].folded;
        fill_channels();
        int count = (int)SendMessageW(channellist, LB_GETCOUNT, 0, 0);
        for (int j = 0; j < count; ++j)
          if (channel_rows[j] == i) {
            SendMessageW(channellist, LB_SETCURSEL, j, 0);
            break;
          }
        return 0;
      }
      if (!text_channel(channels[i].type)) {
        status_text(L"This channel type is listed; voice/forum interaction is "
                    L"not implemented.");
        return 0;
      }
      cp(channel, channels[i].id, 32);
      SetWindowTextW(heading, channels[i].name);
      SetWindowTextW(topic, channels[i].topic);
      clear_action();
      SetWindowTextW(compose, L"");
      channel_ready = false;
      if (active == 1) {
        SetWindowTextW(chat, L"Loading channel...");
        startjob(7);
      } else {
        channel_ready = true;
        wc(saved_history, demo, 65536);
        display_history();
        controls();
      }
      return 0;
    }
    if (notify == 0) {
      if (id == 104 && !connected)
        connectui();
      else if (id == 110 && !connected && selected == 1) {
        active = 1;
        startjob(4);
      } else if (id == 106 && connected)
        disconnectui();
      else if (id == 105 && connected && channel_ready)
        startjob(2);
      else if (id == 111 && connected && channel_ready && oldest[0])
        startjob(5);
      else if (id == 109)
        sendui();
      else if (id == 125 && connected && active == 1)
        startjob(8);
      else if (id == 126 && connected && active == 1 && guild[0]) {
        request_threads = !thread_view;
        startjob(6);
      } else if (id == 127 && connected && active == 1 && guild[0])
        startjob(9);
    }
    return 0;
  }
  case TRANSFER:
    if (busy && !closing) {
      W label[120], wide[32];
      char count[16];
      wc(label, job == 17 ? L"Uploading " : L"Receiving ", 120);
      number(count, (unsigned)w / 1024);
      toW(count, wide, 32);
      wa(label, wide, 120);
      if (l > 0) {
        wa(label, L" / ", 120);
        number(count, (unsigned)l / 1024);
        toW(count, wide, 32);
        wa(label, wide, 120);
      }
      wa(label, L" KiB", 120);
      status_text(label);
    }
    return 0;
  case GATEWAY:
    gateway.acknowledge();
    if (restart_gateway && !gateway.running() && connected && !closing) {
      restart_gateway = false;
      if (!gateway.start(h, GATEWAY, token, content_intent))
        status_text(L"Could not start live connection.");
    }
    handle_gateway();
    if (closing && !busy && !gateway.running())
      DestroyWindow(h);
    return 0;
  case WM_TIMER:
    if (w == 1 && GetTickCount() - typing_started >= 8000) {
      KillTimer(h, 1);
      handle_gateway();
    }
    return 0;
  case DONE: {
    if (worker_thread) {
      WaitForSingleObject(worker_thread, INFINITE);
      CloseHandle(worker_thread);
      worker_thread = 0;
    }
    busy = false;
    if (closing) {
      if (!gateway.running())
        DestroyWindow(h);
      return 0;
    }
    if (authfailed) {
      W error[1024];
      wc(error, result, 1024);
      disconnectui();
      status_text(error);
      return 0;
    }
    if (!success) {
      if (job == 7)
        SetWindowTextW(chat, L"Channel unavailable.");
      if (job == 1)
        wipe(token, sizeof token);
      status_text(result);
      controls();
      layout();
      handle_gateway();
      return 0;
    }
    if (job == 4) {
      status_text(result);
      controls();
      layout();
      return 0;
    }
    if (job == 1) {
      connected = true;
      clear_action();
      if (active == 0) {
        channel_ready = true;
        demo_models();
        SetWindowTextW(heading, L"# general (offline)");
        wc(saved_history, result, 65536);
        display_history();
      } else {
        fill_servers();
        if (!gateway.start(h, GATEWAY, token, content_intent))
          SetWindowTextW(gateway_label, L"Live connection unavailable");
      }
      W label[300] = L"Bot: ";
      wa(label, active == 0 ? L"Offline demo" : account, 300);
      SetWindowTextW(accountlabel, label);
      layout();
      controls();
      if (active == 1 && channel[0]) {
        startjob(7);
        return 0;
      }
    }
    if (job == 6) {
      thread_view = request_threads;
      SetWindowTextW(GetDlgItem(h, 126),
                     thread_view ? L"Channels" : L"Active threads");
      fill_channels();
    }
    if (job == 8)
      fill_servers();
    if (job == 9)
      fill_members();
    if (job == 2 || job == 5 || job == 7 || job == 13 || job == 16 ||
        (job == 3 && active == 0)) {
      historical = job == 5 || job == 13 || job == 16;
      if (job == 7) {
        channel_ready = true;
        clear_unread(channel);
        update_channel_rows();
      }
      wc(saved_history, result, 65536);
      display_history(!historical);
    }
    if (active == 1 &&
        (job == 3 || job == 10 || job == 14 || job == 15 || job == 17)) {
      render_messages();
      wc(saved_history, result, 65536);
      display_history(!historical);
    }
    if (job == 3 || job == 17) {
      SetWindowTextW(compose, L"");
      clear_action();
    }
    status_text(active == 0 ? L"Offline demo connected."
                : job == 1  ? L"Connected. Select a server."
                : job == 3  ? L"Message confirmed."
                : job == 17 ? L"Attachment sent."
                : job == 10 ? L"Message deleted."
                : job == 13 ? L"Pinned messages. Latest returns to chat."
                : job == 14 ? L"Message pinned."
                : job == 15 ? L"Message unpinned."
                : job == 16 ? L"Original message. Latest returns to chat."
                : job == 7 || job == 2 || job == 5
                    ? L"History loaded. Select text, then use Actions."
                    : result);
    controls();
    layout();
    handle_gateway();
    return 0;
  }
  case WM_CLOSE:
    if (busy || gateway.running()) {
      closing = true;
      rc_cancel();
      gateway.stop();
      EnableWindow(h, FALSE);
      status_text(L"Closing when the worker finishes (DNS may take longer).");
      return 0;
    }
    break;
  case WM_DESTROY:
    gateway.stop();
    wipe(token, sizeof token);
    wipe(message, sizeof message);
    if (font)
      DeleteObject(font);
    if (textfont)
      DeleteObject(textfont);
    if (bgbrush)
      DeleteObject(bgbrush);
    if (fieldbrush)
      DeleteObject(fieldbrush);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
int main(int argc, char **argv) {
  if (argc == 2 && eq(argv[1], "--self-test"))
    return rc_crypto_selftest();
  inst = GetModuleHandleW(0);
  if (!sockinit())
    return 1;
  WNDCLASSW c = {};
  c.lpfnWndProc = wnd;
  c.hInstance = inst;
  c.hCursor = LoadCursorW(0, IDC_ARROW);
  c.lpszClassName = L"RetroCordTLS01";
  if (!RegisterClassW(&c))
    return 2;
  HWND h = CreateWindowExW(0, c.lpszClassName,
                           L"RetroCord 0.3 - Native Discord client",
                           WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                           CW_USEDEFAULT, 640, 480, 0, 0, inst, 0);
  if (!h)
    return 3;
  ShowWindow(h, SW_SHOW);
  UpdateWindow(h);
  MSG m;
  while (GetMessageW(&m, 0, 0, 0) > 0) {
    if (m.message == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000)) {
      if (m.wParam == VK_RETURN) {
        sendui();
        continue;
      }
      if (m.wParam == 'B') {
        SendMessageW(h, WM_COMMAND, 300, 0);
        continue;
      }
      if (m.wParam == 'M') {
        SendMessageW(h, WM_COMMAND, 301, 0);
        continue;
      }
      if (m.wParam == 'L') {
        SetFocus(chat);
        continue;
      }
    }
    if (m.message == WM_KEYDOWN && m.wParam == VK_F5 && connected && !busy &&
        channel_ready) {
      startjob(2);
      continue;
    }
    if (reaction_window && IsWindowVisible(reaction_window) &&
        IsDialogMessageW(reaction_window, &m))
      continue;
    if (!IsDialogMessageW(h, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
  WSACleanup();
  return 0;
}
