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
  section is writable or executable, not both). The TLS directory
  is honoured: an index is allocated and written through
  `AddressOfIndex`, the template (raw data plus zero fill) is
  copied for the thread, and the TEB `ThreadLocalStoragePointer`
  (`gs:0x58`) points at the same 64-slot array `TlsAlloc` /
  `TlsGetValue` / `TlsSetValue` use, so `__declspec(thread)` and
  the explicit TLS APIs agree. Cooperative threads share that one
  slot set.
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
- **gdi32** (`win32_gdi.h`): brushes (solid, hatch and pattern),
  pens (including `CreatePenIndirect`), fonts, bitmaps, memory
  DCs, `TextOut`, `Rectangle`, `Ellipse`, `RoundRect`, `Arc`,
  `Pie`, `Chord`, `AngleArc`, lines, polygons (alternate and
  winding fill), `BitBlt`/`StretchBlt`/`PatBlt` (the common
  pattern ROPs), `StretchDIBits`, `SetPixel`/`GetPixel`, stock
  objects, text metrics and character widths, palettes
  (`CreatePalette`/`SelectPalette`/`RealizePalette`/
  `GetNearestColor`/`GetNearestPaletteIndex`/
  `GetPaletteEntries`), and coordinate state that actually shifts
  drawing: viewport/window/brush origins, window/viewport extents
  and scaling, arc direction, poly-fill mode, text character
  extra, graphics mode and world transform. World-transform
  translation is applied; scale/rotation are stored and reported
  but not yet applied to rasterisation, text character extra is
  included in character widths but not yet in `TextOut` spacing,
  and the miter limit is stored while joins stay square.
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
- **DXGI / Direct3D 11 / DirectComposition** (`win32_dx.h`): a
  software device. DXGI factory/adapter/output enumeration
  reports the real framebuffer mode and a software adapter;
  HWND and composition swap chains have CPU-backed buffers and
  `Present` blits into the window client area (re-blitted on
  repaint). The D3D11 device/context implement CPU-backed
  textures and buffers (`CreateTexture2D`/`CreateBuffer` with
  initial data, `Map`/`Unmap`, `UpdateSubresource`,
  `CopyResource`/`CopySubresourceRegion`), render-target /
  shader-resource / depth-stencil views,
  `ClearRenderTargetView`/`ClearDepthStencilView`, state objects,
  input-layout parsing, and DXBC-magic validation for shader
  objects. `Draw`/`DrawIndexed`/`DrawInstanced` rasterise
  triangles on the CPU when a vertex buffer and input layout
  describe `POSITION` (and optionally `COLOR`) attributes.
  DirectComposition targets, visuals, content and `Commit` attach
  a composition swap chain to its window. What does not exist is
  HLSL/DXBC shader execution: a program that generates vertices
  in a shader from structured buffers (the GPUI renderer does
  exactly that) gets no pixels from `Draw`, and
  `CheckFeatureSupport` honestly reports
  `ComputeShaders_Plus_RawAndStructuredBuffers_Via_Shader_4_x` as
  unsupported so such a program fails at device creation instead
  of rendering wrong output. `DWriteCreateFactory`,
  `D2D1CreateFactory` and `D3DCompile` return `E_NOTIMPL`, and
  unimplemented COM vtable slots return `E_NOTIMPL` rather than
  fake success.

- **Layered windows and Aero Glass** (`win32_compositor.h`):
  `WS_EX_LAYERED` and captioned windows composite through an
  independent, window-sized offscreen surface owned by each
  window (allocated on first composite, grown on resize,
  recycled through a free list on destroy, so create/destroy
  churn does not grow the heap). `SetLayeredWindowAttributes` /
  `GetLayeredWindowAttributes` apply constant alpha and colour
  key for real; `UpdateLayeredWindow` /
  `UpdateLayeredWindowIndirect` take a premultiplied BGRA
  surface from a memory DC (per-pixel alpha with
  `AC_SRC_ALPHA`, constant alpha, colour key, move/resize)
  and composite it in place of `WM_PAINT`.
  `DwmEnableBlurBehindWindow` blurs the backdrop behind the
  whole window (or a given region); captioned windows blur
  only their Aero frame (caption band and side/bottom
  margins, widened by `DwmExtendFrameIntoClientArea`). The
  blur is a premultiplied Gaussian approximation (three
  separable box passes, sigma about 4 px) with an Aero
  colourisation (saturation lift plus a whisper of pale blue;
  a heavier tint stacked with the caption fill into a milky
  white overlay and was removed). All frame strips of one
  window blur from a single pristine backdrop snapshot, so a
  strip never re-blurs its neighbour's already colourised
  output along their shared edge. The glass frame adds a
  diagonal specular
  reflection, top highlight and side sheen over a translucent
  tint, so the backdrop pattern shows through the glass,
  blurred. Captioned windows cast a soft drop shadow outside
  their rectangle. Ordinary opaque windows keep the direct
  painting path, and opaque client areas stay opaque.
  Composition is double-buffered: windows composite back to
  front into a back buffer (each backdrop therefore contains
  exactly the windows below in Z-order, never the window
  itself), and the finished frame is copied to the presented
  frame in one step. Surfaces blend only
  inside their window rectangle with rounded Aero corners, the
  shadow stays outside the window, and alpha blending rounds
  instead of truncating, so layers do not darken or leave
  ghost fringes after a move or resize. The desktop composites
  the submitted frame with its alpha intact (transparent areas
  show the wallpaper, not a black rectangle) and scales it
  bilinearly in premultiplied space.
  Glass colours are measured from a Windows 7 Calculator
  reference: a near-white pale blue-grey caption, a greyer
  side-frame band with a light outer edge, pale desaturated
  caption buttons and a close button that is pale at the top
  and saturated red through its lower half. Rounded corners
  are anti-aliased with 4x supersampled coverage. Blend and
  blur skip pixels under an opaque client area above them
  (occlusion clipping; glass frame strips are never treated
  as opaque cover, so backdrop blur still samples the real
  windows below). Composition cost is measured: the runtime
  logs average/maximum composite milliseconds, live surface
  count and blended/occluded pixel counts every 60 frames,
  and `make test-host-compositor` benchmarks the kernel-side
  model of the same scene on the host.
  Composition is CPU software rendering; no GPU is
  initialised, and the desktop does not yet do partial
  presents, so dirty regions are tracked but the whole frame
  is presented. The kernel-side foundation for the same
  model (premultiplied surfaces, Source Over, blur, shadow,
  backend selection) is described in `docs/compositor.md`.
  Dynamic composition is verified on the QEMU screen by
  `layered_glass_test`, which walks one phase per timer tick:
  backdrop-only move and recolour, glass-only move/resize,
  minimise (with layered alpha change and a per-pixel-alpha
  popup move), then restore with both glass windows
  overlapping again. The blurred backdrop follows each step
  because every composite re-acquires it from the windows
  below in Z-order; nothing is cached between frames.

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
- Program files are limited to 48 MiB, images to 64 MiB, and the
  Win32 heap to 64 MiB. Those three regions plus the terminal and
  window frame fill the 256 MiB user window
  (`0x40000000`–`0x50000000`); the heap is a bump allocator, so
  64 MiB is also the total allocation budget for one program run.
  The older 8 MiB file / 32 MiB image / 16 MiB heap split was too
  small for a GPUI-class application.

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
| `dxgi_d3d11_test.c` | DXGI enumeration, D3D11 software device, composition swap chain, clear + CPU triangle read-back, `Present`, DirectComposition commit, hatch/arc/palette/origin GDI checks |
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
  win32_dx.h                    DXGI/D3D11/DirectComposition device
  win32_kernel.h                kernel32: process, memory, files
  win32_misc.h                  menus, dialogs, wsprintf, CRT subset
  win32_sample.h                embedded sample .exe (Base64)
```

The kernel side is small: a `mprotect` syscall (page permissions,
W^X preserved) and a raw-chrome display mode that lets the client
frame carry its own window decoration instead of the desktop's.
