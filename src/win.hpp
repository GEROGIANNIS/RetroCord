#pragma once
#ifdef RC_WOLFSSL
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
typedef wchar_t W;
typedef const W *PCW;
typedef const char *PC;
#define CALL WINAPI
#else
// Minimal Win32 declarations for the freestanding x86 build. No Windows SDK
// required.
typedef unsigned long DWORD;
typedef long LONG;
typedef unsigned short WORD;
typedef unsigned char BYTE;
typedef int BOOL;
typedef unsigned int UINT;
typedef unsigned int WPARAM;
typedef long LPARAM;
typedef long LRESULT;
typedef void *HANDLE;
typedef HANDLE HMENU;
typedef HANDLE HWND;
typedef HANDLE HINSTANCE;
typedef HANDLE HINTERNET;
typedef HANDLE HBRUSH;
typedef HANDLE HFONT;
typedef unsigned int SOCKET;
typedef wchar_t W;
typedef const W *PCW;
typedef const char *PC;
#define API extern "C" __declspec(dllimport)
#define CALL __stdcall
#define NULL 0
struct RECT {
  LONG left, top, right, bottom;
};
struct POINT {
  LONG x, y;
};
struct MSG {
  HWND hwnd;
  UINT message;
  WPARAM wParam;
  LPARAM lParam;
  DWORD time;
  POINT pt;
};
typedef LRESULT(CALL *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
struct WNDCLASS {
  UINT style;
  WNDPROC lpfnWndProc;
  int cbClsExtra, cbWndExtra;
  HINSTANCE hInstance;
  HANDLE hIcon, hCursor;
  HBRUSH hbrBackground;
  PCW lpszMenuName, lpszClassName;
};
typedef WNDCLASS WNDCLASSW;
struct SockAddr {
  short family;
  unsigned short port;
  unsigned long addr;
  char zero[8];
};
API void CALL ExitProcess(UINT);
API HANDLE CALL GetModuleHandleW(PCW);
API DWORD CALL GetLastError();
API DWORD CALL GetTickCount();
API void CALL Sleep(DWORD);
API int CALL MultiByteToWideChar(UINT, DWORD, PC, int, W *, int);
API int CALL WideCharToMultiByte(UINT, DWORD, PCW, int, char *, int, PC,
                                 BOOL *);
API HANDLE CALL GetStdHandle(DWORD);
API BOOL CALL ReadConsoleW(HANDLE, void *, DWORD, DWORD *, void *);
API BOOL CALL WriteConsoleW(HANDLE, const void *, DWORD, DWORD *, void *);
API BOOL CALL GetConsoleMode(HANDLE, DWORD *);
API BOOL CALL SetConsoleMode(HANDLE, DWORD);
API BOOL CALL CloseHandle(HANDLE);
API DWORD CALL WaitForSingleObject(HANDLE, DWORD);
API BOOL CALL DestroyWindow(HWND);
API BOOL CALL IsDialogMessageW(HWND, MSG *);
API HANDLE CALL CreateThread(void *, DWORD, DWORD(CALL *)(void *), void *,
                             DWORD, DWORD *);
API unsigned char CALL SystemFunction036(void *, DWORD);
API WORD CALL RegisterClassW(const WNDCLASS *);
API HWND CALL CreateWindowExW(DWORD, PCW, PCW, DWORD, int, int, int, int, HWND,
                              HANDLE, HINSTANCE, void *);
API LRESULT CALL DefWindowProcW(HWND, UINT, WPARAM, LPARAM);
API BOOL CALL ShowWindow(HWND, int);
API BOOL CALL UpdateWindow(HWND);
API BOOL CALL GetMessageW(MSG *, HWND, UINT, UINT);
API BOOL CALL TranslateMessage(const MSG *);
API LRESULT CALL DispatchMessageW(const MSG *);
API void CALL PostQuitMessage(int);
API BOOL CALL PostMessageW(HWND, UINT, WPARAM, LPARAM);
API HANDLE CALL LoadCursorW(HINSTANCE, PCW);
API BOOL CALL MoveWindow(HWND, int, int, int, int, BOOL);
API BOOL CALL GetClientRect(HWND, RECT *);
API BOOL CALL SetWindowTextW(HWND, PCW);
API int CALL GetWindowTextW(HWND, W *, int);
API LRESULT CALL SendMessageW(HWND, UINT, WPARAM, LPARAM);
API BOOL CALL EnableWindow(HWND, BOOL);
API int CALL MessageBoxW(HWND, PCW, PCW, UINT);
API HANDLE CALL GetStockObject(int);
API int CALL WSAStartup(WORD, void *);
API int CALL WSACleanup();
API SOCKET CALL socket(int, int, int);
API int CALL closesocket(SOCKET);
API unsigned long CALL inet_addr(PC);
API unsigned short CALL htons(unsigned short);
API int CALL connect(SOCKET, const SockAddr *, int);
API int CALL bind(SOCKET, const SockAddr *, int);
API int CALL listen(SOCKET, int);
API SOCKET CALL accept(SOCKET, SockAddr *, int *);
API int CALL recv(SOCKET, char *, int, int);
API int CALL send(SOCKET, PC, int, int);
API int CALL shutdown(SOCKET, int);
API int CALL setsockopt(SOCKET, int, int, PC, int);
API int CALL ioctlsocket(SOCKET, long, unsigned long *);
struct FdSet {
  UINT count;
  SOCKET fd[64];
};
struct TimeVal {
  long sec, usec;
};
API int CALL select(int, FdSet *, FdSet *, FdSet *, const TimeVal *);
API int CALL getsockopt(SOCKET, int, int, char *, int *);

#endif
