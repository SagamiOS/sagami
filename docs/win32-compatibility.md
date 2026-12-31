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
- **SEH.** Table-driven x64 structured exception handling is
  implemented (`win32_seh.h`): .pdata walk, RaiseException,
  C++ throw/catch through __CxxFrameHandler3 and the compressed
  FuncInfo4 __CxxFrameHandler4, __try/__except/__finally
  through __C_specific_handler, RtlLookupFunctionEntry /
  RtlVirtualUnwind / RtlUnwindEx / RtlCaptureContext. Limits:
  only the loaded image has unwind tables (handlers below
  runtime frames are not found), hardware faults are not
  delivered as exceptions, and vectored handlers do not run.
- **CRT startup.** Programs linked `/nodefaultlib`, or whose entry
  point is `WinMain` itself, run. Programs that need deep CRT
  runtime state before `WinMain` (`__getmainargs`, `_set_app_type`,
  static initialisers run by the CRT's own entry point, MinGW CRT)
  are not emulated yet. In practice this means small self-contained
  Win32 programs work, while large C++ applications (for example
  7-Zip's GUI) do not run yet.
- **Multiple top-level windows** are composited in Z-order with
  focus switching, minimise (with a taskbar strip to restore),
  maximise/restore and frame-edge resize.
- **Menus** are drawn (menu bar, popups, nested submenus, check
  marks, radio items, default items, item bitmaps/icons,
  separators, shortcuts, disabled items, ellipsized long labels)
  and deliver `WM_COMMAND`, `WM_INITMENU`, `WM_INITMENUPOPUP`,
  `WM_MENUSELECT`, `WM_MENUCHAR`, `WM_UNINITMENUPOPUP`,
  `WM_MENUCOMMAND` (with `MNS_NOTIFYBYPOS`), `WM_CANCELMODE` and
  `WM_ENTERMENULOOP`/`WM_EXITMENULOOP`, in Windows delivery order.
  `WM_INITMENUPOPUP` is sent before the popup is sized or shown, so
  the handler can rebuild it. Keyboard navigation works:
  Alt or F10 enters menu-bar mode, then access keys, arrows,
  Home/End, Enter and Escape behave as in Windows (the desktop
  delivers key presses only, so Alt is a tap, not a held modifier,
  and Ctrl+letter shortcut text is display-only).
  `MENUITEMINFO`/`MENUINFO` (`InsertMenuItem`, `Set/GetMenuItemInfo`,
  `CheckMenuRadioItem`, `Get/SetMenuDefaultItem`, `Get/SetMenuInfo`,
  `EndMenu`) are implemented with the standard 64-bit layouts;
  `LoadMenu` fails cleanly because `.rsrc` is not parsed.
  `TrackPopupMenu` honours the `TPM_*ALIGN`, `TPM_RETURNCMD`,
  `TPM_NONOTIFY` and `TPM_RIGHTBUTTON` flags and clamps to the
  frame edge; right-clicking a client area delivers
  `WM_CONTEXTMENU` with screen coordinates. There is no standard
  Windows "hidden menu item" state; an internal extension flag
  (`0x00010000`) hides an item from layout and navigation.
  Check-mark bitmaps (`hbmpChecked`/`hbmpUnchecked`), `HBMMENU_*`
  system bitmaps and owner-draw items (`WM_MEASUREITEM`/
  `WM_DRAWITEM`) are painted; the menu font/DPI are fixed
  (M PLUS 1 at 96 DPI, matching `GetDeviceCaps` LOGPIXELS).
- **Resource dialogs** (`.rsrc` templates, `DialogBoxParam`) and
  bitmap/icon resources are not parsed; `LoadBitmap` fails cleanly.
- **Threads** are not started (`CreateThread` fails honestly);
  events/mutexes/semaphores keep real signalled state and waits
  time out as in Windows, critical sections are single-thread.
- **COM/OLE, Shell and registry basics** live in `win32_shell.h`:
  apartment init, class registration, `CoCreateInstance` for
  registered classes only, known-folder paths, PIDLs, an in-memory
  registry and honest `ShellExecuteEx` failure. See
  `docs/explorer-compatibility.md` for the Explorer roadmap and the
  exact differences. Clipboard and audio are not implemented.
- Text is drawn with the bundled M PLUS 1 font; only ASCII glyphs
  exist, so non-ASCII text shows as missing glyphs. Wide (`W`) API
  variants convert through ASCII.
- Program files are limited to 8 MiB, images to 32 MiB.

## Test programs

`userland/win32/tests/` holds small test programs, one per
feature area, built the same way as the sample
(`userland/win32/tests/build-tests.sh`, clang + lld-link, no
Windows SDK; the `.exe` files go to a temporary directory, not
the repository):

| File | Covers |
| --- | --- |
| `hello.c` | Class registration, window creation, first `WM_PAINT` |
| `gdi_drawing.c` | `Rectangle`/`Ellipse`/`RoundRect`/`Polygon`, pen lines, `FillRect`, `SetPixel` |
| `button.c` | BUTTON controls and `WM_COMMAND` |
| `messagebox.c` | `MB_OK` / `MB_YESNO` / `MB_OKCANCEL` return values |
| `menu.c` | Menu bar construction and `WM_COMMAND` handling |
| `timer.c` | `SetTimer` / `WM_TIMER` / `KillTimer` |
| `child_window.c` | Custom-class `WS_CHILD` windows, per-child painting and clicks |
| `keyboard.c` | `WM_CHAR` typing and `WM_KEYDOWN` arrow keys |
| `menu_basic.c` | Menu bar, `InsertMenuItem`, `WM_COMMAND` |
| `menu_nested.c` | Multi-level submenus |
| `menu_checked.c` | Checked items, `Set/GetMenuItemInfo` round-trip |
| `menu_disabled.c` | Disabled/grayed items, `EnableMenuItem` |
| `menu_keyboard.c` | Alt/F10 + arrows + Enter menu operation |
| `menu_context.c` | `WM_CONTEXTMENU` + `TrackPopupMenu` |
| `menu_dynamic.c` | Runtime insert/modify/delete of items |
| `menu_icon.c` | `hbmpItem` bitmap in the menu gutter |
| `menu_radio.c` | `CheckMenuRadioItem` radio group |
| `menu_unicode.c` | Wide (`W`) menu APIs |

Each test shows `PASS` / `Pending` / `FAIL` on screen and reports
the same result as its exit code when the window closes
(`0` = PASS, `1` = setup failure, `2` = closed before passing).
Run one from the Terminal with `win32 /tmp/<name>.exe` after
copying it into the filesystem.

One honest note: in the keyboard test Escape closes the window,
as it does for any program here, so Escape is not part of that
test. The menu tests are real PE32+ programs; building them
verifies the API surface, and running them on Windows verifies
the same code against the real Win32 API, which is not the same
as having run them on SagamiOS.

## Layout

```text
userland/win32/                 sample program source + .def files
userland/win32/tests/           Win32 test programs + build script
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
