# Win32 compatibility

SagamiOS can run real 64-bit Windows programs (PE32+ `.exe` files)
through a Win32 compatibility runtime in the terminal userland. The
program's own machine code executes; its imports of `user32.dll`,
`gdi32.dll` and `kernel32.dll` are resolved to a compatibility layer
that creates real window objects, runs the message loop, and draws
the window — including a Windows 7 Aero frame (pale glass caption and side
frame, equal-width caption buttons inset from the top and right
edges with the Aero glass-band gradient, rounded corners) whose
colours and proportions were sampled from a reference Aero
window — into the
desktop client window. It is the same idea as Wine: the application
is genuine, the system DLLs are reimplemented.

## Trying it

In the Terminal:

```text
win32                  run the bundled sample program
win32 /tmp/app.exe     run a PE program from the filesystem
win32 --help           usage
```

The bundled sample (`userland/win32/sample.c`) is a classic
`RegisterClass` / `CreateWindowEx` / message-loop program with
buttons, `WM_PAINT` GDI drawing (`TextOutA`, `DrawTextA`,
`Rectangle`) and `MessageBoxA`. It is compiled to a real PE32+ with
clang + lld-link (`userland/win32/build-sample.sh`, no Windows SDK)
and embedded Base64 so the repository stays text-only.

Escape or the red close button quits the program and returns to the
shell. The caption can be dragged to move the window.

## What is implemented

- **PE loader** (`win32_pe.h`): MZ/PE signature checks, section
  mapping into a memfd arena, base relocations (DIR64/HIGHLOW),
  import and delay-load import resolution, TLS callbacks, entry
  called as `WinMain(hInstance, NULL, cmdline, SW_SHOW)`. Section
  permissions are applied with the `mprotect` syscall (W^X: a
  section is writable or executable, not both).
- **user32** (`win32_api.h`, `win32_render.h`): window classes,
  `CreateWindowEx` (top-level and child), `ShowWindow`,
  `UpdateWindow`, `InvalidateRect`, `BeginPaint`/`EndPaint`,
  `GetMessage`/`PeekMessage`/`TranslateMessage`/`DispatchMessage`
  with synthesised `WM_PAINT`, `WM_COMMAND`, `WM_TIMER`,
  `WM_MOUSEMOVE`/button/key/char messages, `SetTimer`/`KillTimer`,
  `MessageBox` as a real modal Aero dialog (icons, button sets,
  Enter/Escape), `DrawText` with wrapping, `FillRect`, system
  colours/metrics, focus/capture, `wsprintfA/W`.
- **Controls**: BUTTON (push/default/checkbox/radio/group box),
  STATIC, EDIT (typing, backspace, password, multiline), LISTBOX,
  COMBOBOX, SCROLLBAR, with the usual `LB_*`/`CB_*`/`EM_*`/`BM_*`
  messages and `WM_COMMAND` notifications.
- **gdi32** (`win32_gdi.h`): brushes, pens, fonts, bitmaps, memory
  DCs, `TextOut`, `Rectangle`, `Ellipse`, `RoundRect`, lines,
  polygons, `BitBlt`/`StretchBlt`/`PatBlt`, `StretchDIBits`,
  `SetPixel`/`GetPixel`, stock objects, text metrics.
- **kernel32** (`win32_kernel.h`): `ExitProcess`, module/command
  line, tick count, `Sleep`, heap and `VirtualAlloc`, string
  helpers, version (reports Windows 7 SP1), performance counter,
  system/local time, environment variables, and file I/O mapped
  onto the VFS (`C:\...` and relative paths resolve under `/tmp`,
  so files a program writes are visible from the shell).
  `LoadLibrary`/`GetProcAddress` resolve against the same table.
- **CRT subset** (`win32_misc.h`): the common `msvcrt`/`ucrtbase`
  memory/string functions, `malloc` family, `printf`/`sprintf`/
  `snprintf` (assembly thunks collect the MS x64 variadic
  arguments), `exit`/`abort`.

Unimplemented imports do not stop the program from loading: they
get a stub that returns 0, the count is printed at load time, and
each stub names itself on the terminal when first called, so the
gap is visible instead of hidden.

## Limits (honest list)

- **64-bit only.** 32-bit PE programs and .NET assemblies are
  rejected with a clear message.
- **No SEH.** `.pdata` is ignored; a program that faults or relies
  on structured exception handling will fault.
- **CRT startup.** Programs linked `/nodefaultlib`, or whose entry
  point is `WinMain` itself, run. Programs that need deep CRT
  runtime state before `WinMain` (`__getmainargs`, `_set_app_type`,
  static initialisers run by the CRT's own entry point, MinGW CRT)
  are not emulated yet. In practice this means small self-contained
  Win32 programs work, while large C++ applications (for example
  7-Zip's GUI) do not run yet.
- **One top-level window** is composited (the first visible one);
  additional top-level windows are tracked but not shown.
  Minimise/maximise buttons are drawn but do not resize the window.
- **Menus** are recorded (`CreateMenu`/`AppendMenu`/`SetMenu`
  succeed) but no menu bar or popup is drawn yet.
- **Resource dialogs** (`.rsrc` templates, `DialogBoxParam`) and
  bitmap/icon resources are not parsed; `LoadBitmap` fails cleanly.
- **Threads** are not started (`CreateThread` fails honestly);
  events/mutexes/critical sections are single-thread no-ops.
- **Clipboard, audio, networking, COM/OLE, registry** are not
  implemented; calls fail or stub as described above.
- Text is drawn with the bundled M PLUS 1 font; only ASCII glyphs
  exist, so non-ASCII text shows as missing glyphs. Wide (`W`) API
  variants convert through ASCII.
- Program files are limited to 8 MiB, images to 32 MiB.

## Layout

```text
userland/win32/                 sample program source + .def files
userland/apps/terminal/
  win32_command.h               `win32` shell command
  win32_pe.h                    PE loader + import stubs
  win32_symbols.h               import resolution table
  win32_api.h                   user32: windows, messages, input
  win32_render.h                window model + Aero/control drawing
  win32_gdi.h                   heap + GDI objects/drawing
  win32_kernel.h                kernel32: process, memory, files
  win32_misc.h                  menus, dialogs, wsprintf, CRT subset
  win32_sample.h                embedded sample .exe (Base64)
```

The kernel side is small: a `mprotect` syscall (page permissions,
W^X preserved) and a raw-chrome display mode that lets the client
frame carry its own window decoration instead of the desktop's.
