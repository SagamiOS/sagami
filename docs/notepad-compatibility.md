# Notepad compatibility

Goal: run a real Windows editor program (Notepad.exe class) on the
SagamiOS Win32 runtime, reusing the existing PE loader, Win32 API,
GUI, GDI and COM foundation. Explorer.exe work is paused while
Notepad is the main verification target.

Notepad.exe itself is Microsoft copyrighted material. It is
**never bundled with SagamiOS, never committed to this repository,
and never redistributed** (including in a release ISO, and
including temporary verification ISOs). Testing uses a copy from
your own licensed Windows installation, kept outside the
repository. The built-in fallback UI strings, accelerator table
and menu used when the program's `.mui` resource file is absent
are the compatibility layer's own, not copied Microsoft
resources.

## Result (2026-12-30)

The real `notepad.exe` (FileVersion 10.0.19041.5794, 200,704
bytes) **runs on SagamiOS in QEMU**: the window is created and
shown with its File/Edit/Format/View/Help menu bar, the message
loop runs, the File menu opens, and typed text
("hello sagami" / "notepad works") appears in the edit area.
The verification harness then closes it with Escape and it exits
with code 0.

Verification stages, kept separate as required:

| Stage | State |
|---|---|
| Build (`make all`, warnings as errors) | PASS, zero warnings |
| API resolution (301 imports) | PASS, 301/301 implemented, 0 stubs |
| PE load (relocations, delay-load, entry) | PASS |
| Process initialisation (CRT startup, TEB/PEB, GS) | PASS |
| GUI creation (window, edit control, status bar, menu) | PASS |
| Real Notepad operation (menu open, typing, text display) | PASS in QEMU |
| Clipboard (Ctrl+A/C/V), multiline scroll | PASS in QEMU |
| Ctrl+S save dialog, file written | PASS in QEMU |
| Ctrl+O open dialog, saved content reopened | PASS in QEMU |
| Save-changes prompt (TaskDialogIndirect, comctl32 #345) | shown in QEMU |
| Japanese kana display | PASS in QEMU (kanji not yet) |
| Windows real-hardware run | not verified |

Known differences that remain:

- The window title shows `- Notepad` without "Untitled" or the
  file name in the measured run; the fallback string ids are
  approximate because the real strings live in
  `notepad.exe.mui`, which is not present. The fallback menu
  and accelerator command ids now match the program's measured
  command ids (New/Open/Save/Save As/Page Setup/Print/Exit
  1-7, Undo 16, Find/Find Next/Replace/Go To/Select All/
  Time-Date 21-26, Cut/Copy/Paste/Delete as WM_CUT/WM_COPY/
  WM_PASTE/WM_CLEAR 768-771).
- Japanese kana and full-width punctuation render with real
  glyphs (Noto Sans CJK JP subset, U+3000-30FF and
  U+FF01-FF9F); kanji are not in the subset yet and display
  as `?`. The text itself round-trips as UTF-16/UTF-8.
- The status bar is created and receives its parts/text, but its
  on-screen placement is not yet confirmed visually.
- Printing, property-store and internet-session delay-load APIs
  fail honestly (no spooler / property store / session), they do
  not fake success.
- C++ exception unwinding is not implemented; `_CxxThrowException`
  reports and exits instead of unwinding, and the frame handlers
  return "continue search".

## Dependency analysis (measured, not guessed)

`tools/pe-imports.py` on the real file: PE32+ x86-64, Windows
GUI, entry RVA `0x23bd0`, image size `0x38000`, sections
`.text .rdata .data .pdata .didat .rsrc .reloc`, resources
present, no TLS, not .NET, `GUARD_CF` enabled. The `.rsrc` is
small (MUI configuration, version, manifest); menus, strings and
accelerators live in the external MUI file, and settings live
under `Software\Microsoft\Notepad` in the registry.

At the start of this phase: 301 imports, 141 implemented, 160
missing. At the end: **301 implemented, 0 missing**.

| DLL | Imports |
|---|---|
| KERNEL32 | 82 |
| USER32 | 69 |
| GDI32 | 22 |
| api-ms-win-crt-private-l1-1-0 | 35 |
| api-ms-win-crt-runtime / string | 7 |
| api-ms-win-core-com / shlwapi / shcore / rtlsupport / errorhandling / processthreads / profile / sysinfo / interlocked / libraryloader / winrt-string / synch / winrt-error / string / winrt / eventing | 31 |
| COMCTL32 (incl. ordinal #345) | 2 |
| ADVAPI32 (delay) | 18 |
| COMDLG32 (delay) | 9 |
| SHELL32 (delay) | 8 |
| WINSPOOL (delay) | 3 |
| PROPSYS (delay) | 2 |
| urlmon (delay) | 1 |

Classification of the formerly missing 160: all are now
implemented in the runtime (some as honest failures where the
subsystem does not exist, listed above). None remain
"stub only" or "unknown whether needed" for this binary;
ordinal imports (#170 shcore, #345 comctl32 `DefSubclassProc`)
resolve through `#<ordinal>` symbol registrations.

## What was implemented

- **Kernel GS / TEB / PEB**: per-process user GS base (syscall
  39, scheduler switch, Linux `arch_prctl`), TEB/PEB/process
  parameters installed before TLS callbacks and entry, so CRT
  startup (`gs:0x30`) works.
- **CRT private APIs** (`win32_crt.h`): errno/commode, app type,
  wide argv/environment configuration, `_initterm(_e)`,
  onexit/atexit, exit paths, purecall/invalid-parameter,
  wide string helpers, `__stdio_common_vswprintf`, and honest
  non-unwinding exception entry points.
- **Notepad-class Win32 APIs** (`win32_notepad.h`): `.rsrc`
  parsing (find/load/size/lock, RT_STRING, RT_DIALOG,
  RT_ACCELERATOR, RT_MENU, RT_BITMAP), locale/code-page,
  `FormatMessageW` (system/from-string, `%1`..`%9`,
  allocate-buffer), mutex/semaphore/event Ex forms, threadpool
  timers, heap/local memory, file attributes/information,
  `SetEndOfFile`, delay-load helpers, DPI, dialog helpers,
  window-long/system-menu, accelerators, dialog creation and
  `IsDialogMessage`, GDI map modes and coordinate conversion,
  font face/enumeration, status bar (`CreateStatusWindow`,
  SB_*), subclassing (`DefSubclassProc`, `SetWindowSubclass`),
  common dialogs (open/save over the mapped directory,
  find/replace with the registered message, choose-font;
  print/page-setup fail honestly), registry delay-load forms,
  ETW no-ops, shell/propsys/urlmon/winspool delay-load forms,
  COM GUID/wait, WinRT activation failure, HSTRING, shcore DPI.
- **EDIT control**: 8 KiB text, selection, modified flag, limit,
  caret, undo snapshot, EM_* message set, UTF-16 string
  conversion on the W entry points, keyboard entry through
  `EM_REPLACESEL` so selection/modify/undo stay consistent.
- **Class menus**: `lpszMenuName` is kept at registration and
  loaded for top-level windows, as Windows does.

## Loader and runtime bugs found by the real binary

Each of these stopped the real program and is fixed:

1. Delay-load terminator descriptor was VA-adjusted before the
   all-zero check, turning it into a bogus descriptor.
2. Stub reuse compared `"dll!name"` against a bare name, so
   every repeated import consumed a new stub slot.
3. The stub code page stayed RX after the first program, so the
   next program in the same terminal faulted generating stubs.
4. `GetModuleHandleW("ntdll.dll")` returned NULL.
5. `FORMAT_MESSAGE_FROM_STRING` was tested against the wrong
   flag bit (0x800 instead of 0x400), so the title became a
   system message.
6. Ordinal imports were always stubbed; they now resolve
   through `#<ordinal>` registrations.
7. Threadpool timer callbacks were not delivered while a wait
   slept, and absolute FILETIME due times fired immediately,
   running callbacks in the wrong context.
8. `EM_CHARFROMPOS` returned -1 and then dereferenced the
   packed-coordinate form as a pointer; both stopped the
   editor. It now computes character/line from either form.
9. Module handles were integer tags; the delay-load helper
   dereferences a module handle as an image base and reads the
   MZ/PE headers. Handles now point at small fake PE images
   with valid headers and an empty export directory.

## Tests

`userland/win32/tests/notepad_api_test.c` was added (DLL
loading and dynamic resolution including ntdll, resources,
`FormatMessage`, COM initialisation and GUID creation, file
write/truncate/read-back, EDIT EM_* behaviour, status bar
parts/text, system menu, font drawing and mapping mode). The
test set is now 32 programs; `build-tests.sh` also builds the
comdlg32 import library. All 32 build as PE32+; in QEMU the new
test plus `keyboard`, `gui_gdi_com_test`, `hello` and `menu`
pass (exit code 0). A full 32-program harness run was not
completed in this phase, so no all-tests pass is claimed.

Reproduce the Notepad check with your own licensed copy:

```sh
python3 scripts/verify-win32-qemu.py \
    --exe /path/to/notepad.exe --name notepad \
    --out /tmp/notepad-verify
```

The harness embeds the program in a temporary ISO, drives it
(menu click, typing), takes framebuffer screenshots, and
restores the tree afterwards. That ISO must not be distributed.

## Text rendering and editing follow-up (2026-12-30)

The edit-area text looked dirty because glyphs baked at 17px
height were nearest-neighbour shrunk to the 15px Win32 text
height, dropping rows and columns. `w32_draw_text` now
area-averages the covered source pixels with a mild gamma
lift, and advance widths round instead of truncating.

Also implemented and verified with the real program in QEMU:
Ctrl+A-Z keys from PS/2 and USB HID, a real clipboard
(CF_TEXT/CF_OEMTEXT/CF_UNICODETEXT), EDIT selection highlight,
caret movement and scrolling, the `#32770`/`Dialog` predefined
dialog class so the common open/save dialogs appear, and
`TaskDialogIndirect` (comctl32 ordinal 345, previously
mis-mapped) for the save-changes prompt with Save / Don't
Save / Cancel. The verification plan in
`scripts/verify-win32-qemu.py` drives typing, clipboard,
scrolling, Ctrl+S save, Ctrl+O reopen, and the save-changes
prompt, taking a framebuffer screenshot at each stage.

## Font scaling, selection and caret follow-up (2026-12-31)

Font scaling is now consistent at any size: width measurement
and drawing share the same per-character advance rounding, so
caret and selection positions land on the drawn glyphs instead
of drifting on long lines. `WM_SETFONT`/`WM_GETFONT` are real:
the EDIT (and other controls) render at the set font's height,
weight, italic and underline, with line height, selection
highlight and caret size following it, and text clipped to the
control interior. `CreateFont` keeps weight/italic/underline,
bold is a second strike, `TextOutW`/`GetTextExtentPoint32W`
convert UTF-16 to UTF-8 so kana measures and draws as glyphs,
and `GetTextMetrics` reports measured widths and the font's
weight/style.

Selection and caret behaviour matches Windows more closely:
clicking in an EDIT places the caret at the nearest character,
dragging extends the selection, double-click selects the word,
the single-line EDIT shows the selection and scrolls
horizontally to keep the caret visible, a selection that
includes the newline highlights past the line end, and the
insertion caret blinks (530 ms, phase reset on input) at the
active end of the selection. Arrow keys move by character
(UTF-8 aware), Ctrl+Left/Right jump by word, Backspace/Delete
remove a whole character, and caret movement scrolls the
caret into view. `EM_POSFROMCHAR`, `EM_CHARFROMPOS` (real font
metrics, nearest-character) and `EM_GETFIRSTVISIBLELINE` are
implemented, as are the application caret APIs `CreateCaret`,
`DestroyCaret`, `SetCaretPos`, `GetCaretPos`, `ShowCaret`,
`HideCaret`, `GetCaretBlinkTime` and `SetCaretBlinkTime`.
