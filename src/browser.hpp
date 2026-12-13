#pragma once
#include "core.hpp"
// Bounded REST models. Only the REST worker mutates these; the UI reads after
// joining it. Network failures leave the previously published page intact.
struct RcGuild {
  char id[32];
  W name[128];
};
struct RcChannel {
  char id[32], parent[32];
  W name[128], topic[512];
  int type, position;
  bool folded;
};
struct RcMember {
  char id[32];
  W name[128];
  bool bot;
};
struct RcMessage {
  char id[32], author[32], reference[32];
  W name[128], date[64], text[4002], extra[2048], attachment_name[121];
  char attachment_url[2048];
  bool complete, pinned;
  int start, end;
};
static RcGuild guilds[200], guild_stage[200];
static RcChannel channels[500], channel_stage[500];
static RcMember members[100], member_stage[100];
static RcMessage messages[20], message_stage[20];
static int guild_count, channel_count, member_count, message_count;
static char guild_after[32], member_after[32];
static bool guild_more, member_more, pins_page;
static int jint(int t, int fallback = 0) {
  if (t < 0 || jt[t].type < '0' || jt[t].type > '9')
    return fallback;
  int value = 0;
  for (int i = jt[t].a; i < jt[t].b; ++i) {
    if (js[i] < '0' || js[i] > '9' || value > 100000)
      return fallback;
    value = value * 10 + js[i] - '0';
  }
  return value;
}
static bool api_method(PC method, PC path, PC token, PC body = 0) {
#ifdef RC_WOLFSSL
  char diagnostic[256] = {};
  raw[0] = 0;
  int status = rc_request(method, path, token, body, raw, RAW, diagnostic, 256);
  if (status == 401)
    authfailed = true;
  if (status >= 200 && status < 300)
    return true;
  if (status < 0 || status == 429)
    toW(diagnostic, result, 65536);
  else {
    char num[16];
    W wide[32];
    number(num, status);
    toW(num, wide, 32);
    err(L"Discord HTTP ");
    wa(result, wide, 65536);
    if (status == 403)
      wa(result, L". This bot lacks permission for this action.", 65536);
    else if (status == 404)
      wa(result, L". The item was deleted or is inaccessible.", 65536);
    else
      wa(result, L". The request was rejected.", 65536);
    // Extract only the documented error code; never display arbitrary server
    // response bodies or credentials in diagnostics.
    if (jinit(raw)) {
      int code = jint(field(0, "code"), -1);
      if (code >= 0) {
        rc_log("REST", "Discord error code %d", code);
        number(num, code);
        toW(num, wide, 32);
        wa(result, L" (Discord code ", 65536);
        wa(result, wide, 65536);
        wa(result, L")", 65536);
      }
    }
  }
  return false;
#else
  (void)method;
  (void)path;
  (void)token;
  (void)body;
  return false;
#endif
}
static void guildpath(char *path, PC id, PC suffix) {
  cp(path, "/api/v10/guilds/", 256);
  cat(path, id, 256);
  cat(path, suffix, 256);
}
static bool parse_guilds() {
  if (!jinit(raw) || jt[0].type != '[') {
    err(L"Invalid server list.");
    return false;
  }
  int n = 0;
  for (int i = 1; i < jt[0].end; i = jt[i].end) {
    int name = field(i, "name");
    if (n == 200 || !jid(field(i, "id"), guild_stage[n].id) || name < 0 ||
        jt[name].type != '"') {
      err(L"Invalid or oversized server list.");
      return false;
    }
    jstr(name, guild_stage[n].name, 128);
    ++n;
  }
  memcpy(guilds, guild_stage, n * sizeof(RcGuild));
  guild_count = n;
  guild_more = n == 200;
  cp(guild_after, n ? guilds[n - 1].id : "", 32);
  return true;
}
static bool load_guilds(PC token, bool next = false) {
  char path[256] = "/api/v10/users/@me/guilds?limit=200";
  if (next && guild_after[0]) {
    cat(path, "&after=", 256);
    cat(path, guild_after, 256);
  }
  if (!discord(path, token, 0))
    return false;
  if (!parse_guilds())
    return false;
  err(guild_count ? L"Select a server to load its channels."
                  : L"This bot is not in any servers.");
  return true;
}
static bool text_channel(int type) {
  return type == 0 || type == 5 || type == 10 || type == 11 || type == 12;
}
static bool parse_channels(int root, int &n) {
  if (root < 0 || jt[root].type != '[')
    return false;
  for (int i = root + 1; i < jt[root].end; i = jt[i].end) {
    if (n == 500)
      return false;
    RcChannel &c = channel_stage[n];
    memset(&c, 0, sizeof c);
    if (!jid(field(i, "id"), c.id))
      return false;
    // Names/topics may exceed the display prefix; the parser still validates
    // the complete response, and IDs are never truncated.
    if (field(i, "name") < 0 || jt[field(i, "name")].type != '"')
      return false;
    jstr(field(i, "name"), c.name, 128);
    jstr(field(i, "topic"), c.topic, 512);
    jid(field(i, "parent_id"), c.parent);
    c.type = jint(field(i, "type"), -1);
    if (c.type < 0)
      return false;
    c.position = jint(field(i, "position"));
    ++n;
  }
  return true;
}
static bool load_channels(PC token, PC guild, bool threads = false) {
  if (!idok(guild))
    return false;
  char path[256];
  guildpath(path, guild, threads ? "/threads/active" : "/channels");
  if (!discord(path, token, 0))
    return false;
  int n = 0;
  if (!jinit(raw) || !parse_channels(threads ? field(0, "threads") : 0, n)) {
    err(L"Invalid channel list or more than 500 channels in this page.");
    return false;
  }
  // Stable insertion sort by Discord position; categories are grouped by UI.
  for (int i = 1; i < n; ++i) {
    RcChannel c = channel_stage[i];
    int j = i;
    while (j && channel_stage[j - 1].position > c.position) {
      channel_stage[j] = channel_stage[j - 1];
      --j;
    }
    channel_stage[j] = c;
  }
  memcpy(channels, channel_stage, n * sizeof(RcChannel));
  channel_count = n;
  err(threads ? L"Active threads. Select a thread to read it."
              : L"Select a text channel. Voice and forum channels are listed "
                L"by type.");
  return true;
}
static bool load_members(PC token, PC guild, bool next = false) {
  if (!idok(guild))
    return false;
  char path[256];
  guildpath(path, guild, "/members?limit=100");
  if (next && member_after[0]) {
    cat(path, "&after=", 256);
    cat(path, member_after, 256);
  }
  if (!discord(path, token, 0))
    return false;
  if (!jinit(raw) || jt[0].type != '[') {
    err(L"Invalid member page.");
    return false;
  }
  int n = 0;
  for (int i = 1; i < jt[0].end; i = jt[i].end) {
    if (n == 100) {
      err(L"Oversized member page.");
      return false;
    }
    RcMember &m = member_stage[n];
    memset(&m, 0, sizeof m);
    int user = field(i, "user");
    if (!jid(field(user, "id"), m.id)) {
      err(L"Invalid member ID.");
      return false;
    }
    jstr(field(i, "nick"), m.name, 128);
    if (!m.name[0])
      jstr(field(user, "global_name"), m.name, 128);
    if (!m.name[0])
      jstr(field(user, "username"), m.name, 128);
    m.bot = jtrue(field(user, "bot"));
    ++n;
  }
  memcpy(members, member_stage, n * sizeof(RcMember));
  member_count = n;
  member_more = n == 100;
  cp(member_after, n ? members[n - 1].id : "", 32);
  err(L"Member page loaded. Offline/online presence requires the Gateway "
      L"presence intent.");
  return true;
}
static bool parse_message(int t, RcMessage &m) {
  memset(&m, 0, sizeof m);
  int author = field(t, "author"), content = field(t, "content"),
      timestamp = field(t, "timestamp");
  if (!jid(field(t, "id"), m.id) || !jid(field(author, "id"), m.author) ||
      content < 0 || jt[content].type != '"' || timestamp < 0 ||
      jt[timestamp].type != '"')
    return false;
  m.complete = jstr(content, m.text, 4002);
  jstr(field(author, "global_name"), m.name, 128);
  if (!m.name[0])
    jstr(field(author, "username"), m.name, 128);
  jstr(timestamp, m.date, 64);
  if (wl(m.date) > 19)
    m.date[19] = 0;
  if (wl(m.date) > 10)
    m.date[10] = ' ';
  m.pinned = jtrue(field(t, "pinned"));
  jid(field(field(t, "message_reference"), "message_id"), m.reference);
  int attachments = field(t, "attachments");
  if (attachments >= 0 && jt[attachments].type == '[') {
    for (int i = attachments + 1; i < jt[attachments].end; i = jt[i].end) {
      W name[128], url[2048];
      jstr(field(i, "filename"), name, 128);
      if (jstr(field(i, "url"), url, 2048) && !m.attachment_url[0]) {
        to8(url, m.attachment_url, sizeof m.attachment_url);
        wc(m.attachment_name, name, 121);
      }
      wa(m.extra, L"\r\nAttachment: ", 2048);
      wa(m.extra, name, 2048);
      wa(m.extra, L"\r\n", 2048);
      wa(m.extra, url, 2048);
    }
  }
  int embeds = field(t, "embeds");
  if (embeds >= 0 && jt[embeds].type == '[') {
    for (int i = embeds + 1; i < jt[embeds].end; i = jt[i].end) {
      W text[512];
      jstr(field(i, "title"), text, 512);
      if (text[0]) {
        wa(m.extra, L"\r\nEmbed: ", 2048);
        wa(m.extra, text, 2048);
      }
      jstr(field(i, "description"), text, 512);
      if (text[0]) {
        wa(m.extra, L"\r\n", 2048);
        wa(m.extra, text, 2048);
      }
    }
  }
  int reactions = field(t, "reactions");
  if (reactions >= 0 && jt[reactions].type == '[') {
    for (int i = reactions + 1; i < jt[reactions].end; i = jt[i].end) {
      W text[128], count[32];
      char num[16];
      jstr(field(field(i, "emoji"), "name"), text, 128);
      number(num, jint(field(i, "count")));
      toW(num, count, 32);
      wa(m.extra, L"\r\nReaction: ", 2048);
      wa(m.extra, text, 2048);
      wa(m.extra, L" x", 2048);
      wa(m.extra, count, 2048);
    }
  }
  return true;
}
static void render_messages() {
  result[0] = 0;
  for (int i = 0; i < message_count; ++i) {
    RcMessage &m = messages[i];
    m.start = wl(result);
    wa(result, m.name, 65536);
    wa(result, L"  ", 65536);
    wa(result, m.date, 65536);
    wa(result, L" UTC", 65536);
    if (m.pinned)
      wa(result, L" [pinned]", 65536);
    if (m.reference[0]) {
      W id[32];
      toW(m.reference, id, 32);
      wa(result, L" [reply to ", 65536);
      wa(result, id, 65536);
      wa(result, L"]", 65536);
    }
    wa(result, L"\r\n", 65536);
    // Retain every header even for pages of very long messages. Full selected
    // text stays in the bounded model for copy/edit.
    W prefix[2400] = {};
    wc(prefix, m.text, 2400);
    if (prefix[2398] >= 0xd800 && prefix[2398] <= 0xdbff)
      prefix[2398] = 0;
    wa(result, prefix[0] ? prefix : L"[No visible text]", 65536);
    if (wl(m.text) >= 2400 || !m.complete)
      wa(result, L" [display truncated; select and Copy]", 65536);
    W extra[512] = {};
    wc(extra, m.extra, 512);
    if (extra[510] >= 0xd800 && extra[510] <= 0xdbff)
      extra[510] = 0;
    wa(result, extra, 65536);
    wa(result, L"\r\n\r\n", 65536);
    m.end = wl(result);
  }
  if (!message_count)
    err(pins_page ? L"No pinned messages." : L"No recent messages.");
}
static bool load_messages(PC token, PC id, bool older = false) {
  if (!history(token, id, older))
    return false;
  int n = 0;
  for (int i = 1; i < jt[0].end; i = jt[i].end) {
    if (n == 20 || !parse_message(i, message_stage[n++])) {
      err(L"Invalid message page.");
      return false;
    }
  }
  if (older && !n) {
    err(L"No earlier messages.");
    return false;
  }
  for (int i = 0; i < n; ++i)
    messages[i] = message_stage[n - i - 1];
  message_count = n;
  pins_page = false;
  render_messages();
  return true;
}
static void message_payload(PC text, PC reply) {
  jsonquote(payload, text, sizeof payload);
  if (!reply || !idok(reply))
    return;
  payload[len(payload) - 1] = 0;
  cat(payload, ",\"message_reference\":{\"message_id\":\"", sizeof payload);
  cat(payload, reply, sizeof payload);
  cat(payload, "\",\"fail_if_not_exists\":true}}", sizeof payload);
}
static bool message_action(PC token, PC channel, PC message, PC method,
                           PC text = 0, PC reply = 0) {
  if (!idok(channel) || (message[0] && !idok(message)) ||
      (reply && !idok(reply)))
    return false;
  if (text && (!text[0] || len(text) > 8000)) {
    err(L"Message empty or too long.");
    return false;
  }
  char path[256];
  channelpath(path, channel, "/messages");
  if (message[0]) {
    cat(path, "/", 256);
    cat(path, message, 256);
  }
  if (text)
    message_payload(text, reply);
  bool ok = api_method(method, path, token, text ? payload : 0);
  wipe(payload, sizeof payload);
  if (ok)
    err(L"Action confirmed. Load Latest to update the history.");
  else if (eq(method, "POST"))
    wa(result, L" Send not confirmed. Check Latest before retrying.", 65536);
  return ok;
}
static bool react_message(PC token, PC channel, PC message, PC emoji,
                          bool remove) {
  if (!idok(channel) || !idok(message) || !emoji[0] || len(emoji) > 128)
    return false;
  char path[512], base[256];
  channelpath(base, channel, "/messages/");
  cp(path, base, 512);
  cat(path, message, 512);
  cat(path, "/reactions/", 512);
  static const char hex[] = "0123456789ABCDEF";
  for (int i = 0; emoji[i]; ++i) {
    unsigned char c = emoji[i];
    char enc[4] = {'%', hex[c >> 4], hex[c & 15], 0};
    cat(path, enc, 512);
  }
  cat(path, "/@me", 512);
  bool ok = api_method(remove ? "DELETE" : "PUT", path, token);
  if (ok)
    err(L"Reaction updated.");
  return ok;
}

static int message_index(PC id) {
  for (int i = 0; i < message_count; ++i)
    if (eq(messages[i].id, id))
      return i;
  return -1;
}

static bool remove_message(PC id) {
  int index = message_index(id);
  if (index < 0)
    return false;
  for (int i = index + 1; i < message_count; ++i)
    messages[i - 1] = messages[i];
  --message_count;
  return true;
}

static void insert_message(const RcMessage &message) {
  int existing = message_index(message.id);
  if (existing >= 0) {
    messages[existing] = message;
    return;
  }
  // REST snapshots can contain messages also queued during their request.
  // Insert by snowflake rather than by delivery time.
  int index = message_count;
  while (index > 0) {
    PC previous = messages[index - 1].id;
    if (len(previous) < len(message.id) ||
        (len(previous) == len(message.id) && strcmp(previous, message.id) < 0))
      break;
    --index;
  }
  if (message_count == 20) {
    if (!index)
      return;
    remove_message(messages[0].id);
    --index;
  }
  for (int i = message_count; i > index; --i)
    messages[i] = messages[i - 1];
  messages[index] = message;
  ++message_count;
}

static bool load_pins(PC token, PC channel) {
  char path[256];
  channelpath(path, channel, "/messages/pins?limit=20");
  if (!api_method("GET", path, token))
    return false;
  int items = jinit(raw) ? field(0, "items") : -1;
  int n = 0;
  if (items < 0 || jt[items].type != '[') {
    err(L"Invalid pinned message list.");
    return false;
  }
  for (int i = items + 1; i < jt[items].end; i = jt[i].end) {
    if (n == 20 || !parse_message(field(i, "message"), message_stage[n])) {
      err(L"Invalid pinned message.");
      return false;
    }
    ++n;
  }
  for (int i = 0; i < n; ++i)
    messages[i] = message_stage[n - i - 1];
  message_count = n;
  pins_page = true;
  render_messages();
  return true;
}

static bool pin_message(PC token, PC channel, PC id, bool remove) {
  char path[256];
  channelpath(path, channel, "/messages/pins/");
  cat(path, id, 256);
  if (!api_method(remove ? "DELETE" : "PUT", path, token))
    return false;
  int index = message_index(id);
  if (index >= 0) {
    if (remove && pins_page)
      remove_message(id);
    else
      messages[index].pinned = !remove;
  }
  render_messages();
  return true;
}

static bool jump_message(PC token, PC channel, PC id) {
  char path[256];
  channelpath(path, channel, "/messages/");
  cat(path, id, 256);
  if (!api_method("GET", path, token))
    return false;
  if (!jinit(raw) || !parse_message(0, message_stage[0]) ||
      !eq(message_stage[0].id, id)) {
    err(L"Invalid referenced message.");
    return false;
  }
  messages[0] = message_stage[0];
  message_count = 1;
  cp(oldest, id, 32);
  pins_page = false;
  render_messages();
  return true;
}
