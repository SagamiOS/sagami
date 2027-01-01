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
  8 MiB program file, 32 MiB image, no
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

`userland/apps/terminal/win32_shell.h` is connected: it is
included from `win32_command.h`, reset from `w32_reset_runtime()`,
and its APIs are registered in `win32_symbols.h` (verified by
`tools/pe-imports.py` on `shell_test.exe`: 50 imports, all
implemented, none missing). It reuses the existing types,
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

### Import analysis tooling

`tools/pe-imports.py` now parses the whole dependency picture,
not just the normal import table:

- normal imports (named, ordinal, hint),
- delay-load imports in both RVA-based (attributes bit 0) and
  legacy VA-based descriptor form,
- bound imports,
- the export table (named, ordinal-only and forwarded exports),
- recursive DLL dependency analysis with `--dll-dir DIR`
  (case-insensitive lookup, cycle detection; a DLL that is not
  present locally is reported as a system DLL to reimplement),
- `--summary` (per-DLL implemented/planned/missing counts) and
  `--markdown` (per-DLL table plus the missing-API work list),
- `api-ms-win-*` / `ext-ms-win-*` normalised onto kernel32, the
  same rule the loader uses.

`tools/test_pe_imports.py` covers all of that with synthetic
PE32+ files built byte by byte (no Microsoft binaries):
normal/ordinal/hint imports, both delay-load forms, bound
imports, exports including forwards, classification, api-set
normalisation, and recursive `--dll-dir` analysis with cycles.

Resolving every import still does not mean a shell binary runs:
COM, the registry, window management, the shell namespace, GDI
and process management all have to behave, not just link. The
goal is a Windows-compatible desktop shell, not merely a
process that starts.

### Explorer bring-up API batch

`win32_explorer_kernel.h` and `win32_explorer_user.h` add the
next layer a shell binary imports first (172 registrations):

- **Modules**: `GetModuleHandleExA/W` (including
  `FROM_ADDRESS`), `LoadLibraryExA/W`, and real wide
  `LoadLibraryW` / `GetModuleFileNameW` / `GetFileAttributesW` /
  `LoadCursorW` / `LoadIconW` (these previously aliased the ANSI
  implementation and misread UTF-16 strings).
- **System/memory**: `GetSystemInfo`, `GetNativeSystemInfo`,
  `IsWow64Process`, `VirtualQuery`, `HeapCreate`/`Destroy`/
  `Validate`, `EncodePointer`/`DecodePointer`, `MulDiv`,
  interlocked operations (32/64-bit), SRW locks,
  `InitOnceExecuteOnce`, FLS.
- **Environment/files (wide)**: `GetEnvironmentVariableW`,
  `ExpandEnvironmentStringsW` (real `%NAME%` expansion),
  environment block, current directory, `CreateDirectoryW`,
  `RemoveDirectoryW`, `DeleteFileW`, `MoveFileW`, `CopyFileW`,
  `GetFileSizeEx`, `SetFilePointerEx`, `FindFirstFileW` /
  `FindNextFileW`, `GetFullPathNameA/W`, temp/Windows/system
  directories, computer name.
- **File mapping**: `CreateFileMappingA/W`, `MapViewOfFile`,
  `UnmapViewOfFile`, `FlushViewOfFile`. Anonymous mappings are
  heap buffers; file-backed mappings load the file and write
  back on flush/unmap when writable. Named-mapping sharing
  between processes does not exist yet (one process).
- **Process/thread**: `OpenProcess` (self only),
  thread priority, `SuspendThread`/`ResumeThread` (count kept;
  the single thread is not actually stopped), `GetExitCodeThread`,
  `ExitThread` (ends the process), `RaiseException` (no SEH:
  unhandled, process exits with the exception code),
  `DebugBreak` (reported, continues).
- **Windows**: `FindWindowW`, `FindWindowExA/W`, `EnumWindows`,
  `EnumChildWindows`, `GetWindowThreadProcessId`, `GetAncestor`,
  `SetParent`, `UnregisterClassW`, `GetClassInfoExA/W`,
  class long pointers, `CallWindowProcA/W`,
  `RegisterWindowMessageA/W`, `RegisterClipboardFormatA/W`
  (same atom space as Windows), message pos/time,
  `PostThreadMessageA/W`, `SendNotifyMessageA/W`,
  `MsgWaitForMultipleObjects`, `AttachThreadInput` (self only),
  `GetKeyboardState`, `MapWindowPoints`, `SetCursorPos`,
  scroll info/pos/range, `RedrawWindow`, `ScrollWindowEx`
  (invalidates instead of shifting pixels).
- **Resources**: `LoadStringA/W`, `LoadBitmapA/W` and named
  cursor/icon loads fail honestly with
  `ERROR_RESOURCE_NAME_NOT_FOUND` until `.rsrc` is parsed;
  predefined `MAKEINTRESOURCE` cursors/icons work.
- **GDI**: `CreateDIBSection`, `GetDIBits`, `SetDIBits`
  (32bpp), `InvertRect`, `DrawFocusRect`, `CreatePatternBrush`
  (top-left pixel colour; tiling not yet), `SetROP2`/`GetROP2`
  (mode stored per DC; raster-op application pending),
  `IntersectClipRect`, `ExcludeClipRect` (edge-shrink
  approximation), `GetClipRgn`, `CreateEllipticRgn`,
  `PtInRegion` (rectangle and ellipse), `GetRgnBox`,
  `CombineRgn` (copy exact; and/or/xor/diff are bounding-box
  approximations), `GetObjectW`. `SelectClipRgn` now really
  clips (bounding box on the canvas; ellipse shape is honoured
  by `PtInRegion`), and `CreateRectRgn` keeps its origin.
- **Shell/OLE/shlwapi/advapi/comctl**: `SHAlloc`/`SHFree`,
  `SHGetMalloc` (Alloc/Realloc/Free connected; the rest of the
  vtable is NULL), `SHGetNameFromIDList`, `ILCloneFull`,
  `CoLockObjectExternal` (no external lock table yet),
  `GetUserNameA/W`, `StrCpy/Cat/Cmp/CmpI/Str/Chr/ToInt`,
  `PathAppendA/W`, `StrFormatByteSizeA/W`, and an ImageList
  (`Create`/`Add`/`GetImageCount`/`Remove`/`Destroy`/`Draw`;
  mask transparency not yet). Clipboard format queries report
  an empty clipboard because there is no clipboard data path.

Loader/link environment fixes in the same batch: delay-load
descriptors in legacy VA form are resolved, a PE with only
delay-load imports is no longer skipped, the logging-stub cap
rose from 256 to 1024 (a shell binary misses hundreds of APIs),
and `ext-ms-win-*` names resolve like `api-ms-win-*`.

`userland/win32/tests/explorer_api_test.c` self-checks this
batch (70 imports, all implemented per `pe-imports.py`); checks
are written to also pass on real Windows.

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
in the Terminal. `explorer_api_test.exe` is built the same way
(`userland/win32/tests/build-tests.sh` builds all 31 tests,
including `gui_gdi_com_test.c`, which walks COM -> Shell ->
window/menu/button -> timer -> GDI in one program).

## Getting Explorer.exe for local testing

Use a Windows ISO or installation you are licensed for. The
extracted binary stays on your machine, outside this repository:

```sh
sudo apt install p7zip-full wimtools   # 7z + wimlib-imagex
tools/extract-explorer-from-iso.sh ~/Downloads/Win11.iso
# writes /tmp/sagami-explorer/explorer.exe, refuses repo paths
# (WIM_INDEX=<n> picks another image; list them with
#  wimlib-imagex info on sources/install.wim)
tools/pe-imports.py --summary /tmp/sagami-explorer/explorer.exe
tools/pe-imports.py --missing-only --markdown \
    /tmp/sagami-explorer/explorer.exe > /tmp/explorer-missing.md
# follow dependencies into DLLs extracted the same way:
tools/pe-imports.py --dll-dir /tmp/sagami-explorer/dlls \
    --missing-only --markdown /tmp/sagami-explorer/explorer.exe
# run it (temporary embed, restored afterwards; the ISO built
# for this must not be distributed either):
scripts/verify-win32-qemu.py --exe /tmp/sagami-explorer/explorer.exe
```

`tools/pe-imports.py` parses the PE import, delay-load, bound
import and export tables (read-only) and diffs them against the
runtime symbol table, using the same name-matching rules as the
loader. With `--dll-dir` it follows dependencies into locally
extracted DLLs recursively. It also reports machine, subsystem,
sections, and whether `.rsrc`, TLS or .NET are present. That
missing list — not guesswork — decides what each phase
implements next. The same tool works on any PE program,
including the test programs in `userland/win32/tests/`.

Extracting `explorer.exe` alone does not make it runnable: its
real DLLs, MUI resources, registry hives and services are not
copied (and must not be redistributed), and this runtime
reimplements the system DLLs instead of loading Microsoft's.
Expect the first run to stop early; that stop point plus the
missing list is the work list. The extraction path was verified
end to end with a synthetic ISO/WIM containing a self-built test
program (no Microsoft binary), and the analysis path with the
test programs and with a real `explorer.exe` / `notepad.exe`
supplied locally for verification (see below). Neither binary
is in this repository or in any distributed ISO.

## Phase 2 execution verification (2026-12-30)

Phase 2 is verification-first: no new `.rsrc` parsing and no new
common controls were added in this pass. What was run, in QEMU
(8.2.2, headless, serial log + monitor sendkey/mouse + real
framebuffer screendumps) through `scripts/verify-win32-qemu.py`:

- All 31 test programs in `userland/win32/tests/` were built as
  PE32+ and executed. 21 exited 0 (PASS): hello, gdi_drawing,
  button, messagebox, menu, timer, keyboard, menu_basic,
  menu_nested, menu_checked, menu_disabled, menu_keyboard,
  menu_dynamic, menu_icon, menu_radio, menu_unicode,
  menu2_dynamic, menu2_unicode, menu2_radio, shell_test and
  gui_gdi_com_test. The GUI+GDI+COM test shows every stage
  passing on screen (CoInitializeEx, CoCreateInstance of
  CLSID_ShellDesktop/IShellFolder, SHGetDesktopFolder,
  SHGetKnownFolderPath, menu, BUTTON, timer, BM_CLICK ->
  WM_COMMAND, GDI shapes with GetPixel read-back).
- 8 exited 2 after their drive plan (closed before PASS; the
  plan may not have completed every guided step, so this is
  not by itself proof of a runtime failure): child_window,
  explorer_api_test, menu_context, menu2_message,
  menu2_trackpopup, menu2_focus, menu2_ownerdraw, menu2_bitmap.
  Two have concrete findings from their own screens:
  child_window registers both clicks but the custom child
  windows are never painted (white client area, no WM_PAINT),
  so its paint check keeps the exit code at 2;
  explorer_api_test reports FAIL for create test file /
  CopyFileW / GetFileAttributesW / FindFirstFileW+FindNextFileW /
  DeleteFileW+RemoveDirectoryW (it creates
  `C:\Windows\Temp\sagami_explorer_test` with one
  CreateDirectoryW call, but the parent path does not exist in
  the `/tmp` mapping) and for GetDIBits.
- menu2_accelerator opened and closed with exit 2:
  CreateAcceleratorTableA / TranslateAcceleratorA /
  LoadAcceleratorsA are not implemented (logging stubs return
  0), so it cannot pass yet. menu2_resource likewise depends
  on the LoadAcceleratorsA stub.
- Sequential-run bug found: after any program has run, the stub
  code page is left read-only/executable, so creating a stub
  for a later program in the same terminal session faults
  (observed with menu2_accelerator and menu2_resource after
  earlier programs; each works when run first after a reboot).
  This is recorded, not fixed, in this verification pass.

Real Microsoft binaries supplied locally for verification only
(not committed, not bundled, not redistributed; the temporary
verification ISO was not distributed):

- `explorer.exe`: 6,089,584 bytes, SHA-256
  `988a56d897915315eef9ca679b3bc8adfcecf5e227aea99aaa1817620520e97e`,
  FileVersion 10.0.19041.6456 (a Windows 10 build number, not
  Windows 11), PE32+ x86-64 GUI, `.rsrc` and TLS present.
  `pe-imports.py`: 1,292 imports across normal and delay-load
  tables, 311 implemented, 981 missing. Largest gaps:
  msvcp_win (97), ntdll (72), USER32 (68 of 116), SHELL32
  (63 of 71), api-ms-win-crt-private (64), UxTheme (28),
  dwmapi (16), SHCORE (18), plus WinRT, appmodel, security,
  eventing and DirectX/DirectWrite delay-load DLLs with no
  implementation at all.
- `notepad.exe`: 200,704 bytes, SHA-256
  `da5807bb0997cc6b5132950ec87eda2b33b1ac4533cf1f7a22a6f3b576ed7c5b`,
  FileVersion 10.0.19041.5794, PE32+ x86-64 GUI, `.rsrc`
  present, no TLS. 301 imports, 141 implemented, 160 missing
  (KERNEL32 29, USER32 24, GDI32 13, CRT private 32,
  COMDLG32/COMCTL32/ADVAPI32 delay-load, WinRT strings).
- Neither program runs today. In QEMU both stop during PE
  load/import resolution, before the missing-import summary,
  before the entry point, and before any window or COM
  initialisation: a page-fault exception
  (`vector=0xE error=0x5 rip=0x400D9981 cr2=0x105000000` in the
  terminal task) and no exit. That is the current bring-up
  blocker, ahead of the 981/160 missing APIs, `.rsrc`, SEH,
  CRT startup and common controls. A real Explorer.exe does
  **not** run yet, and neither does Notepad.

Not implemented (unchanged in this pass): `.rsrc` parsing,
common controls (SysListView32/SysTreeView32/Toolbar/Rebar/
status/progress/trackbar), SEH, deep CRT startup, threads,
second process / CreateProcess / ShellExecute launching,
clipboard and drag-and-drop data paths, tray/appbar/shell
window, IShellLinkW/IPersistFile, IDispatch, accelerator
tables. Unverified: real hardware, Windows-side behaviour of
the new test, and any Explorer/Notepad behaviour past the
loader fault above.

## Phase plan

1. **Foundation (this change)**: COM apartment + class factory,
   shell namespace basics (desktop folder, PIDLs, known
   folders), registry, sync objects, honest process/execute
   failure, import-table tooling, shell test program.
2. **Import-driven API fill (in progress, verification-first)**:
   the analysis tool is complete, the first bring-up batch
   above is in, and execution verification (above) is the
   current focus. Run
   `pe-imports.py --missing-only --markdown` (and `--dll-dir`
   for dependencies) on the locally extracted binary; implement
   the missing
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

## Update: import-driven fill and first entry-point run

The sections above describe the foundation phase. Since then the
Notepad compatibility phase landed (a real Notepad.exe runs: menu,
typing, save/load, clipboard, scrolling), and the Explorer import
surface was filled in dependency order:

- Common controls are real predefined window classes
  (SysListView32, SysTreeView32, SysTabControl32, SysHeader32,
  progress, trackbar, ToolbarWindow32, RebarWindow32) with core
  `LVM_*`/`TVM_*`/`TCM_*`/`HDM_*`/`PBM_*`/`TBM_*`/`TB_*`/`RB_*`
  messages. Limits: 24 items, no owner-data list view, no custom
  draw, no ImageList pixels.
- New layers: kernel32/api-set extras, USER32/GDI32/UxTheme/dwmapi
  extras, CRT private (`_o_*`), msvcp_win (mutex/thread/locale/
  streambuf minimal model), ntdll Rtl helpers, Shell32/Shlwapi/
  Shcore/Propsys/Oleaut32 (including IShellItem/IShellItem2 backed
  by the VFS, property stores, BSTR/VARIANT/SAFEARRAY with the
  published oleaut32 ordinals), COM/security/SID/ACL, WinRT string
  and error helpers, ETW/eventing, and dynamically resolved
  condition variables. APIs without a backing implementation fail
  honestly (for example the `Zw*`/`Nt*` services return
  STATUS_NOT_SUPPORTED, icon extraction and IImageList return
  E_NOTIMPL, layered-window compositing stores attributes only).
- Measured with `tools/pe-imports.py` against a locally extracted
  Explorer.exe (FileVersion 10.0.19041.6456; never bundled or
  redistributed): 1,292 imports, **1,056 implemented, 236 missing**
  (down from 424/868 at the start of this phase). The remaining
  missing set is mostly ordinal-only imports from SHELL32/SHCORE/
  USER32/dwmapi whose identities are not certain enough to guess,
  plus delay-load DLLs (DUI70, dcomp, d3d11, d2d1, DWrite,
  AppResolver, dsreg, wlanapi and similar). Notepad remains
  301/301 implemented.
- QEMU run of the real Explorer.exe: the PE loads, imports resolve
  (236 stubs remain), the entry point and CRT/shell startup code
  execute, and startup then faults with a page fault
  (`vector=0xE error=0x5 cr2=0x6A`) shortly after calling the
  unimplemented ordinal import
  `api-ms-win-shell-shdirectory-l1-1-0.dll!#292`, before any
  Explorer window appears. **A real Explorer.exe does not run as a
  file manager yet**: no desktop/folder window, folder listing,
  navigation or file operations have been observed. Identifying
  that ordinal (and the other ordinal imports) from a trustworthy
  export table is the next step, ahead of the delay-load DLLs.
- Verification classification for this phase: PASS — full build
  with `-Wall -Wextra -Werror`, common-controls test program in
  QEMU (toolbar/tree/list/tab/progress rendered), Notepad import
  surface unchanged at 301/301. FAIL — real Explorer.exe startup
  (page fault above, no window). NOT TESTED — Explorer folder
  listing/navigation/file operations, delay-load DLL behaviour,
  real hardware.

## Update: Windows 10 Explorer and WinUI activation (2026-12-31)

The test binary is the Windows 10 build (FileVersion
10.0.19041.6456), not Windows 11. Imports now measure 1,061 of
1,292 implemented (231 missing); Notepad remains 301 of 301.

Progress since the previous stopping point, all measured in QEMU
with the real binary (never bundled or redistributed):

- `api-ms-win-shell-shdirectory-l1-1-0.dll!#292` was identified
  from the call site in the binary (it follows
  `SHExpandEnvironmentStringsW` on
  `%LocalAppData%\Microsoft\Windows\Explorer` and takes
  `(NULL, path)`), and implemented as `SHCreateDirectory`. The
  previous page fault at this call is gone. The name is a
  call-site identification, not a verified export-table name.
- Environment variables `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`,
  `ProgramData`, `ProgramFiles`, `SystemDrive`, `HOMEDRIVE`,
  `HOMEPATH`, `USERDOMAIN`, `PROCESSOR_ARCHITECTURE` and others
  now match the known-folder paths.
- SDDL conversion (`ConvertStringSecurityDescriptorToSecurityDescriptorW`,
  `ConvertSidToStringSidW`, `ConvertStringSidToSidW`) parses
  owner/group/DACL/SACL, ACE type/flag/rights codes, well-known
  account aliases and literal SIDs into a real self-relative
  security descriptor. Conditional ACEs, object GUIDs and
  unknown codes fail with `ERROR_INVALID_PARAMETER`; success is
  never faked.
- WinUI / WinRT activation foundation (combase):
  `RoInitialize`/`RoUninitialize` share the COM apartment state
  (STA/MTA, `S_FALSE` on re-entry, `RPC_E_CHANGED_MODE` on a mode
  switch, `E_INVALIDARG` on bad input) instead of always
  succeeding. `RoActivateInstance`/`RoGetActivationFactory`
  validate arguments (`E_POINTER`, `CO_E_NOTINITIALIZED`,
  `E_INVALIDARG`), log each requested class name once, and return
  `REGDB_E_CLASSNOTREG` for unregistered classes — the same
  result an unpackaged process gets for WinUI 3
  (`Microsoft.UI.Xaml`) on Windows 10. No XAML classes
  (`Windows.UI.Xaml.*`, `Microsoft.UI.Xaml.*`, `CoreWindow`,
  `DesktopWindowXamlSource`) are registered yet, and
  `CreateDispatcherQueueController` returns `E_NOTIMPL` with a
  null output. Visible WinUI (XAML islands, controls) is NOT
  implemented.
- One WinRT class is registered because Explorer activates it
  during startup:
  `Windows.ApplicationModel.Resources.Core.ResourceManager`.
  It is a real `IInspectable` object (QueryInterface, AddRef,
  Release, GetIids, GetRuntimeClassName, GetTrustLevel) whose
  `MainResourceMap` and `DefaultContext` getters return child
  `IInspectable` objects. Their class-specific interface methods
  still return `E_NOTIMPL` with the vtable slot logged.
  QueryInterface currently logs and accepts unverified IIDs;
  that is a documented difference, not full interface support.

Current Explorer stopping point in QEMU: PE load, import
resolution, entry point, CRT/Shell initialization,
`SHCreateDirectory`, SDDL conversion and `ResourceManager`
activation all pass; the program then throws a C++ exception
(SEH unwinding is not implemented) after querying an interface
on the resource context. Unimplemented imports still called:
`NInput.dll!#2506`, `SHELL32.dll!#899`, `SHELL32.dll!#188`, and
`GetProcAddress` for `TestCreate` is unresolved. No Explorer
window, folder list, folder navigation or file operation has
been confirmed yet.

Classification: Explorer window / folder list / navigation /
file operations FAIL (not reached); WinUI activation rules and
SDDL conversion PASS (`winui_activation_test` in QEMU);
`explorer_cc_test` and `notepad_api_test` PASS in QEMU;
visible XAML / DispatcherQueue / ResourceMap methods NOT
TESTED because they are not implemented.

## Update: shell view, rename, resource context (2026-12-31)

Imports measure 1,097 of 1,292 implemented after this series
(195 missing);
Notepad remains 301 of 301. Newly implemented, all with real
behaviour rather than import-count stubs:

- `IShellFolder::CreateViewObject` returns a real `IShellView`
  (exact vtable order, `IOleWindow` included). `CreateViewWindow`
  asks the caller's `IShellBrowser` for its window through
  `IOleWindow::GetWindow`, creates a `SysListView32` child there,
  and populates Name/Type columns from the folder's VFS directory.
  `Refresh`, `SelectItem` (select/deselect-others/ensure-visible/
  focused), `UIActivate`, `GetCurrentInfo`, `DestroyViewWindow`
  work. Limits: 24 items (the list-view cap), category icons only
  (no system image list), `GetItemObject` and
  `AddPropertySheetPages` return `E_NOTIMPL`.
- `IShellFolder::SetNameOf` renames through the VFS, rejecting
  path separators, missing items (`ERROR_FILE_NOT_FOUND`) and
  existing targets (`ERROR_ALREADY_EXISTS`), and returns the new
  relative PIDL when asked.
- SHELL32 ordinal #899 `SetExplorerServerMode` and #188
  `ShellDDEInit` (identified from published ordinal tables) keep
  real state. DDE conversations themselves remain unimplemented.
- WinRT resources: `ResourceContext::QualifierValues` returns a
  real `IMap<String,String>` (Lookup/Size/HasKey/GetView/Insert/
  Remove/Clear, defaults language=ja-JP, scale=100,
  contrast=standard, homeregion=JP, devicefamily=Desktop, matching
  the runtime locale), `Languages` returns an
  `IVectorView<String>` with ja-JP, `Clone` works, and
  `ResourceMap` answers honestly for an empty map (ResourceCount
  0, GetValue/GetSubtree `E_BOUNDS`, TryGetValue/TryGetSubtree
  null with `S_OK`) because no PRI file is loaded. Map-change
  notifications are not delivered. `ResourceContext` can also be
  activated directly.
- New test program `shell_view_test` (35 tests total) drives
  desktop folder -> BindToObject -> CreateViewObject ->
  CreateViewWindow with a test-supplied `IShellBrowser`, checks
  the populated list count, renames a file through `SetNameOf`,
  refreshes, and selects an item.

Classification for this update is recorded after the QEMU run in
the same change series; until then Explorer window / folder list /
navigation / file operations remain FAIL (not reached), and
visible XAML remains NOT TESTED (not implemented).

### Verification results for this update

- PASS: `make all` (warning-free), all 35 test PEs build.
- PASS (QEMU): `shell_view_test`, `winui_activation_test`,
  `explorer_cc_test`, `notepad_api_test`, `shell_test`,
  `gui_gdi_com_test`.
- PASS (regression, QEMU): the genuine Notepad.exe still starts,
  accepts the driven input and exits with code 0 (301/301 imports).
- Explorer imports now measure 1,097 of 1,292 implemented
  (195 missing), up from 1,061. Also added in this series:
  USER32 hooks registry, deferred window positioning,
  SendMessageTimeout/Callback, EnumThreadWindows, GetUpdateRect,
  GetWindowRgnBox, SetCoalescableTimer, GDI flush/bk-colour/
  viewport origin, RPC string-binding compose/parse, UUID parse,
  IBindCtx with an object-parameter map, ReleaseStgMedium, and
  SHELL32 #885 RunInstallUninstallStubs. Hooks are registered but
  WH_* callbacks are not dispatched by the input path yet.
- FAIL (Explorer): the genuine Windows 10 Explorer.exe still does
  not show a window, folder list, navigation or file operations.
  It now gets past ResourceManager/ResourceContext activation
  (QueryInterface IIDs 942bea94-cce9-e049-c0ff-ee64ca8f5b90 and
  59e8258c-4210-a04d-9232-bf2aa8ff3726 logged) and past
  SHELL32 #885, then page-faults after calling the unimplemented
  SHCORE.dll #162 (cr2=0x19). NInput.dll #2506 and SHCORE #162
  remain unidentified ordinal-only exports; they are not guessed.
- NOT TESTED: visible XAML, DispatcherQueue, Explorer folder
  navigation and file operations (not reached).

### Phase 4: stopping causes, one by one

The priority for this phase was not the import count but removing
each concrete stopping cause of the genuine Windows 10 Explorer.exe
(FileVersion 10.0.19041.6456, used for local testing only, never
bundled or redistributed) in the order it hit them:

1. SHCORE #162 identified from published ordinal tables as
   `SHQueueUserWorkItem` and implemented (callback runs, TRUE;
   NULL callback fails with ERROR_INVALID_PARAMETER). The
   page fault at cr2=0x19 after this call is gone.
2. SHCORE #123 identified as `SHRegGetBoolValueFromHKCUHKLM` and
   implemented against the registry (HKCU then HKLM, default
   honoured).
3. `RtlQueryWnfStateData` had a wrong 6-argument signature and
   wrote through a non-existent argument (write fault at
   cr2=0x4503C7A4). Corrected to the real 5-argument callback
   form; WNF itself remains unimplemented and returns
   STATUS_NOT_SUPPORTED with the stamp zeroed, not fake success.
   `NtUpdateWnfStateData` resolves to the same honest path.
4. `EnsureLanguageProfileExists`, `GdiAlphaBlend`/`AlphaBlend`
   (constant alpha + per-pixel alpha, nearest scaling),
   `GdiGradientFill`/`GradientFill` (rect + triangle),
   `NtQuerySystemInformation` (basic / time-of-day / process
   classes, STATUS_INFO_LENGTH_MISMATCH, otherwise
   STATUS_NOT_SUPPORTED),
   `GetUserPreferredUILanguages` and friends (ja-JP),
   `LCIDToLocaleName` / `LocaleNameToLCID`, and LoadLibrary
   recognition for kernel32/user32/gdi32/shcore/winlangdb/
   msimg32/combase/kernelbase were implemented.
5. `w32_copy_wstr` no longer dereferences atom-sized pointers
   (< 0x10000), which had been read as wide strings.

Result so far: Explorer no longer faults. It runs its startup
path without exceptions and then waits without creating any
window (CreateWindowEx diagnostic logging shows no Explorer
window; the last unresolved names are `TestCreate` via
GetProcAddress and the unidentified ordinal NInput.dll #2506,
which is still not guessed). Window / folder list / navigation /
file operations remain FAIL (not reached). Imports measure
1,102 of 1,292 implemented (190 missing); Notepad stays 301/301.

New test `explorer_stop_test` (36 tests total) covers the entry
points above: work-item callback execution, registry default,
WNF honest failure, preferred languages, LCID conversion,
NtQuerySystemInformation, and AlphaBlend/GradientFill pixels.

### Window manager / compositor

- Policy split out of the kernel desktop into
  `kernel/include/sagami/kernel/WindowManager.hpp` +
  `kernel/src/WindowManager.cpp` (raise band, modal blocker,
  work-area clamp, frame pacing, shadow layers). The desktop
  still owns rendering and input; this is a policy separation,
  not a separate WM process.
- Focus/modal/topmost: normal windows raise only to the top of
  the normal band (below topmost windows); a visible modal
  window blocks activation of others and takes focus instead.
  WindowModel gained topmost/modal/opacity.
- Dirty regions coalesce overlapping or touching rectangles.
- Frame pacing: scene presents at most every 2 ticks (60 Hz at
  the 120 Hz timer). GOP exposes no VSync signal, so this is
  pacing, not true VSync. Drag and cursor paths stay unpaced.
- Shadow/opacity: layered translucent shadow (deeper when
  focused) approximating blur; window opacity feeds chrome and
  shadow alpha. True backdrop blur is NOT implemented.
- Resolution change: frames are clamped back into the work
  area. Multi-monitor is NOT implemented (single GOP
  framebuffer); per-window offscreen buffers are NOT
  implemented for native windows (full-screen back buffer +
  drag buffer, and the Win32 client frame, are what exist).

### Window-display phase: cooperative threads

API tracing (RegisterClass / CreateWindowEx / ShowWindow /
GetMessage / CoInitializeEx / CoCreateInstance CLSID /
SHCreateThread / waits) showed the real blocker: Explorer's main
thread creates its shell thread with SHCreateThread (flags
0x282A = CTF_THREAD_REF | CTF_COINIT_STA | CTF_REF_COUNTED |
CTF_OLEINITIALIZE | CTF_NOADDREFLIB), and that call used to fail
in this single-thread runtime. The main thread then registered
"Worker Window" and waited in GetMessage for a window that could
never be created.

Fix: cooperative threads. CreateThread / SHCreateThread now run
the thread procedure synchronously on the caller's stack (the
model SHQueueUserWorkItem and the threadpool already used),
with COM initialization per CTF flags, callback before procedure,
CREATE_SUSPENDED + ResumeThread, real exit codes via
GetExitCodeThread, WaitForSingleObject signaling on completion,
and ExitThread unwinding only the cooperative frame (setjmp).
Effects are real; parallelism is not. A procedure that enters a
message loop keeps the program in that loop.

With the shell thread actually running, the next stop was
WinStationIsSessionRemoteable (delay-loaded, previously a
return-0 stub that left its BOOL out-parameter untouched).
Implemented for the local console session (remoteable = FALSE,
returns TRUE), plus WinStationDisconnect honestly failing.
shcore ordinal 190 also gained an implementation: its name is
not in public export lists, call sites pass a GUID and test a
BOOL, consistent with a feature-enabled query, so it reports
disabled rather than guessing a name.

Result: Explorer now runs its shell thread, initializes COM
(STA then MTA), and reaches CoCreateInstance for
CLSID_StartMenuCacheAndAppResolver
{660B90C8-73A9-4B58-8CAE-355B7F55341B} and then an unidentified
class {90AA3A4E-1CBA-4233-B2BB-535773D48449}, where a C++
exception (WIL-style throw on the failed activation) ends the
program with exit code 3 because SEH unwinding is not
implemented. CreateWindowEx is still never called: window
display, folder list, navigation and file operations remain
FAIL (not reached). Imports measure 1,106 of 1,292 implemented
(186 missing); Notepad stays 301/301. Remaining unresolved:
TestCreate and WinSqmAddToStream via GetProcAddress, ordinal
NInput.dll #2506 (still not guessed), and the two WinRT
QueryInterface IIDs recorded earlier.

Next step: identify {90AA3A4E-...} (and the AppResolver
interface Explorer asks for) and implement those COM classes
with real behavior, or implement enough SEH unwinding for
WIL throws to be caught by Explorer's own handlers.

### Phase 6: SEH / COM / application compatibility

The unidentified class was CLSID_TaskbandPin
{90AA3A4E-1CBA-4233-B8BB-535773D48449} (the earlier B2BB in
this file was a transcription error; the trace bytes read
B8BB). Its activation failure raised a WIL-style C++ exception
that nothing could catch. Phase 6 therefore implemented real
table-driven x64 SEH (`win32_seh.h`):

- The PE loader registers the exception directory (.pdata).
  RaiseException / _CxxThrowException capture the caller's
  context, walk frames with RUNTIME_FUNCTION / UNWIND_INFO
  (RtlLookupFunctionEntry, RtlVirtualUnwind, RtlUnwindEx,
  RtlCaptureContext), and call each language handler with a
  DISPATCHER_CONTEXT, the Windows contract.
- __CxxFrameHandler3 interprets FuncInfo (unwind / try-block /
  handler / IP-to-state maps), runs destructor funclets,
  copies the exception object into the catch slot, calls the
  catch funclet and resumes at its continuation.
- __CxxFrameHandler4 interprets the compressed FuncInfo4
  format (flag byte, compressed unsigned integers, unwind /
  try-block / handler maps with continuations, separated-code
  IP-to-state segments). Explorer's .pdata is mostly FH4
  (1,389 frames) plus in-image GS wrappers that delegate to
  it; those wrappers now work because the FH4 they call into
  is real.
- __C_specific_handler interprets __try/__except/__finally
  scope tables (filter funclets, EXCEPTION_EXECUTE_HANDLER,
  finally funclets).
- Limits: only the loaded PE image has unwind tables, so a
  handler below runtime frames (for example under a
  cooperative-thread callback) is not found; hardware faults
  are not delivered as exceptions; vectored handlers are not
  run, only the unhandled-exception filter.

Verified by the new seh_test PE (C++ throw caught by type,
destructor runs, catch (...), RaiseException caught by
__try/__except, RtlLookupFunctionEntry) in QEMU: PASS.

COM: CoCreateInstance tracing now prints canonical CLSID/IID
and context. CLSID_TaskbandPin is implemented as IPinnedList3
over real pinned state (initially empty; Modify/LegacyModify
add and remove PIDL copies, IsPinned / GetChangeCount /
EnumObjects observe the same state; slot order EnumObjects,
GetPinnableInfo, IsPinnable, Resolve, LegacyModify,
GetChangeCount, IsPinned, GetPinnedItem,
GetAppIDForPinnedItem, ItemChangeNotify,
UpdateForRemovedItemsAsNecessary, PinShellLink,
GetPinnedItemForAppID, Modify). GetPinnableInfo and
PinShellLink return E_NOTIMPL honestly. Explorer asks for
IPinnedList3 {0DD79AE2-D156-45D4-9EEB-3B549769E940} and also
{60274FA2-611F-4B8A-A293-F27BF103D148} (an earlier pinned-list
interface), whose failure is now caught by Explorer's own FH4
handlers instead of ending the program. AppResolver
{660B90C8-73A9-4B58-8CAE-355B7F55341B} is asked for
{BA5A92AE-BFD7-4916-854F-6B3A402B84A8} and
{DE25675A-72DE-44B4-9373-05170450C140}; it is still
REGDB_E_CLASSNOTREG and Explorer tolerates that so far.

WinSqm is telemetry (Software Quality Metrics), not a
functional dependency: WinSqmIsOptedIn now returns FALSE and
WinSqmAddToStream / AddToStreamEx / SetDWORD /
IncrementDWORD discard records, the behaviour of a machine
with SQM disabled. WinSqmAddToStream also resolves through
GetProcAddress now. SHRestricted (shell32 ordinal 100)
answers 0 (no policy restrictions), EnumDisplaySettingsW
reports the real framebuffer mode, and GetDCEx returns the
window/screen DC (clip region not applied yet).

Result: the real Windows 10 Explorer now passes the SEH
throws, activates TaskbandPin, calls IPinnedList3
(GetPinnedItemForAppID, Modify, EnumObjects), registers
Shell_TrayWnd, creates the Shell_TrayWnd window with
CreateWindowEx, registers Worker Window, and waits in
GetMessage. The taskbar window is created but is not yet
visibly rendered on screen, and no folder window exists yet:
window display is PARTIAL (created, not shown), folder list /
navigation / file operations remain FAIL (not reached).
Imports measure 1,107 of 1,292 implemented (185 missing);
Notepad stays 301/301 and its QEMU regression PASSes, as do
seh_test, coop_thread_test and shell_view_test. Remaining
unresolved: TestCreate via GetProcAddress, ordinals
NInput.dll #2506, USER32.dll #2611 and SHCORE.dll #121 (names
not guessed), and the AppResolver / tray-notify
{DD313E04-FEFF-11D1-8ECD-0000F87A470C} classes.

Next step: make Shell_TrayWnd actually show and paint (style,
position, ShowWindow path, WM_PAINT / tray contents), then
the folder-window path. SagamiCode still cannot start or
render: no Windows PE is available locally to measure its
imports or size, and while a software DXGI/D3D11/
DirectComposition device now exists (CPU-backed resources,
swap-chain presentation and a vertex-buffer triangle path;
see `docs/win32-compatibility.md`), the GPUI renderer needs
DXBC shader execution with structured buffers and the
DirectWrite font/glyph stack, neither of which exists yet.
`CheckFeatureSupport` reports structured buffers as
unsupported and `DWriteCreateFactory` returns `E_NOTIMPL`, so
a GPUI program is expected to fail cleanly at device or
factory creation rather than draw incorrectly. The loader
limits that also blocked it are raised (48 MiB program file,
64 MiB image, 64 MiB heap, real TLS slots/template), and SEH
and the COM work above are the parts that also serve it.

### Phase 7: tray window creation path

API tracing measured the real `Shell_TrayWnd` creation:
style `0x82000000` (`WS_POPUP | WS_CLIPCHILDREN`), ex-style
`0x00000180` (`WS_EX_TOOLWINDOW | WS_EX_WINDOWEDGE`), requested
rect `0,0 0x0`, hidden. Explorer registers `SHELLHOOK`,
`Enable Balloon Tip` and `ShowOnlyQuickLaunchDeskBand`, then
creates the tray at zero size; sizing/showing is expected from
its own `WM_CREATE` handler, not from the creation call.

The first stopping cause was generic, not Explorer-specific:
`WM_NCCREATE` / `WM_NCCALCSIZE` / `WM_NCDESTROY` were never
delivered and `cbWndExtra` bytes were not modelled, so a
framework window procedure that attaches its object at extra
offset 0 during `WM_NCCREATE` read back NULL on `WM_CREATE`
and did nothing. Creation now delivers
`WM_NCCREATE` -> `WM_NCCALCSIZE` -> `WM_CREATE` with
`CREATESTRUCT` strings matching the A/W entry point, class
`cbClsExtra` / `cbWndExtra` are stored, and window/class extra
bytes work through `Get/SetWindowLong(Ptr)` and
`Get/SetClassLong(Ptr)`.

Captionless popup windows also keep their exact rect and
client area now (no forced Aero caption, 240x160 minimum, or
caption insets), `SHAppBarMessage` is a real appbar registry
(ABM_NEW/REMOVE/QUERYPOS/SETPOS/GETSTATE/GETTASKBARPOS/
ACTIVATE/GETAUTOHIDEBAR/SETAUTOHIDEBAR/WINDOWPOSCHANGED/
SETSTATE) feeding an appbar-aware `SPI_GETWORKAREA`,
`SetShellWindow` / `GetShellWindow` and shell-hook
registration keep real state (shell-hook message delivery is
not implemented yet), and `MsgWaitForMultipleObjectsEx` with
zero handles waits for messages instead of failing.
`GetProcAddress` resolves ordinal exports per DLL (ordinal
names never fall back across DLLs), comctl32 DSA/DPA dynamic
arrays are implemented (DSA_Create is ordinal 320), and
oleacc `GetRoleTextA/W` returns the MSAA role names.

With that, Explorer's tray `WM_CREATE` handler actually runs:
it creates DSA arrays (40-byte and 24-byte items), registers
`Logoff User`, sets `AllowConsentToStealFocus` and the
`TaskbarDPI_*` properties, sends `WM_CHANGEUISTATE`, calls
`SetWindowPos` at `0,0 0x0`, and registers the `Start` class.
It then still returns -1 from `WM_CREATE`, so `CreateWindowEx`
fails, no `ShowWindow` / appbar / `WM_PAINT` for the tray
follows, and Explorer waits in `MsgWaitForMultipleObjectsEx`
with an infinite timeout. The genuine Explorer taskbar is
therefore still not visibly displayed: window display remains
PARTIAL, and the folder window / list / navigation / file
operations remain FAIL (not reached). This is distinct from
the file-manager window, which is not created at all yet.

The generic taskbar-shaped path is verified by the new
`tray_window_test` PE (cbWndExtra object attachment,
captionless full-width 40px bottom strip, Start/clock
children, appbar docking, work-area exclusion,
`SetShellWindow` round-trip, `SW_SHOWNOACTIVATE`,
`WM_PAINT`): PASS in QEMU, as do `notepad_api_test`,
`shell_view_test`, `seh_test`, and the genuine Notepad
regression (301/301 imports). All 40 Win32 test PEs build.
Screenshots: `docs/win32-tray-window-qemu-20261231-1458.png`
(test program; the full-screen frame's strip lands behind
the desktop taskbar in the capture, so the strip itself is
not visible in that shot) and
`docs/explorer-phase7-qemu-20261231-1456.png` (genuine
Explorer, no tray visible). Imports measure 1,110 of 1,292
implemented by `tools/pe-imports.py` (182 missing); the
runtime stub counter reports 196 unresolved at load because
ordinal imports are no longer matched across DLLs.
Remaining unresolved, names not guessed: `TestCreate`,
`GetProcessWindowStation`, comctl32 ordinal 20, and ordinals
`api-ms-win-shell-shdirectory-l1-1-0.dll #292`,
`NInput.dll #2506`, `USER32.dll #2611`, `SndVolSSO.DLL #1`,
`dwmapi.dll #139`, `SHCORE.dll #121`, plus the AppResolver
and tray-notify classes.

Next step: find why the tray `WM_CREATE` handler returns -1
after registering the `Start` class, then tray sizing,
appbar registration, `ShowWindow` and painting; only after
that, the folder-window path.


## Shell GUI rendering: tray WM_CREATE progresses past Start

Three further stop causes in the tray `WM_CREATE` path were
found and fixed generically:

1. `oleacc!GetRoleTextW` now follows the oleacc string-id model
   (`1100 + (int)role` into oleaccrc). Shell code asks for role
   -829, string id 271, "Start", as the Start button's
   accessible name; returning 0 there made Start creation fail
   with `E_FAIL`, which propagated as `WM_CREATE` returning -1.
   Standard role names were also corrected to the oleaccrc
   wording, the NULL-buffer length no longer counts the
   terminator, and the call is traced.
2. comctl32 subclass functions are resolvable by ordinal
   (#410 SetWindowSubclass, #411 GetWindowSubclass, #412
   RemoveWindowSubclass, #413 DefSubclassProc) and now keep a
   real subclass chain: the most recent subclass runs first and
   `DefSubclassProc` walks to the next entry and finally to the
   base window/control procedure, instead of replacing the
   window procedure outright.
3. `CLSID_CAccPropServices` / `IAccPropServices` (oleacc dynamic
   annotation) is implemented as a real annotation store
   (identity string + MSAAPROPID -> VARIANT or IAccPropServer),
   with the full 18-slot vtable including the SetHwndProp /
   SetHmenuProp families and identity-string compose/decompose.
   Class atoms are also honoured everywhere a class name is
   accepted (`CreateWindowExA/W`, `FindWindowA/W`,
   `FindWindowExA/W`, `UnregisterClassA/W`, `GetClassInfoExA/W`),
   and `GetClassWord(GCW_ATOM)` returns the registered atom.

With that, in QEMU the genuine Explorer tray `WM_CREATE`
creates, in order: the `Start` child (title "Start"), a
`TrayButton`, a `TrayDummySearchControl`, and inside the tray
button a `Static`, a `Button`, a `ToolbarWindow32` and a
`DynamicContent1` search-highlights window, annotating the
latter through `IAccPropServices::SetHwndProp`. It then faults
on a null dereference (RIP RVA `0x14341A`, `cr2=0`) in a
destructor-like path after `DynamicContent1` creation, before
the tray is sized, shown or painted. The kernel exception log
now also dumps registers and the user stack so return addresses
name the caller chain.

Verification status (QEMU, genuine Windows 10 Explorer):

1. Explorer load: PASS
2. Shell thread runs: PASS
3. `WM_CREATE` runs: PASS (tray and children)
4. `Shell_TrayWnd` created: PASS (still `0,0 0x0`, hidden)
5. `Shell_TrayWnd` shown: FAIL (not reached)
6. Tray `WM_PAINT`: FAIL (not reached)
7. Taskbar drawn on screen: FAIL (screenshot shows only the
   SagamiOS desktop/terminal; no Explorer taskbar)
8. Explorer desktop: FAIL (not reached)
9. File manager window: FAIL (not reached)

Imports measure 1,111 of 1,292 implemented (181 missing).
Next step: identify the null member dereferenced after
`DynamicContent1` creation (which earlier call was expected to
initialise it), then tray sizing/appbar/`ShowWindow`/paint.

## Tray composition host initialisation

The null dereference after `DynamicContent1` creation was traced
to `CreateWindowInBand(band=16, tooltips_class32)` being refused:
only `ZBID_DESKTOP` was accepted, so the search-highlights
(FeedsContent) window initialisation failed and its partially
constructed composition host was destroyed with an unset
graphics-device member. `CreateWindowInBand` now accepts the
`ZBID_*` bands, stores the band on the window, orders top-levels
by band, and `GetWindowBand` reports it back. The predefined
`tooltips_class32` class also exists now.

Window management was tightened at the same time: 0x0
captionless popups keep their exact size, `IsWindowVisible(NULL)`
is FALSE, child/grandchild windows render and receive
`WM_PAINT` recursively with accumulated client origins,
`WM_ERASEBKGND` is delivered before `WM_PAINT`,
`WM_WINDOWPOSCHANGING`/`WM_WINDOWPOSCHANGED` and
`WM_PARENTNOTIFY` are sent, children get `WM_MOVE`/`WM_SIZE`,
`DestroyWindow` destroys children recursively,
`GetDesktopWindow` returns a real desktop window (`#32769`),
message-only windows (`HWND_MESSAGE`) and invalid parents are
handled, and the window/class limits were raised (256/128).

With the tooltip created, Explorer proceeds into the
FeedsContent composition host. The following now work well
enough for that initialisation to complete in QEMU:
`CreateDispatcherQueueController`, Compositor activation
(factory + `ActivateInstance`), `ICompositorDesktopInterop::
CreateDesktopWindowTarget`, `ICompositorInterop::
CreateGraphicsDevice`, `D3D11CreateDevice` (including
`ID3D11Multithread`, `IDXGIDevice`, `ID3D11Device4::
RegisterDeviceRemovedEvent`), `D2D1CreateDevice` (d2d1 ordinal
7) and a minimal Direct2D device/context, `DWriteCreateFactory`,
and `CLSID_WICImagingFactory2` / `IWICImagingFactory`.
Container/sprite visuals, easing functions, colour brushes and
`ICompositionTarget::put_Root` are accepted. Composition
drawing itself is not rasterised yet: visuals, surfaces and
Direct2D drawing calls are object-model only.

Explorer then continues past composition-host initialisation
and stops later with `std::terminate` (exit code 3) after
further device-removed event registration; the tray is still
`0,0 0x0` and hidden at that point, so the taskbar is not yet
sized, shown or painted.

Verification status (QEMU, genuine Windows 10 Explorer):

1. Explorer load: PASS
2. Shell thread runs: PASS
3. `WM_CREATE` runs: PASS (tray and children, incl. tooltip
   in band 16)
4. `Shell_TrayWnd` created: PASS (still `0,0 0x0`, hidden)
5. Composition host initialisation: PASS (DispatcherQueue,
   Compositor, DesktopWindowTarget, D3D11/D2D/DWrite/WIC,
   root visual)
6. `Shell_TrayWnd` shown: FAIL (not reached)
7. Tray `WM_PAINT`: FAIL (not reached)
8. Taskbar drawn on screen: FAIL (screenshot shows only the
   SagamiOS desktop/terminal; no Explorer taskbar)
9. Explorer desktop: FAIL (not reached)
10. File manager window: FAIL (not reached)

Regression checks: `tray_window_test` PASS (including band 16
tooltip creation, `GetWindowBand` round-trip and exact 0x0
size), `child_window` PASS, `hello` PASS, genuine Notepad
PASS. Next step: find the `std::terminate` after composition
initialisation, then tray sizing/appbar/`ShowWindow`/paint.

## Past composition initialisation: registry watcher, ExtensionFactory

The `std::terminate` after composition-host initialisation was
traced (terminate stack RVAs, then call-site disassembly) to
Explorer's Search registry watcher: it creates/opens
`HKCU\Software\Microsoft\Windows\CurrentVersion\Search`, then
registers `RegNotifyChangeKeyValue` with
`REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET |
REG_NOTIFY_THREAD_AGNOSTIC` and a threadpool wait on the event.
`RegNotifyChangeKeyValue` returned
`ERROR_CALL_NOT_IMPLEMENTED`, wil threw, and the exception was
uncaught. The in-memory registry also had only 48 keys, which
Explorer's start-up could exhaust, making `RegCreateKeyExW` fail
the same way.

Implemented, generically:

- Registry capacity raised (256 keys, 16 values/key, 64-char
  names, 512-byte values) and real change notification:
  `RegNotifyChangeKeyValue` async registration is one-shot like
  Windows (matching key/subtree + filter bit signals the event
  and removes the registration); the synchronous form pumps
  messages/timers while waiting. Key creation/deletion and value
  set/delete notify watchers.
- Threadpool waits are real: `CreateThreadpoolWait` /
  `SetThreadpoolWait` / `CloseThreadpoolWait` /
  `WaitForThreadpoolWaitCallbacks` and
  `RegisterWaitForSingleObject` / `UnregisterWaitEx` keep state,
  fire once per arming (synchronously on signal in the
  cooperative thread model, timeouts from the message pump), and
  can be re-armed from inside the callback.
- Sync objects: table raised 32 -> 128 and `CloseHandle` now
  frees sync objects instead of leaking every event/mutex.
- `WindowsUdk.ApplicationModel.AppExtensions.ExtensionFactory`
  activation works; its slot-10 request for the
  search-appearance extension
  (`com.microsoft.windows.extension.searchappearance`) returns
  NULL with `S_OK` because no app extensions are installed,
  which Explorer's caller handles. No fake extension is created.
- `Windows.UI.ViewManagement.UISettings` activation and its
  settings slots (hand preference, sizes, timings, animations,
  colour values, change-event registration, text scale) answer
  with the runtime's real light-theme/96-DPI settings.
  `Windows.Media.Speech.UserSpeechPreferences` activates, but
  its voice method still returns `E_NOTIMPL` (no speech voice is
  installed; returning a NULL voice with `S_OK` crashes the
  caller, so that is not done).
- A factory object's slot 6 is now always
  `IActivationFactory::ActivateInstance`, checked before
  class-specific slot-6 methods; answering an instance method on
  a factory previously handed back a NULL instance with `S_OK`.
- Ordinals identified from public export tables and implemented:
  `SHELL32.dll!#2` = `SHChangeNotifyRegister`,
  `UxTheme.dll!#138` = `ShouldSystemUseDarkMode` (FALSE, light
  theme), `UxTheme.dll!#132` = `ShouldAppsUseDarkMode` (FALSE).

With that, genuine Explorer proceeds past composition
initialisation, the Search registry watcher, ExtensionFactory
and UISettings, lays out the search-control children
(`SetWindowPos`/`ShowWindow` on ToolbarWindow32/Button/Static),
and then its tray `WM_CREATE` still returns -1 (last traced call
before the return is a duplicate `RegisterClass TrayButton`;
making duplicate registration return the existing atom as a
diagnostic did not change the result, so that is not the cause
and the Windows behaviour was kept). The tray remains `0,0 0x0`
and hidden, Explorer stays in its message wait, and no taskbar
is drawn. Imports measure 1,114 of 1,292 implemented (178
missing); Notepad remains 301/301.

Verification status (QEMU, genuine Windows 10 Explorer):

1. Composition host initialisation: PASS
2. Taskbar drawn: FAIL (tray `WM_CREATE` returns -1, not sized,
   shown or painted; screenshot shows no Explorer taskbar)
3. Explorer desktop: FAIL (not reached)
4. Taskbar + desktop together: FAIL (not reached)
5. File manager window: FAIL (not reached)
6. Mouse/keyboard operation of Explorer windows: NOT TESTED
   (no Explorer window is shown yet)

Next step: find why tray `WM_CREATE` returns -1 after the
search-control layout (the failing sub-step is not yet traced;
candidates include the `TaskbarMonitor` window property never
being set and the unimplemented `SHCORE.dll!#121` /
`UserSpeechPreferences` voice method), then tray
sizing/appbar/`ShowWindow`/`WM_PAINT`.

## Past the search layout: MUI strings, Storage, Json, SysPager

The tray `WM_CREATE` -1 after the search-control layout was
traced to MUI string resources: Explorer reads tray button
titles with `FindResourceExW(RT_STRING)` directly (Task View,
string id 900), and explorer.exe carries no RT_STRING section
(the strings live in its .mui file), so the lookup failed and
button creation aborted. `FindResourceExW`/`FindResourceW` now
synthesise the standard 16-string RT_STRING block from this
layer's own built-in UI strings when the image has none, and
`LoadResource`/`SizeofResource`/`LockResource` recognise the
synthesised block. Resource misses are traced. `SHCORE.dll!#121`
was identified as `SHRegSetValue` and implemented over the
registry store.

With that, genuine Explorer creates the Task View button, the
News and interests (DynamicContent2) control and the tray
notify window's children. That path needed, and now has:

- `Windows.Storage.StorageFolder` statics
  (`GetFolderFromPathAsync`), completed
  `IAsyncOperation<StorageFolder/StorageFile/String>` and
  `IAsyncAction` objects, and a separate `IAsyncInfo` object
  (its slots overlap the operation's own Completed/GetResults
  slots, so QueryInterface returns a distinct object).
- `IStorageFolder` async item operations (Create/Get
  File/Folder/Item) resolving names under the folder path.
  Existence in the VFS is not checked yet.
- `Windows.Storage.FileIO` `ReadTextAsync` (empty JSON object
  for .json paths, empty otherwise; the file is not in the VFS
  yet) and `WriteTextAsync` (not persisted yet).
- `Windows.Data.Json.JsonObject` Parse/TryParse of the empty
  object, named getters reporting not-present, and a separate
  `IJsonValue` object (ValueType Object, GetObject, Stringify
  "{}").
- The predefined `SysPager` common-control class (plus
  updown/datetime/monthcal/IP-address/link/combobox-ex class
  names), whose absence made TrayNotifyWnd creation fail.

Current stopping point: the tray `WM_CREATE` now succeeds.
The NULL+0xA2 fault was the unimplemented-import stub writing
its index into `rdi`, which is callee-saved in the MS x64 ABI;
the stub now uses `r10`. COM vtable slots in the Explorer
shell/misc layers were SysV-ABI and read `this` from `rdi`;
they are now `ms_abi`. The Shell Rebar BandSite
(`{ECD4FC4D-...}`, aggregated by Explorer's wrapper) and Shell
Band Site Menu (`{ECD4FC4E-...}`) are implemented: IBandSite,
IObjectWithSite, IOleWindow (owns a real `ReBarWindow32`
child), IOleCommandTarget, IPersistStream, and the
`{EB0FE175-...}` docking interface Explorer asks for.
`IUnknown_Exec` (shlwapi #164) forwards to IOleCommandTarget,
and `OpenRegStream` (shell32 #85, wide strings) returns an
empty stream for missing values instead of NULL.

Measured in QEMU with genuine Explorer: `Shell_TrayWnd`
`WM_CREATE` result=1, tray sized `0,692 1024x40`, Start
`0,0 48x38`, search `48,0 320x38`, Task View `368,0 48x38`,
rebar `416,0 540x38`, TrayNotify `956,0 66x38`. The tray is
still hidden (`visible=0`); `ShowWindow` for the tray itself,
tray `WM_PAINT` and taskbar drawing are not reached yet.
After `SetBandSiteInfo`, `Exec` cmd 0, `OpenRegStream` and
BandSite `IPersistStream::Load`, Explorer faults reading a
NULL member at offset +0x60 while adding a band
(Explorer RVA 0x1D9C1). That member is the next stopping
point; desktop (Progman/WorkerW) and the file-manager window
remain unreached. Notepad regression was not re-run in this
pass; `explorer_stop_test`, `tray_window_test` and
`shell_view_test` ran without exceptions but did not exit
within the harness window, so they are not counted as PASS.

Verification status (QEMU, genuine Windows 10 Explorer):

1. Explorer load / shell thread / SEH: PASS
2. `Shell_TrayWnd` created, tray `WM_CREATE` succeeds: PASS
3. Tray sizing and child layout: PASS (see rects above)
4. `Shell_TrayWnd` shown: FAIL (not reached)
5. Tray `WM_PAINT`: FAIL (not reached)
6. Taskbar drawn on screen: FAIL (screenshot shows no
   Explorer taskbar)
7. Explorer desktop: FAIL (not reached)
8. File manager window: FAIL (not reached)

## Taskbar / desktop / file-manager rendering pass

The `{EB0FE175-...}` interface is `IDeskBarClient`
(`SetDeskBarSite` / `SetModeDBC` / `UIActivateDBC` / `GetSize`),
not a docking-window interface; it is now implemented as such,
with the site punk retained. `CLSID_BandSiteMenu` is split into
real sub-objects: `IContextMenu3` (no band items registered
yet, so `QueryContextMenu` adds none), `IShellService`
(`SetOwner` retains the owner), `IObjectWithSite`, `IBandHost`
(`CreateBand` creates the band class through the normal COM
registry and adds it to the owner site; classes this runtime
does not provide fail with `REGDB_E_CLASSNOTREG`), and
`IOleCommandTarget` forwarding to the owner site. BandSite
`Exec` is honest per command: `DBID_BANDINFOCHANGED`,
`DBID_DELAYINIT` and `DBID_FINISHINIT` succeed,
`DBID_SHOWONLY` shows/hides the rebar window, other commands
return `E_NOTIMPL`. `AddBand` now hosts the band: it calls
`IObjectWithSite::SetSite`, reparents the band window into the
rebar window and calls `IDeskBand::ShowDW(TRUE)`.

Measured in QEMU with genuine Explorer after these changes:
the tray still sizes to `0,692 1024x40` with the same child
layout, and still faults at Explorer RVA 0x1D9C1 reading the
NULL +0x60 member while adding a band, after
`IUnknown_Exec` DBID_DELAYINIT. The tray is still hidden;
`ShowWindow`, tray `WM_PAINT`, taskbar drawing, desktop and
file manager remain unreached. The +0x60 member is set from
the tray object in the wrapper constructor, so something
between construction and band-adding clears or never sets it;
that is the next stopping point to isolate.

Tests (QEMU): `band_site_test` (new), `tray_window_test` and
`shell_test` PASS (exit code 0). All 41 Win32 test PEs build.
Genuine Explorer: NO-EXIT (fault above). Notepad regression
was not re-run in this pass.

## BandSite aggregation / taskbar shown pass

The +0x60 fault was COM aggregation: Explorer aggregates the
Rebar BandSite into its wrapper object, but the inner site's
AddRef/Release did not delegate to the outer unknown, so the
wrapper was destroyed early and its tray member cleared. The
BandSite now implements aggregation properly (non-delegating
unknown for IID_IUnknown, inner interfaces delegate
AddRef/Release to the outer, QueryInterface(IID_IUnknown)
returns the outer identity, unknown IIDs forward to the outer
with a recursion guard), plus `IServiceProvider` (forwarding
to outer/desk-bar/site) and `IInputObjectSite`. `AddBand`
gives the band the aggregated object as its site, reads
`IDeskBand::GetBandInfo` (slot 8) into the band record, and
the rebar window is parented into the desk bar (tray) window.

Two further stopping points fell in the same pass. The
task band's `SetSite` creates `MSTaskSwWClass`, whose
WM_CREATE calls `IUnknown_SetSite` on its task-list object;
that failed with E_NOINTERFACE because the misc layer's
IID_IObjectWithSite had one wrong byte
(`...00AA003C7352` instead of `...00AA003D7352`). With that
fixed, SetSite/GetBandInfo/GetWindow/ShowDW all complete,
`MSTaskListWClass` and its tooltip/thumbnail windows are
created, and the tray is shown: `ShowWindow Shell_TrayWnd
cmd=5 rect=0,700 1024x32`, followed by tray `WM_PAINT`.
Explorer then runs to its message-loop wait with no
exception. `CLSID_StartMenuCacheAndAppResolver`
(`{660B90C8-...}`) is provided as an empty start-menu cache
(query slots return E_NOTIMPL), `RegisterDragDrop` keeps the
target per window, the BandSiteMenu host vtable covers the
undocumented slot 7 the tray calls (E_NOTIMPL), and the
DSA/DPA handle layout now matches comctl32 (cItem first),
which Explorer reads directly during BandSite Save.

Not yet reached: the tray paint does not produce visible
taskbar pixels in the QEMU screenshot (the Win32 frame is
present but black where the tray should draw; composition /
GDI paint content is the next stopping point), and the
desktop (Progman/WorkerW) and file-manager window remain
unreached. Taskbar/desktop/file-manager visual rendering is
therefore not claimed.

Tests (QEMU): `band_site_test` (including new aggregation
checks), `tray_window_test`, `shell_test` and genuine
Notepad PASS (exit code 0). All 41 Win32 test PEs build.
Genuine Explorer reaches the message-loop wait, no exception.

## Taskbar strip visible pass

The tray paint was in fact reaching the Win32 frame (the
1024x32 tray strip is fully opaque in the composite, and
Start/search/TrayButton/ReBar/TrayNotify children all receive
WM_PAINT), but it was not visible on screen: the desktop
client window was clamped to the full screen height, so the
frame's bottom strip sat under the SagamiOS taskbar, and the
window did not follow later frame growth. The client window
now fits the usable desktop area between the top bar and the
taskbar and resizes when the submitted frame size changes.
With that, the genuine Explorer taskbar strip is visible in
the QEMU screenshot: a light band with the search box outline
and the tray-notify segment. This is Explorer's own window
tree painting through WM_PAINT, not a substitute taskbar.

Supporting generic fixes from the same pass:
`MsgWaitForMultipleObjects` honours QS_PAINT (synthesising
WM_PAINT and reporting input available, so a shell waiting in
MsgWait gets its first paint), child invalidation propagates
to the top ancestor the pump watches, `RedrawWindow`
RDW_UPDATENOW delivers WM_PAINT immediately (including first
paint) and RDW_ALLCHILDREN invalidates the subtree, and
`BeginBufferedPaint` shifts the memory DC viewport by the
target rect origin so target-space painting lands correctly.

ReBar band layout is now implemented: RB_INSERTBAND /
RB_SETBANDINFO read hwndChild/cx/cxIdeal at the correct x64
REBARBANDINFO offsets, bands are laid out left to right at
the rebar height with the last band stretching, and the
layout re-runs when the rebar is resized. BandSite `AddBand`
registers the hosted band with the rebar control using the
GetBandInfo ideal/min width; Explorer never sends
RB_INSERTBAND for the task band, so the host sizing is what
gives `MSTaskSwWClass` its real size (504x30, WM_PAINT
delivered) instead of 0x0.

Not yet reached: Start icon, clock text and task-list
contents do not paint yet (`MSTaskListWClass` and
`TrayClockWClass` remain width 0; Explorer computes those
widths as 0, which is the next stopping point to isolate),
and the desktop (Progman/WorkerW) and file-manager window
remain unreached. Full taskbar/desktop/file-manager visual
rendering is therefore not claimed; the visible strip above
is the current measured state.

Tests (QEMU): `band_site_test`, `tray_window_test` and
`shell_test` PASS (exit code 0). Genuine Explorer reaches the
message-loop wait with no exception and the taskbar strip
visible in the screenshot. Notepad was not re-run in this
pass.

## Taskbar rendering phase 2 pass

Generic fixes landed in this pass, each measured against the
genuine Explorer taskbar in QEMU:

- `DrawText` with `DT_CALCRECT` now reports the needed width
  (it previously left `rect.right` untouched, so callers sizing
  from a zero-width rect got width 0), `DrawTextW` converts
  UTF-16 to UTF-8 instead of replacing non-ASCII with `?`, and
  `GetTextMetricsW` fills the wide struct instead of the ANSI
  one. `GetObject` returns a real `LOGFONT` for font objects.
- shlwapi ordinal 197 `SHFillRectClr` is implemented (the tray
  background fill Explorer calls on every paint), along with
  #165 `SHSetWindowBits` and #478/#479/#481 `IUnknown_*IO`.
  api-set DLL names now map to their host DLL in symbol lookup,
  so ordinal imports through api-sets resolve instead of all
  reporting unimplemented.
- `GetSystemMetrics` returns the 96 DPI defaults for the
  scroll/icon/edge/menu sizes it previously answered 0 for, and
  `SPI_GETNONCLIENTMETRICS` writes the correct
  `NONCLIENTMETRICSW` layout with real `LOGFONTW` entries
  (previously every font height was 0 and the face empty).
- `GetLocaleInfo` type handling was corrected (the date/time
  format types were mis-mapped and `LOCALE_RETURN_NUMBER`
  queries answered empty); ja-JP short time/date formats are
  returned, and the registry is seeded with
  `Control Panel\International` plus Explorer
  `Advanced`/`Search` defaults so the shell reads real
  settings (search box mode, task view button, clock shown).
- The `TaskbarPearl` theme part draws the four-pane Start
  glyph instead of a generic button face with a frame.
- Shell-hook delivery is implemented: windows registered with
  `RegisterShellHookWindow` now actually receive the
  `SHELLHOOK` message (`HSHELL_WINDOWCREATED`,
  `HSHELL_WINDOWACTIVATED`, `HSHELL_REDRAW`,
  `HSHELL_WINDOWDESTROYED`) for top-level windows. Registration
  previously delivered nothing.

Measured state in QEMU with the genuine Explorer: the taskbar
strip remains visible and painting (Start 48x30, search box,
task-view button, ReBar with `MSTaskSwWClass` at real size,
TrayNotify 102x30), Explorer reaches its message-loop wait
with no exception, and clicking the Start button area is
delivered to the guest (cursor lands on Start) but no start
menu opens yet.

Not yet reached, stated plainly: the Start glyph, clock text
and task-list contents still do not appear on screen.
Paint tracing shows why: Explorer renders the pearl into a
16x16 offscreen bitmap during Start `WM_PAINT` and presents
it through Windows.UI.Composition, which this runtime accepts
but does not rasterise yet; disabling composition activation
does not make Explorer fall back to GDI. `TrayClockWClass` and
`MSTaskListWClass` are still sized width 0 by Explorer itself
(the clock never queries `HideClock`; the task list has no
pinned or running buttons to show in this environment). The
desktop (Progman/WorkerW) is never created in the observed
run and the file-manager window (CabinetWClass) remains
unreached. Start/clock/task-list/desktop/file-manager visual
rendering is therefore not claimed.

Tests (QEMU): `text_measure_test` and `shell_hook_test` are
new and PASS (exit code 0), as do `tray_window_test` and
`band_site_test`. The Explorer verify plan now also clicks
Start and captures the result.

## Composition rasterisation, registry persistence, Aero buttons

Windows.UI.Composition now keeps real visual-tree state instead
of accepting and discarding calls: Compositor activation,
ContainerVisual/SpriteVisual creation, colour and surface
brushes, VisualCollection insert/remove/count,
DesktopWindowTarget root attachment, and IVisual
size/offset/visibility read back through the public IDL slot
order. SpriteVisuals composite over their target window after
GDI painting, clipped to that window, with per-pixel alpha for
surface brushes. Unsupported slots return E_NOTIMPL.
Animations/easing objects are created but not evaluated, and
DrawingSurface BeginDraw (the D2D interop) is not implemented
yet; Explorer was not observed using it in the taskbar path.
Measured Explorer composition use is a hidden black
SpriteVisual per Start/Task View button (hover background);
the Start glyph itself is rendered by Explorer into a 16x16
offscreen bitmap via the TaskbarPearl theme part, and its
transfer to screen is still being traced, so the glyph, clock
text, task-list contents and start menu are still not claimed
as rendered. `TrayClockWClass`/`MSTaskListWClass` remain
width 0 by Explorer's own layout in this environment.

The registry tree is larger (384 keys, 24 values per key,
128-char names), records last-write FILETIMEs returned by
RegQueryInfoKey/RegEnumKeyEx, and persists to the VFS
(`/tmp/sagami-registry.bin`, this runtime's own versioned
format, not a Windows hive) on mutation/flush, overlaying the
seeded defaults on the next program run. /tmp does not survive
a reboot, so persistence is within a boot; security
descriptors, WOW64 redirection and hive load/save are not
implemented. GetTimeFormatEx/GetDateFormatEx now honour the
picture string and TIME_NOSECONDS instead of always returning
seconds.

Aero caption buttons were re-measured from the supplied
Windows 7 references: minimise/maximise 28px, close 45px,
height 19px, 2px below the top glass edge, 8px from the right
edge, 1px seams, with correspondingly smaller glyphs; the
same rects drive hit-testing. This is measured geometry, not
a claim of pixel-identical glass over arbitrary wallpapers.

Ordinal APIs implemented from measured Explorer calls:
USER32 #2005 NtUserSetChildWindowNoActivate and dcomp #1046
NtDCompositionGetFrameStatistics (reporting software
composition honestly). Unimplemented Explorer imports fell
from 183 to 181 in the QEMU run; the remainder are named in
the serial log when called.

Tests (QEMU, exit code 0): new `composition_test`, plus
`shell_test`, `tray_window_test`, `band_site_test`,
`text_measure_test`, `shell_hook_test`, `layered_glass_test`,
`winui_activation_test`, `notepad_api_test`. The genuine
Explorer run remains NO-EXIT (message-loop wait, expected)
with the taskbar strip painting and Start click delivered;
no start menu opens yet.

## Explorer restart pass: identity, session, GDI alpha (2027-01-01)

Measured baseline before this pass: the genuine Windows 10
Explorer (10.0.19041.6456, local test copy only) reaches
Shell_TrayWnd creation, WM_CREATE, real tray layout (Start
48x30, search 320 wide, Task View, ReBar + MSTaskSwWClass,
TrayNotify 102x30), paints the taskbar strip, and waits in
MsgWait without exiting. 1,124 of 1,292 imports are
implemented; only 8 unimplemented imports were actually
called (NInput #2506, USER32 #2611, SndVolSSO #1, dwmapi
#139, PolicyManager_GetPolicyInt, shlwapi-winrt-storage
#635, SHELL32 #181 and #60). CoCreateInstance succeeded
18 of 31 times. Progman/WorkerW and CabinetWClass were
never created (0 occurrences in the serial log), so the
desktop (Phase 3) and file-manager (Phase 4) windows are
not reached yet; no fake shell window stands in for them.

Fixes in this pass, each in the shared Win32 runtime:

- Process identity is consistent: QueryFullProcessImageNameW
  and Process32FirstW answer from the actual program path,
  and the QEMU harness launches a program under its real
  install name (Explorer as C:\Windows\explorer.exe).
- Version answers are consistent (GetVersion, GetVersionEx,
  RtlGetVersion, RtlVerifyVersionInfo, registry) and
  VerifyVersionInfoW / RtlVerifyVersionInfo now compare for
  real instead of always returning TRUE. The reported
  release stays Windows 7 SP1 (6.1.7601): measured by
  bisection, reporting Windows 10, or answering IsOS true
  for Windows 8/8.1/10, makes the genuine Explorer exit
  with code 1 during startup (right after the
  ExplorerStartupTraceRecorded registry read, before
  ExplorerIsShellMutex) instead of building the tray. The
  modern-shell gate behind that exit is not understood yet.
  Seeding the Winlogon Shell value also did not change the
  exit, so it is deliberately not seeded.
- Session/window-station/desktop APIs answer for the one
  interactive session: GetProcessWindowStation (WinSta0),
  GetThreadDesktop / OpenInputDesktop / OpenDesktopW /
  CreateDesktopW (Default only; other names fail honestly),
  SwitchDesktop, CloseDesktop / CloseWindowStation,
  GetUserObjectInformationW (UOI_NAME/TYPE/IO),
  EnumDesktopsW, EnumWindowStationsW,
  WTSGetActiveConsoleSessionId = 1.
- Deferred work runs while waiting: the MsgWait loop pumps
  thread-pool timers and deferred callbacks;
  CreateTimerQueueTimer / ChangeTimerQueueTimer /
  DeleteTimerQueueTimer are really scheduled, QueueUserAPC
  is queued, and alertable SleepEx delivers APCs with
  WAIT_IO_COMPLETION.
- SystemParametersInfoA delegates to the W implementation
  (it previously returned success without writing anything);
  SPI_GETDESKWALLPAPER / SPI_SETDESKWALLPAPER,
  SPI_GETICONMETRICS and SPI_GETICONTITLELOGFONT are
  answered.
- GDI transfers honour alpha and ROPs: AlphaBlend no longer
  double-multiplies premultiplied pixels; BitBlt/StretchBlt
  implement SRCCOPY/SRCAND/SRCPAINT/SRCINVERT/NOTSRCCOPY/
  NOTSRCERASE/SRCERASE/DSTINVERT/BLACKNESS/WHITENESS/
  MERGECOPY/MERGEPAINT, and a fully transparent black
  source pixel (untouched composition/cache surface) no
  longer paints opaque black over the taskbar background;
  TransparentBlt and MaskBlt are implemented;
  StretchDIBits honours source offset, ROP, 8bpp palette
  and premultiplied 32bpp alpha (ignoring it painted the
  Start button and tray areas solid black);
  BeginBufferedPaint keeps BP_PAINTPARAMS flags/blend,
  BPPF_ERASE starts transparent, and EndBufferedPaint
  alpha-composites when a blend is specified.

Verification (QEMU): `make -j4` with no warnings; all 46
Win32 test PEs build; shell_identity_test (new: identity,
version comparison, session/station/desktop names,
SPI A/W agreement, timer-queue/APC delivery in MsgWait,
AlphaBlend midpoint, SRCAND/SRCPAINT, TransparentBlt,
BufferedPaint transparency), tray_window_test,
band_site_test, composition_test and notepad_api_test
PASS with exit code 0; the genuine Notepad paints its
window; the genuine Explorer again reaches the taskbar
strip and waits in MsgWait, with the Start area no longer
solid black in the captured frame.

Still not reached, stated plainly: Start glyph transfer to
screen, clock text and task-list contents
(TrayClockWClass / MSTaskListWClass stay width 0 by
Explorer's own layout here), start menu (a separate
process on Windows 10, outside the current one-PE model),
Progman/WorkerW desktop, CabinetWClass file manager,
folder listing/navigation/selection. Phase 1 (startup,
imports, COM) and the visible part of Phase 2 (tray strip,
Start/search/Task View geometry, click delivery) are
measured; Phases 3 and 4 remain blocked on the desktop
creation gate, which is the next stopping cause to trace.

## Toolbar, notification icons, drawing surface and D2D pass (2027-01-01)

Generic Win32 runtime work, each piece measured in QEMU:

- ToolbarWindow32 keeps real button state: TB_ADDBUTTONS /
  INSERTBUTTON (A/W), DELETEBUTTON, GETBUTTON, BUTTONCOUNT,
  COMMANDTOINDEX, GETITEMRECT, GETMAXSIZE, GETIDEALSIZE,
  state toggles/queries, SETCMDID, CHANGEBITMAP/GETBITMAP,
  GETBUTTONTEXT, GET/SETBUTTONINFO, ADDSTRING (A/W, the wide
  message number corrected), SETBUTTONSIZE/BITMAPSIZE,
  SETBUTTONWIDTH as min/max bounds, image-list slots
  (normal/hot/disabled/pressed), padding, extended style,
  hot item, rows, indent, max text rows, list gap, parent and
  tooltips handles. Buttons paint with their image-list icon
  (alpha honoured) and label; a click posts WM_COMMAND with
  the button id to the parent. Toolbar state is cleared when
  the window is destroyed.
- ImageList keeps flags, background colour and masks;
  ImageList_Draw/DrawEx composite premultiplied alpha instead
  of forcing pixels opaque, strip bitmaps are cut into cells,
  and DrawEx/GetIconSize/SetIconSize/SetBkColor/GetBkColor/
  Replace/SetImageCount/AddIcon/ReplaceIcon/GetIcon are
  implemented.
- Shell_NotifyIcon maintains a real registry keyed by
  (hWnd, uID) or GUID: NIM_ADD (duplicate fails with 183),
  MODIFY/DELETE (unknown fails with 1168), SETFOCUS and
  SETVERSION. Registered icons are reflected as buttons in
  the tray toolbar (the ToolbarWindow32 under TrayNotifyWnd)
  and paint their actual icon pixels; clicking one delivers
  the registered callback message to the owner window
  (version-4 packing included), and Shell_NotifyIconGetRect
  answers the button's screen rect. It previously always
  returned FALSE with ERROR_CALL_NOT_IMPLEMENTED.
- ICompositionDrawingSurfaceInterop is implemented with its
  own IUnknown vtable: BeginDraw hands back an
  ID2D1DeviceContext rasterising into the drawing surface,
  EndDraw/Resize/ResumeDraw/Scroll/SuspendDraw work, unknown
  interfaces on a drawing surface now fail with
  E_NOINTERFACE instead of fake S_OK, and CreateDrawingSurface
  validates its size and slot. The ICompositorInterop IID
  bytes were wrong (two bytes), so CreateGraphicsDevice was
  never reached before; fixing that exposed the next stops.
- Direct2D is a narrow software rasteriser instead of
  S_OK-and-discard: bitmaps keep pixels (CreateBitmap with
  initial data, CreateBitmapFromDxgiSurface), solid brushes
  keep colour/opacity, and a device context implements
  Clear, FillRectangle, DrawRectangle, DrawBitmap (both
  forms), BeginDraw/EndDraw, SetTarget/GetTarget,
  GetSize/GetPixelSize. ID2D1Device1::CreateDeviceContext
  works. Unimplemented DX slots return E_NOTIMPL and log
  their kind and slot number. ID2D1DeviceContext5
  CreateSvgDocument/DrawSvgDocument keep the XML and
  rasterise rect/circle/ellipse/polygonal-path fills;
  other SVG features are not rendered. DirectWrite gained a
  minimal format/layout model (CreateTextFormat,
  CreateTextLayout, metrics, font size) after Explorer
  terminated on the unimplemented CreateTextFormat slot.
- The TaskbarPearl glyph is dark at rest on the light
  taskbar (white was invisible) and white when hot/pressed.

Measured state in QEMU with the genuine Explorer: it again
reaches the message-loop wait (NO-EXIT) with the taskbar
strip painting (Start 48x30, search 320, Task View, ReBar
504 wide with MSTaskSwWClass, TrayNotify 102x30), now also
creating its composition graphics device, D2D device and
SVG documents on the way. Tests: explorer_cc_test (toolbar
buttons, image-list alpha, Shell_NotifyIcon round-trip) and
composition_test (drawing surface BeginDraw, D2D clear/fill,
surface brush on a sprite visual) PASS with exit code 0, as
do tray_window_test and band_site_test; all 46 test PEs
build and the kernel builds with no warnings.

Still not reached, stated plainly: the Start glyph transfer
is not yet visible in the captured frame (Explorer paints
the pearl into a 16x16 offscreen bitmap; no
CreateDrawingSurface call is observed in the taskbar path),
TrayClockWClass and MSTaskListWClass are still sized 0 by
Explorer itself (the clock never queries HideClock; the
task list has no pinned or running buttons in this
environment), no notification icon is registered by
Explorer itself in the observed run, and the desktop
(Progman/WorkerW) and file-manager window (CabinetWClass)
are never created. The start menu remains a separate
process on Windows 10, outside the current one-PE model.

## Tray clock and task list sizing (2027-01-01)

The tray clock width was 0 because its sample-string
measurement ran during taskbar creation, before any frame
surface existed, and DrawText with DT_CALCRECT failed when
the DC had no canvas. DT_CALCRECT is now pure measurement
and works without a surface. With that, Explorer measures
its samples (11:00/23:00, 1990/09/22, the seven weekday
names), sizes TrayClockWClass to 52x30, and paints the
system time (observed "15:30" in the QEMU framebuffer).
The date and weekday are measured but not drawn at the
current 30px client height; the strip is still sized
1024x32 by Explorer, so the two-line time+date layout is
not reached yet.

Supporting fixes measured in the same runs: weekday names
in GetDateFormat are computed from the civil date (Explorer
probes 1987/1/1..7 with wDayOfWeek=0), GetLocalTime reports
the real day of week, GetLocaleInfo constants match the
documented LOCALE_* values and unknown types fail instead
of returning empty success, child windows receive
WM_SIZE/WM_MOVE at creation, MoveWindow sends
WM_WINDOWPOSCHANGING/CHANGED, DeferWindowPos holds 128
entries, the theme pool holds 128 themes, unregistered
theme APIs (GetThemeBitmap and friends) now fail honestly
instead of returning S_OK with untouched outputs,
TMT_COMPOSITED/TMT_BGTYPE values are corrected, light
taskbar theme text is dark, alpha-0-with-colour GDI pixels
paint opaque (reserved byte) while all-zero pixels stay
transparent, SaveDC/RestoreDC snapshot the full DC state,
DeleteDC frees the DC-owned default bitmap (every buffered
paint leaked one GDI pool slot; the 128-slot pool was
exhausted within seconds), and the GDI/DC pools are larger.

MSTaskListWClass now receives its parent size (452x30
observed) after the band layout settles, but no task
buttons are created yet: there are no pinned items and no
running-window notifications in this environment, so the
task list area paints empty. The Start glyph is still not
visible in the captured frame: Explorer renders the pearl
into a 16x16 DIB (nonzero pixels confirmed) and copies it
for hover/pressed, but no AlphaBlend or direct
DrawThemeBackground into the buffered paint DC is observed
for the rest state, and the image it StretchDIBits is all
zero. Start clicks are delivered; the start menu remains
a separate process. Desktop (Progman/WorkerW) and file
manager (CabinetWClass) are still not created.

## Start glyph and Windows 7 binaries (2027-01-01)

The Start glyph now paints. Explorer renders the pearl into
a 16x16 DIB, then recolours it by writing through the
BITMAP.bmBits pointer returned by GetObject; this runtime
returned only 24 bytes without bmBits, so the recolour
failed and painting stopped before the AlphaBlend transfer.
GetObject now reports bmBits (and the DIBSECTION header for
larger buffers), and the QEMU framebuffer shows the black
four-pane glyph at 16,7 in the 48x30 Start window, with the
clock painting the system time next to it. The date/weekday
second line is still not reached: the task band itself
reports a 32px minimum height (GetBandInfo), so Explorer
keeps the strip at 1024x32 and the clock at one line.
MSTaskListWClass is sized but still has no buttons (no
pinned items, no running-window notifications). Desktop
and file manager are still not created, and the Windows 10
start menu remains a separate process.

Windows 7 binaries (tested locally, never bundled):
the real Windows 7 Explorer now starts through CRT
initialisation (msvcrt data imports _fmode/_commode/_wcmdln
are real cells, __wgetmainargs/__getmainargs fill
argc/argv/envp, _onexit registers) and waits in GetMessage
after creating ExplorerIsShellMutex and the
_fCanRegisterWithShellService event; Shell_TrayWnd is not
created yet in that path. The real Windows 7 Notepad opens
its window and menu and exits 0 under the verification
harness. The real Windows 7 Regedit creates its main
window with tree/list/status children and exits 0, but the
children are laid out with zero height in the captured
frame, so registry browsing is not verified yet. Registry
enumeration now has the ANSI and legacy forms
(RegEnumKeyExA/RegEnumValueA/RegQueryInfoKeyA/RegEnumKeyA/W,
RegOpenKeyA/W); persistence is still same-boot only, not a
Windows hive file, and reboot persistence is not claimed.

Windows 7 Explorer taskbar: the shell thread is created through
SHLWAPI ordinal 16 (SHCreateThread), so ordinal-only imports are
now resolved by their published names (#16 SHCreateThread,
#154 StrCmpNICW, #460 SHExpandEnvironmentStringsW,
#618 SHWindowsPolicy, #219 QISearch, #24 SHStringFromGUIDW,
#184/#213 IStream_Read/Reset, #630 SHRegGetBoolValueFromHKCUHKLM,
#172/#174/#199 IUnknown_GetWindow/SetSite/Set, #158 StrCmpICW,
#629 SHRegGetValueFromHKCUHKLM, #635/#491 SHGetShellKey(Ex);
SHELL32 #660 FileIconInit, #176 SHSetInstanceExplorer,
#165 SHCreateDirectory, #155 ILFree, #17 ILRemoveLastID,
#723 SHCreateSessionKey, #727 SHGetImageList).
CLSID_GlobalOptions/IGlobalOptions is a real stored-property
object, and the process reference behind
SHSetInstanceExplorer/SetProcessReference is stored with real
AddRef/Release. With those, the real Windows 7 Explorer creates
Shell_TrayWnd, runs its WM_CREATE (Start button, TrayNotifyWnd,
TrayClockWClass, TrayShowDesktopButtonWClass, ReBarWindow32,
MSTaskSwWClass), sizes the tray to 1024x62, shows it and paints
the taskbar band in the QEMU frame. Child layout is still
incomplete (TrayNotify/clock widths are 0 in the captured
frame), and Progman/WorkerW desktop and CabinetWClass file
manager are not created yet; the band alone is not claimed as
desktop or file-manager completion. A cooperative thread
sleeping 60s also blocks the shell message loop in this
runtime, which is the next stopping point to remove.

Cooperative threads now have real stacks: CreateThread and
SHCreateThread queue the procedure and return before it runs,
and contexts switch at blocking points (GetMessage/WaitMessage/
MsgWait with no message, Sleep, waits), each with its own stack,
thread id and TEB stack bounds. The 60-second shell Sleep no
longer freezes the other loops, and TrayNotify/clock layout
completed in the captured frame (clock paints time, weekday and
date). coop_thread_test covers queueing, suspended/resume,
ExitThread and SHCreateThread callback order and passes in QEMU.

Still not reached, honestly: with both the main loop and the
tray thread taking turns, the real Windows 7 Explorer still
does not register Progman/WorkerW or CabinetWClass in the
captured runs, so the desktop background/icons and the file
manager are not claimed. The ordinals called during shell
startup are now identified by their published names and
implemented (SHELL32 #89 SHCloneSpecialIDList, #60
ExitWindowsDialog -- no dialog exists, so it reports
cancelled, #181 RegisterShellHook, #753 CheckStagingArea --
no staging area, so S_FALSE; SHLWAPI #212 IStream_Write,
#631 SHRegSetValue). EXPLORERFRAME #110/#111 remain
unidentified in published lists (Wine lists them as unnamed
stubs) and are not guessed. The CoCreateInstance failures
logged before Shell_TrayWnd creation are the next stopping
points to separate.

File-manager path, measured: launching the real Windows 7
Explorer with `/n,C:\` first crashed on the unimplemented
CharPrevW (now implemented, with CharPrevA), then stopped on
SHELL32 #190 ILCreateFromPathW (now registered by ordinal,
with #189 ILCreateFromPathA). It then exits with code 1 after
CoCreateInstance of CLSID_ExplorerManager
({1F849CCE-2546-4B9F-B03E-4004781BDC40}, the ExplorerFrame
class that creates Cabinet windows) fails with
REGDB_E_CLASSNOTREG. So the CabinetWClass file manager is
created by ExplorerFrame, not by explorer.exe itself, and is
not reached until that class exists with its real interface;
it is not faked here. In shell mode the same binary still
creates Shell_TrayWnd and paints the themed taskbar band and
clock in QEMU; Progman/WorkerW are still not registered.

Two rendering bugs found through the themed taskbar:
wsprintfW read %s as a narrow string, so Explorer's theme
class "TaskBar2Composited::TaskBar" became "T::T" and no
taskbar part matched (now %s/%ls are wide, %S/%hs narrow,
'*' widths folded); and control/menu/edit clipping used
frame coordinates against surface-coordinate clip rects, so
built-in controls vanished on windows away from the frame
origin (now origin-adjusted). The composited taskbar part
itself is translucent black/grey over glass; over the
current opaque background it still renders light, which is
recorded as a limitation, not hidden.
