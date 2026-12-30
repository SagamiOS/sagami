# Explorer compatibility

Goal: run a real Windows shell program (Explorer.exe class) on the
SagamiOS Win32 runtime, with behaviour and appearance matching
Windows as closely as possible. "Exact match" is the target for
API return values, HRESULTs, structure layouts, vtable slot order
and message order; every place that still differs is listed
honestly below instead of being hidden behind a fake success.

Explorer.exe itself is Microsoft copyrighted material. It is
**never bundled with SagamiOS, never committed to this repository,
and never redistributed** (including in a release ISO). Testing
uses a copy extracted from your own licensed Windows installation
or ISO, kept outside the repository. See "Getting Explorer.exe
for local testing" below.

## Where things stand

The Win32 runtime (`userland/apps/terminal/win32_*.h`, see
[win32-compatibility.md](win32-compatibility.md)) already runs
small real PE32+ programs. A shell program needs much more than a
hello-window program: COM, the shell namespace, the registry,
common controls (list view, tree view, toolbar, rebar), process
launching, and resources. This document records the survey, the
foundation added for it, and the phase plan.

### Survey of the existing runtime

- **PE loader** (`win32_pe.h`): PE32+ x86-64 only; MZ/PE checks,
  section mapping into a memfd arena at a fixed address, DIR64 /
  HIGHLOW base relocations, import and delay-load import
  resolution, TLS callbacks, entry called as
  `WinMain(hInstance, NULL, cmdline, SW_SHOW)`. Section
  permissions go through the `mprotect` syscall (W^X). Limits:
  8 MiB program file, 32 MiB image, no SEH (`.pdata` ignored), no
  deep CRT startup (`__getmainargs`, `_set_app_type`, MinGW CRT),
  ordinal imports stubbed, `.rsrc` not parsed (so `LoadMenu`,
  `LoadBitmap`, resource dialogs fail cleanly), .NET rejected.
  Unimplemented imports get a per-name logging stub that returns
  0 and sets `ERROR_CALL_NOT_IMPLEMENTED`; the count is printed
  at load time. That stub log plus `tools/pe-imports.py` is how
  the missing-API list for a real binary is produced.
- **Import resolution** (`win32_symbols.h`): one flat table
  (~340 entries). DLL names are normalised (path, extension and
  case stripped; `api-ms-win-*` treated as kernel32), then an
  exact DLL+name match, then a name match in any DLL.
  `LoadLibraryA` returns a tag handle for known system DLLs
  (advapi32, shell32, comctl32, ole32, shlwapi, ...) even when
  they have no implementation yet; `GetModuleHandleA` only knows
  kernel32/user32/gdi32 so far. `GetProcAddress` resolves by
  name through the same table.
- **user32** (`win32_api.h`, `win32_render.h`, `win32_misc.h`):
  window classes, top-level and child windows composited in
  Z-order with a Windows 7 Aero frame, message loop with
  synthesised `WM_PAINT`/`WM_COMMAND`/`WM_TIMER`/mouse/key/char,
  BUTTON/STATIC/EDIT/LISTBOX/COMBOBOX/SCROLLBAR controls, menus
  (bar, popups, nested, check/radio, owner-draw recording,
  `MENUITEMINFO`/`MENUINFO` with standard 64-bit layouts,
  keyboard navigation, `TrackPopupMenu`), `MessageBox` as a real
  modal dialog, focus/capture, system colours/metrics,
  `wsprintfA/W`, accelerators. No SysListView32 / SysTreeView32 /
  ToolbarWindow32 / RebarWindow32 / msctls_* classes, no
  clipboard data path, no shell window or tray.
- **gdi32** (`win32_gdi.h`): bump heap (16 MiB arena, free is a
  no-op until program exit), brushes/pens/fonts/bitmaps, memory
  DCs, text, shapes, `BitBlt` family, `StretchDIBits`, stock
  objects, text metrics. Fixed 96 DPI, M PLUS 1 font, ASCII
  glyphs only (non-ASCII text is stored correctly and round-trips
  through the W APIs, but draws as `?`).
- **kernel32** (`win32_kernel.h`): process exit via
  setjmp/longjmp, module/command line, tick count, `Sleep`, heap
  and `VirtualAlloc`, version reporting Windows 7 SP1 (6.1.7601),
  performance counter, system/local time, a fixed environment
  (`PATH`, `TEMP=C:\Temp`, `SystemRoot=C:\Windows`,
  `USERNAME=user`, `COMPUTERNAME=SAGAMIOS`), file I/O mapped onto
  the VFS (`C:\foo\bar` and relative paths resolve under `/tmp`,
  so `C:\Users\user\Desktop` is `/tmp/Users/user/Desktop`),
  `FindFirstFileA` directory enumeration, `LoadLibrary` /
  `GetProcAddress`. Threads are not started (`CreateThread` fails
  honestly); the old `CreateEventA`/`CreateMutexA` returned
  constant handles and `WaitForSingleObject` always succeeded —
  `win32_shell.h` replaces those semantics (see below).
  No `CreateProcess`, no drive/volume model beyond the path
  mapping, one TLS slot.
- **CRT subset** (`win32_misc.h`): common `msvcrt`/`ucrtbase`
  memory/string functions, `malloc` family, `printf` family via
  assembly thunks, `exit`/`abort`.
- **ADVAPI32 / OLE32 / SHELL32 / registry / process**: before
  this work, none. The DLL names loaded as tags and every call
  hit the logging stub. That is the gap `win32_shell.h` starts
  to close.

## Foundation added: `win32_shell.h`

`userland/apps/terminal/win32_shell.h` is new and **not yet
connected** (the connection points are listed at the bottom of
the header and summarised below). It reuses the existing types,
bump heap, string helpers and the kernel32 path mapping, so
known folders, PIDLs and file APIs all agree on where
`C:\Users\user\Desktop` lives. Implemented, with Windows return
values / HRESULTs / layouts:

- **COM core**: `CoInitializeEx`/`CoInitialize`/`OleInitialize`
  with apartment rules (first call `S_OK`, nested same-mode
  `S_FALSE`, mode switch `RPC_E_CHANGED_MODE`, bad flags
  `E_INVALIDARG`), `CoUninitialize`, `CoTaskMemAlloc`/`Realloc`/
  `Free`, `StringFromGUID2` (39 including NUL),
  `CLSIDFromString`/`IIDFromString`, `StringFromCLSID/IID`.
  `CoCreateInstance`/`CoGetClassObject` only create registered
  classes; anything else is `REGDB_E_CLASSNOTREG`, aggregation
  is `CLASS_E_NOAGGREGATION`, calling before initialisation is
  `CO_E_NOTINITIALIZED`, non-in-process contexts are
  `REGDB_E_CLASSNOTREG`. `CoRegisterClassObject`/
  `CoRevokeClassObject` register a caller-supplied
  `IClassFactory` (AddRef/Release honoured).
- **One registered class**: `CLSID_ShellDesktop` as
  `IShellFolder` with the exact vtable order (IUnknown x3, then
  ParseDisplayName, EnumObjects, BindToObject, BindToStorage,
  CompareIDs, CreateViewObject, GetAttributesOf, GetUIObjectOf,
  GetDisplayNameOf, SetNameOf). ParseDisplayName, EnumObjects
  (real `IEnumIDList` over the VFS directory), BindToObject,
  CompareIDs (signed result in the HRESULT low word),
  GetAttributesOf (SFGAO_*) and GetDisplayNameOf (`STRRET_WSTR`,
  caller frees) work; BindToStorage / CreateViewObject /
  GetUIObjectOf / SetNameOf return `E_NOTIMPL`.
  `CLSID_ShellLink` and `Shell.Application` are deliberately
  **not** registered yet — they need `IShellLinkW`/`IPersistFile`
  and `IDispatch`, and faking them would be a dummy success.
- **Shell API**: `SHGetKnownFolderPath` / `SHGetKnownFolderIDList`
  (20 FOLDERIDs, `KF_FLAG_CREATE` creates the directory),
  `SHGetFolderPathW/A`, `SHGetSpecialFolderPathW/A`,
  `SHGetSpecialFolderLocation`, `SHGetDesktopFolder`,
  `SHParseDisplayName`, PIDL helpers (`ILCreateFromPathW/A`,
  `ILClone`, `ILCombine`, `ILGetSize`, `ILIsEqual`, `ILIsParent`,
  `ILFindLastID`, `ILRemoveLastID`, `ILFree`),
  `SHGetPathFromIDListW/A/Ex`, `SHGetFileInfoW/A`
  (display name, type name, SFGAO attributes,
  `SHGFI_USEFILEATTRIBUTES`, `SHGFI_PIDL`; missing file returns
  0 with `ERROR_FILE_NOT_FOUND`), `SHFileOperationW/A`
  (single-file copy/move/delete/rename), `SHCreateDirectoryExW`,
  `CommandLineToArgvW` (standard quoting).
- **ShellExecute**: `ShellExecuteExW/A` and `ShellExecuteW/A`
  cannot launch anything yet (one PE program at a time, no
  association table). Missing file: `FALSE` +
  `ERROR_FILE_NOT_FOUND` + `hInstApp = SE_ERR_FNF (2)`. Unknown
  verb / URL: `ERROR_NO_ASSOCIATION` + `SE_ERR_NOASSOC (31)`.
  Existing file: `FALSE` + `ERROR_CALL_NOT_IMPLEMENTED (120)`,
  `hProcess = NULL`. Nothing pretends to have launched.
- **Registry (advapi32)**: in-memory tree with
  `RegOpenKeyExW/A`, `RegCreateKeyExW/A` (disposition),
  `RegQueryValueExW/A` (`ERROR_MORE_DATA` sizing),
  `RegSetValueExW/A`, `RegDeleteValueW/A`, `RegDeleteKeyW/A`,
  `RegEnumKeyExW`, `RegEnumValueW`, `RegQueryInfoKeyW`,
  `RegCloseKey`, `RegFlushKey`. Predefined roots keep their
  Windows values. Seeded consistently with the rest of the
  runtime: `HKLM\...\Windows NT\CurrentVersion` (Windows 7
  Professional, 6.1, 7601), user and common `Shell Folders`.
  No file associations are seeded, because no associated program
  exists yet. Token APIs fail with `ERROR_CALL_NOT_IMPLEMENTED`.
- **Synchronisation / process (kernel32 gaps)**: real event /
  mutex / semaphore state (`CreateEventW/A`, `CreateMutexW/A`,
  `CreateSemaphoreW`, `SetEvent`, `ResetEvent`, `ReleaseMutex`
  with `ERROR_NOT_OWNER`, `ReleaseSemaphore`,
  `WaitForSingleObject`, `WaitForMultipleObjects` with
  `WAIT_TIMEOUT` / `WAIT_FAILED` + `ERROR_INVALID_HANDLE`).
  `CreateProcessW/A` fails honestly (`ERROR_FILE_NOT_FOUND` for a
  missing executable, otherwise `ERROR_CALL_NOT_IMPLEMENTED`,
  zeroed `PROCESS_INFORMATION`). `GetCurrentProcess`/`Thread`
  pseudo-handles, `GetDriveTypeW/A`, `GetLogicalDrives` (C:
  only), `GetLogicalDriveStringsW/A`.
  `GetDiskFreeSpaceExW` / `GetVolumeInformationW` fail with 120
  rather than inventing capacity numbers.
- **Path helpers (shlwapi)**: `PathFileExistsW/A`,
  `PathIsDirectoryW/A`, `PathIsDirectoryEmptyW`,
  `PathCombineW/A`, `PathFindFileNameW/A`,
  `PathFindExtensionW/A`, `PathRemoveFileSpecW/A`,
  `PathAddBackslashW`, `PathIsRelativeW/A`,
  `PathCanonicalizeW/A`, `PathStripPathW`.
- **Honest absence**: `InitCommonControlsEx` fails (no list-view
  class yet, so `CreateWindow("SysListView32")` keeps failing
  with `ERROR_CANNOT_FIND_WND_CLASS`), `GetShellWindow` returns
  NULL, `Shell_NotifyIconW/A`, `SHAppBarMessage`,
  `SHBrowseForFolderW`, `ExtractIconExW`, OLE drag-and-drop and
  clipboard return `E_NOTIMPL` / 120. `SHChangeNotify` has no
  registered shell windows to notify yet.

Structure sizes are compile-time checked against the Windows x64
layouts: GUID 16, STRRET 272, SHFILEINFOW 696, SHFILEINFOA 360,
SHELLEXECUTEINFOW/A 112, SHFILEOPSTRUCTW/A 56,
PROCESS_INFORMATION 24, INITCOMMONCONTROLSEX 8.

### Known differences from Windows (exact-match gaps)

- PIDLs use the Windows SHITEMID framing but a private payload;
  they are opaque, valid only inside this runtime, and must not
  be persisted or handed to Windows. `ILCreateFromPath` is
  lexical (Windows resolves through the shell namespace and can
  fail for missing items).
- The registry is per-run and in-memory (48 keys, 6 values per
  key, 48-char names, 192-byte values); nothing persists, and
  exceeding a limit returns `ERROR_INSUFFICIENT_BUFFER` instead
  of truncating. Security descriptors, `KEY_WOW64_*` views and
  remote registries do not exist.
- One apartment, one thread. An `INFINITE` wait on an
  unsignalled object times out after a cap instead of hanging
  forever. `CreateThread` still fails.
- No second process, no file associations, no shell window,
  taskbar, tray, appbar, recycle bin (`FOF_ALLOWUNDO` returns
  `ERROR_NOT_SUPPORTED`), no multi-file/wildcard
  `SHFileOperation`, no recursive directory copy/delete there.
- `SHGetFileInfo` icons are category tags in the same handle
  range `LoadIconA` already returns; there is no system image
  list and no icon pixels yet (`SHGFI_SYSICONINDEX` returns the
  success value, `iIcon` carries the category index).
- Version identity is Windows 7 SP1 everywhere (kernel32,
  registry). A shell binary from a newer Windows will ask for
  newer APIs and may check the version; that mismatch is real
  and is worked through phase by phase, not papered over.
- Text drawing is ASCII-glyph only; W APIs round-trip Unicode
  correctly, but non-ASCII labels draw as `?` for now.

### Connecting it

1. `win32_command.h`: `#include "win32_shell.h"` after
   `win32_kernel.h`, before `win32_misc.h`.
2. `win32_pe.h` `w32_reset_runtime()`: call `w32_shell_reset()`.
3. `win32_symbols.h`: paste the registration block from the
   bottom of `win32_shell.h`; replace (do not duplicate) the
   `CreateEventA/W`, `CreateMutexA/W`, `SetEvent`, `ResetEvent`,
   `ReleaseMutex`, `WaitForSingleObject` registrations with the
   `w32_shell_*` versions. Behaviour change to note: an
   unsignalled wait now times out instead of succeeding — that
   is the Windows behaviour.
4. Optionally teach `w32_GetModuleHandleA` the same tags
   `w32_LoadLibraryA` uses for advapi32/shell32/comctl32/ole32/
   shlwapi.
5. Test-program import libraries: `userland/win32/ole32.def`,
   `shell32.def`, `advapi32.def`, `shlwapi.def`, `comctl32.def`
   are new; `kernel32.def`/`user32.def` additions are listed at
   the bottom of `win32_shell.h`.

## Test program

`userland/win32/tests/shell_test.c` is a self-written shell
compatibility test (no Microsoft code): apartment rules,
registered vs unregistered `CoCreateInstance`, vtable calls,
known folders, PIDL round-trip, `SHGetFileInfoW`, registry
round-trip, path helpers, `CommandLineToArgvW`, event basics,
and honest `ShellExecuteExW` failure. Every PASS/FAIL check is
written to also pass on real Windows; intentional differences
are shown as `info:` lines and not counted. Build it the same
way as the other tests, plus the new import libraries:

```sh
cd userland/win32
for dll in user32 gdi32 kernel32 ole32 shell32 advapi32 shlwapi comctl32; do
    llvm-dlltool -m i386:x86-64 -d $dll.def -l /tmp/$dll.lib
done
clang --target=x86_64-windows-msvc -O2 -fno-stack-protector \
    -fno-builtin -Wall -Wextra -Werror \
    -c tests/shell_test.c -o /tmp/shell_test.obj
lld-link /subsystem:windows /entry:WinMain /nodefaultlib \
    /dynamicbase /nxcompat /tmp/shell_test.obj \
    /tmp/user32.lib /tmp/gdi32.lib /tmp/kernel32.lib \
    /tmp/ole32.lib /tmp/shell32.lib /tmp/advapi32.lib \
    /tmp/shlwapi.lib /tmp/comctl32.lib \
    /out:/tmp/shell_test.exe
```

Then copy it into the filesystem and run `win32 /tmp/shell_test.exe`
in the Terminal (after the connection step above; before that,
the ole32/shell32/advapi32/shlwapi imports hit the logging stub,
which `tools/pe-imports.py` shows as "planned").

## Getting Explorer.exe for local testing

Use a Windows ISO or installation you are licensed for. The
extracted binary stays on your machine, outside this repository:

```sh
tools/extract-explorer-from-iso.sh ~/Downloads/Win11.iso
# writes /tmp/sagami-explorer/explorer.exe, refuses repo paths
tools/pe-imports.py /tmp/sagami-explorer/explorer.exe
tools/pe-imports.py --missing-only /tmp/sagami-explorer/explorer.exe
```

`tools/pe-imports.py` parses the PE import and delay-load tables
(read-only) and diffs them against the runtime symbol table,
using the same name-matching rules as the loader. It also
reports machine, subsystem, sections, and whether `.rsrc`, TLS
or .NET are present. That missing list — not guesswork — decides
what each phase implements next. The same tool works on any PE
program, including the test programs in `userland/win32/tests/`.

Extracting `explorer.exe` alone does not make it runnable: its
real DLLs, MUI resources, registry hives and services are not
copied (and must not be redistributed), and this runtime
reimplements the system DLLs instead of loading Microsoft's.
Expect the first run to stop early with a stub log; that log is
the work list.

## Phase plan

1. **Foundation (this change)**: COM apartment + class factory,
   shell namespace basics (desktop folder, PIDLs, known
   folders), registry, sync objects, honest process/execute
   failure, import-table tooling, shell test program.
2. **Import-driven API fill**: run `pe-imports.py` on the
   locally extracted binary; implement the missing
   kernel32/user32/gdi32/advapi32/shell32/ole32/shlwapi calls in
   dependency order, keeping return values and message order
   exact. Add `.rsrc` parsing (menus, dialogs, strings, icons)
   and CRT startup depth as the import list demands.
3. **Common controls**: SysListView32, SysTreeView32,
   ToolbarWindow32, RebarWindow32, msctls_statusbar32 /
   progress / trackbar, with Windows message semantics
   (`LVM_*`, `TVM_*`, `NMHDR` notifications) and Aero-era
   appearance sampled like the existing frame.
4. **Shell objects**: `IShellLinkW` + `IPersistFile`,
   `IContextMenu`, `IExtractIcon`, `IDataObject` clipboard and
   drag-and-drop, `Shell.Application` (`IDispatch`), shell
   window + tray + appbar, `SHChangeNotify` delivery.
5. **Process model**: a second PE program (child process),
   file associations in the registry, `ShellExecuteEx` /
   `CreateProcess` really launching, registry persistence to
   the VFS, threads.
6. **Exactness passes**: side-by-side comparison against
   Windows behaviour for message order, menu behaviour,
   keyboard navigation, and appearance; every remaining
   difference either fixed or written down here.

Nothing in phases 2–6 is implemented yet, and a real Explorer.exe
does not run today. The foundation above is what those phases
build on.
