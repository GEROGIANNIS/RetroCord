#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p tmp ../preview
cross=${PREVIEW_CROSS:-i686-w64-mingw32}
if command -v "$cross-g++" >/dev/null 2>&1; then
 "$cross-g++" -std=c++11 -Os -s -march=i486 -mno-sse -mno-sse2 -mno-mmx \
  -fno-exceptions -fno-rtti -fno-stack-protector -fno-builtin \
  -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables \
  -ffunction-sections -nostdlib -mwindows ../src/preview.cpp \
  -Wl,--no-insert-timestamp,--entry=_start@0,--gc-sections,--major-subsystem-version,5,--minor-subsystem-version,1,--major-os-version,5,--minor-os-version,1 \
  -lkernel32 -luser32 -lgdi32 -lws2_32 -o ../preview/RetroCord-Offline-Preview.exe
 OBJDUMP="$cross-objdump" bash audit-pe.sh preview/RetroCord-Offline-Preview.exe build/preview-audit
 exit
fi
cd tmp
make_lib(){ dll=$1; shift; { printf 'LIBRARY %s.dll\nEXPORTS\n' "$dll"; for x in "$@"; do name=${x%:*}; bytes=${x#*:}; printf '_%s@%s == %s\n' "$name" "$bytes" "$name"; done; } > "$dll.def"; lld-link /lib /def:"$dll.def" /machine:x86 /out:"$dll.lib"; }
make_lib kernel32 ExitProcess:4 GetModuleHandleW:4 GetLastError:0 GetTickCount:0 Sleep:4 MultiByteToWideChar:24 WideCharToMultiByte:32 GetStdHandle:4 ReadConsoleW:20 WriteConsoleW:20 GetConsoleMode:8 SetConsoleMode:8 CloseHandle:4 WaitForSingleObject:8 CreateThread:24
make_lib user32 RegisterClassW:4 CreateWindowExW:48 DefWindowProcW:16 ShowWindow:8 UpdateWindow:4 GetMessageW:16 TranslateMessage:4 DispatchMessageW:4 PostQuitMessage:4 PostMessageW:16 LoadCursorW:8 MoveWindow:24 GetClientRect:8 SetWindowTextW:8 GetWindowTextW:12 SendMessageW:16 EnableWindow:8 MessageBoxW:16 DestroyWindow:4 IsDialogMessageW:8
make_lib gdi32 GetStockObject:4
make_lib advapi32 SystemFunction036:8
make_lib winhttp WinHttpOpen:20 WinHttpSetOption:16 WinHttpSetTimeouts:20 WinHttpConnect:16 WinHttpOpenRequest:28 WinHttpSendRequest:28 WinHttpReceiveResponse:8 WinHttpQueryHeaders:24 WinHttpReadData:16 WinHttpCloseHandle:4
make_lib ws2_32 WSAStartup:8 WSACleanup:0 socket:12 closesocket:4 inet_addr:4 htons:4 connect:12 bind:12 listen:8 accept:12 recv:16 send:16 shutdown:8 setsockopt:20 ioctlsocket:12 select:20 getsockopt:20
for app in preview; do
 clang++ --target=i686-pc-windows-msvc -march=i386 -std=c++11 -Oz -fno-exceptions -fno-rtti -fno-stack-protector -fno-builtin -mno-stack-arg-probe -c ../../src/$app.cpp -o "$app.obj"
 if [ "$app" = preview ]; then out=RetroCord; sub=windows; else out=RetroCordBridge; sub=console; fi
 lld-link /entry:start /subsystem:$sub,5.01 /osversion:5.1 /nodefaultlib /machine:x86 /stack:1048576,1048576 /dynamicbase /nxcompat /out:../../preview/RetroCord-Offline-Preview.exe "$app.obj" kernel32.lib user32.lib gdi32.lib advapi32.lib ws2_32.lib
done
