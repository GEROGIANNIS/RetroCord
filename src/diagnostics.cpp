#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include "diagnostics.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace {
constexpr DWORD max_log_bytes = 1024 * 1024;
wchar_t log_path[MAX_PATH], previous_path[MAX_PATH];
// Available for the lifetime of the process, including worker shutdown.
HANDLE log_mutex;

HANDLE open_log() {
  return CreateFileW(log_path, FILE_APPEND_DATA | FILE_READ_ATTRIBUTES,
                     FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0,
                     OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
}

void append(const char *line, DWORD length) {
  HANDLE file = open_log();
  if (file == INVALID_HANDLE_VALUE)
    return;
  LARGE_INTEGER size;
  if (!GetFileSizeEx(file, &size)) {
    CloseHandle(file);
    return;
  }
  if (size.QuadPart > max_log_bytes - length) {
    CloseHandle(file);
    if (!MoveFileExW(log_path, previous_path, MOVEFILE_REPLACE_EXISTING))
      return;
    file = open_log();
    if (file == INVALID_HANDLE_VALUE)
      return;
  }
  DWORD written;
  WriteFile(file, line, length, &written, 0);
  CloseHandle(file);
}
} // namespace

void rc_log_initialize() {
  wchar_t directory[MAX_PATH] = {};
  if (FAILED(SHGetFolderPathW(0, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, 0,
                              SHGFP_TYPE_CURRENT, directory)) ||
      !directory[0])
    return;
  const wchar_t folder[] = L"\\RetroCord";
  const wchar_t filename[] = L"\\RetroCord.log";
  const wchar_t previous[] = L"\\RetroCord.previous.log";
  size_t end = std::wcslen(directory);
  if (end + ARRAYSIZE(folder) - 1 + ARRAYSIZE(previous) > MAX_PATH)
    return;
  std::memcpy(directory + end, folder, sizeof folder);
  end += ARRAYSIZE(folder) - 1;
  if (!CreateDirectoryW(directory, 0) && GetLastError() != ERROR_ALREADY_EXISTS)
    return;

  // Two instances using the same profile also share its rotation lock.
  DWORD key = 2166136261u;
  for (const wchar_t *p = directory; *p; ++p)
    key = (key ^ *p) * 16777619u;
  wchar_t mutex_name[] = L"Global\\RetroCord.Diagnostics.00000000";
  const wchar_t hex[] = L"0123456789ABCDEF";
  for (size_t digit = 0; digit < 8; ++digit) {
    mutex_name[ARRAYSIZE(mutex_name) - 2 - digit] = hex[key & 15];
    key >>= 4;
  }
  log_mutex = CreateMutexW(0, FALSE, mutex_name);
  if (!log_mutex)
    return;

  std::memcpy(log_path, directory, end * sizeof(wchar_t));
  std::memcpy(log_path + end, filename, sizeof filename);
  std::memcpy(previous_path, directory, end * sizeof(wchar_t));
  std::memcpy(previous_path + end, previous, sizeof previous);
}

const wchar_t *rc_log_path() { return log_path[0] ? log_path : 0; }

void rc_log(const char *category, const char *format, ...) {
  if (!log_mutex)
    return;
  DWORD saved_error = GetLastError();
  SYSTEMTIME utc;
  GetSystemTime(&utc);
  char line[1024];
  int prefix = std::snprintf(
      line, sizeof line, "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ [%lu:%lu] [%s] ",
      (unsigned)utc.wYear, (unsigned)utc.wMonth, (unsigned)utc.wDay,
      (unsigned)utc.wHour, (unsigned)utc.wMinute, (unsigned)utc.wSecond,
      (unsigned)utc.wMilliseconds, GetCurrentProcessId(), GetCurrentThreadId(),
      category);
  if (prefix > 0 && prefix < (int)sizeof line - 2) {
    int capacity = (int)sizeof line - prefix - 2;
    va_list args;
    va_start(args, format);
    int count = std::vsnprintf(line + prefix, capacity, format, args);
    va_end(args);
    if (count >= 0) {
      int end = prefix + (count < capacity ? count : capacity - 1);
      line[end++] = '\r';
      line[end++] = '\n';
      DWORD result = WaitForSingleObject(log_mutex, 100);
      if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED) {
        append(line, (DWORD)end);
        ReleaseMutex(log_mutex);
      }
    }
  }
  SetLastError(saved_error);
}
