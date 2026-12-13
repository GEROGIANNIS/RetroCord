#pragma once
#include "browser.hpp"
#include "http.hpp"
#include "transfer.hpp"
#include <memory>
#include <new>
extern "C" int rc_upload(const char *, const char *, const char *, const char *,
                         const char *, unsigned, char *, int, char *, int,
                         RcTransferProgress);
extern "C" int rc_download(const char *, char *, int, size_t *, char *, int,
                           RcTransferProgress);

// Preserve the extension where possible, and use only characters safe in a
// multipart header or suggested Windows filename.
static void attachment_basename(PCW path, char *name) {
  PCW base = path;
  for (PCW p = path; *p; ++p)
    if (*p == L'\\' || *p == L'/')
      base = p + 1;
  int i = 0;
  for (; i < 120 && base[i]; ++i) {
    W c = base[i];
    name[i] = (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') ||
                      (c >= L'0' && c <= L'9') || c == L'.' || c == L'-' ||
                      c == L'_'
                  ? (char)c
                  : '_';
  }
  name[i] = 0;
  if (!i || eq(name, ".") || eq(name, ".."))
    cp(name, "upload.bin", 121);
}

static bool upload_file(PC token, PC channel, PCW path, PC caption, PC reply,
                        RcTransferProgress progress) {
  HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0,
                            OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, 0);
  if (file == INVALID_HANDLE_VALUE) {
    rc_log("Transfer", "Could not open upload file (Win32 %lu)",
           GetLastError());
    err(L"Could not open the selected file.");
    return false;
  }
  LARGE_INTEGER count;
  if (!GetFileSizeEx(file, &count) || count.QuadPart < 0 ||
      count.QuadPart > (LONGLONG)RC_FILE_LIMIT) {
    CloseHandle(file);
    err(L"Choose a file up to 8 MiB.");
    return false;
  }
  DWORD expected = (DWORD)count.QuadPart, read = 0;
  rc_log("Transfer", "Reading %lu bytes for upload", expected);
  std::unique_ptr<char[]> bytes(
      new (std::nothrow) char[expected ? expected : 1]);
  bool read_ok = bytes && ReadFile(file, bytes.get(), expected, &read, 0) &&
                 read == expected;
  CloseHandle(file);
  if (!read_ok) {
    err(L"Could not read the file.");
    return false;
  }

  char name[121], endpoint[256], diagnostic[256] = {};
  attachment_basename(path, name);
  channelpath(endpoint, channel, "/messages");
  message_payload(caption, reply);
  int status = rc_upload(endpoint, token, payload, name, bytes.get(), read, raw,
                         RAW, diagnostic, sizeof diagnostic, progress);
  wipe(payload, sizeof payload);
  if (status >= 200 && status < 300)
    return true;
  if (status == 401)
    authfailed = true;
  if (diagnostic[0])
    toW(diagnostic, result, 65536);
  else
    err(L"Discord rejected the upload. Check bot permissions and file limits.");
  wa(result, L" Send unconfirmed. Check Latest before retrying.", 65536);
  return false;
}

static bool download_file(PC url, PCW path, RcTransferProgress progress) {
  char diagnostic[256] = {};
  const int capacity = (int)RC_FILE_LIMIT + 1;
  std::unique_ptr<char[]> bytes(new (std::nothrow) char[capacity]);
  if (!bytes) {
    err(L"Could not allocate the download buffer.");
    return false;
  }
  size_t size = 0;
  int status = rc_download(url, bytes.get(), capacity, &size, diagnostic,
                           sizeof diagnostic, progress);
  if (status != 200) {
    if (diagnostic[0])
      toW(diagnostic, result, 65536);
    else
      err(L"Attachment unavailable. Refresh to obtain a new download link.");
    return false;
  }
  HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, 0);
  if (file == INVALID_HANDLE_VALUE) {
    rc_log("Transfer", "Could not create download file (Win32 %lu)",
           GetLastError());
    err(L"Could not create the file. Choose an unused filename.");
    return false;
  }
  DWORD written = 0;
  bool ok = WriteFile(file, bytes.get(), (DWORD)size, &written, 0) != FALSE;
  if (!ok)
    rc_log("Transfer", "Could not write download file (Win32 %lu)",
           GetLastError());
  CloseHandle(file);
  if (!ok || written != size) {
    DeleteFileW(path);
    err(L"Could not save the complete attachment.");
    return false;
  }
  rc_log("Transfer", "Saved %lu bytes", (unsigned long)size);
  err(L"Attachment saved.");
  return true;
}
