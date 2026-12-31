# Win32 test programs

Thirty-nine small Win32 programs that exercise the SagamiOS Win32
runtime one feature at a time. Each is a real PE32+ `.exe` built
the same way as `../sample.c` (clang + lld-link, no Windows SDK),
and most also run on Windows (the DXGI/D3D11 test is the
SagamiOS-specific exception noted below).

```sh
./build-tests.sh            # .exe files go to ${TMPDIR:-/tmp}/sagami-win32-tests
./build-tests.sh /tmp/out   # or pick the output directory
```

In the SagamiOS Terminal, run one with `win32 /tmp/<name>.exe`
(copy the file into the filesystem first), or just `win32` for
the bundled sample.

Every test shows its result on screen (`PASS` / `Pending` /
`FAIL`) and reports it again as the process exit code when the
window closes:

- `0` — PASS
- `1` — setup failure (class registration or window creation)
- `2` — window closed before the test passed

| File | Test | Pass condition |
| --- | --- | --- |
| `hello.c` | Hello Win32 | Window created and first `WM_PAINT` drawn |
| `gdi_drawing.c` | GDI Drawing | Rectangle/Ellipse/RoundRect/Polygon/pen lines/FillRect/SetPixel all return success |
| `button.c` | Button | "Count" button clicked 3 times (`WM_COMMAND`) |
| `messagebox.c` | MessageBox | MB_OK, MB_YESNO and MB_OKCANCEL each answered with a valid id |
| `menu.c` | Menu | Menu bar built/attached; About and Toggle commands handled (see below) |
| `timer.c` | Timer | 10 `WM_TIMER` ticks at 250 ms, then `KillTimer` succeeds |
| `child_window.c` | Child Window | Both custom-class child windows clicked |
| `keyboard.c` | Keyboard Input | 3+ characters typed (`WM_CHAR`) and an arrow key (`WM_KEYDOWN`) |
| `menu_basic.c` | Menu Basic | Bar read back OK (`GetMenuItemCount`/`GetSubMenu`/`GetMenuStringA`, `LoadMenuA/W` fail cleanly); File > New and Help > About chosen |
| `menu_nested.c` | Menu Nested | Three popup levels read back OK; a Deep item and a Zoom item chosen |
| `menu_checked.c` | Menu Checked | Toolbar, Status Bar and Word Wrap each toggled once, states verified |
| `menu_disabled.c` | Menu Disabled | Cut enables Copy, Copy enables Paste, Paste chosen, Select All grays Delete |
| `menu_keyboard.c` | Menu Keyboard | One menu command chosen with Alt/F10 + arrows + Enter (or a mnemonic) |
| `menu_context.c` | Menu Context | Item chosen from the right-click (`WM_CONTEXTMENU`) menu and from a `TPM_RETURNCMD` menu |
| `menu_dynamic.c` | Menu Dynamic | Add / Rename / Remove buttons edit the menu, each step read back and verified |
| `menu_icon.c` | Menu Icons | `hbmpItem` bitmaps read back OK; Red square and check-mark item chosen |
| `menu_radio.c` | Menu Radio | Large, then Small, then Dark chosen; radio groups stay exclusive |
| `menu_unicode.c` | Menu Unicode | Bar built with the W APIs and read back OK; File > New and Help > About chosen |
| `menu2_message.c` | Menu Messages | ENTER/INIT/INITPOPUP/SELECT/UNINIT/EXIT/COMMAND order and parameters verified for bar, context popup and WM_MENUCHAR (Y ignored, Z executes); WM_CANCELMODE from EnableWindow |
| `menu2_trackpopup.c` | TrackPopupMenu Flags | RETURNCMD id vs WM_COMMAND distinguished, NONOTIFY sends no notifications, Esc returns 0; alignment/animation/RTL/work-area/recurse flags accepted and popup usable |
| `menu2_focus.c` | Menu Focus | Focus child A/B via clicks (SETFOCUS/KILLFOCUS wParam checked); focus restored to the same child after bar menu, context popup and Esc cancel |
| `menu2_ownerdraw.c` | Owner Draw | WM_MEASUREITEM/WM_DRAWITEM parameters checked, items painted by the program; both owner items measured, drawn and chosen (no messages = FAIL, not PASS) |
| `menu2_dynamic.c` | Menu Dynamic 2 | Runtime submenu add, separator round-trip, state/data/default set+clear, whole-bar swap, popup emptied and rebuilt; rebuilt item chosen |
| `menu2_unicode.c` | Menu Unicode 2 | Japanese labels via W APIs read back exactly; MENUITEMINFOW cch sizing, exact/too-small buffers truncate with NUL; New and About chosen |
| `menu2_radio.c` | Menu Radio 2 | Three radio groups stay exclusive across popups; disabled-item radio select and CheckMenuItem non-exclusivity probed; Large, Dark, High chosen |
| `menu2_bitmap.c` | Menu Bitmaps | MF_BITMAP item, hbmpItem swap, check-mark bitmaps read back; exact pixel colors verified with GetPixel/BitBlt/GetObjectA; bitmap-only and swapped items chosen |
| `menu2_accelerator.c` | Menu Accelerators | CreateAcceleratorTableA + TranslateAcceleratorA loop; Ctrl+N/F2/Alt+R arrive as WM_COMMAND HIWORD=1, menu choice as HIWORD=0 |
| `menu2_resource.c` | Menu Resources | LoadMenuA/W, LoadAcceleratorsA, LoadStringA, LoadBitmapA, LoadIconA (name and id, NULL and module instance) all fail with NULL + last-error; hand-built menu still works |
| `shell_test.c` | Shell / COM | CoInitializeEx apartment rules, CoCreateInstance (registered + unregistered), IShellFolder vtable, known folders, PIDL round-trip, SHGetFileInfoW, registry, path helpers, honest ShellExecuteExW failure |
| `explorer_api_test.c` | Explorer API | Module handles, system info, heap, interlocked/SRW/InitOnce/FLS, wide file APIs, file mapping, window enumeration, scroll info, DIB sections, clip regions, ImageList |
| `gui_gdi_com_test.c` | GUI + GDI + COM | CoInitializeEx -> CoCreateInstance(IShellFolder) -> SHGetKnownFolderPath -> window/menu/BUTTON -> WM_TIMER -> BM_CLICK (WM_COMMAND) -> WM_PAINT GDI shapes with GetPixel read-back; every stage must pass |
| `dxgi_d3d11_test.c` | DXGI / D3D11 / DComp + GDI | Factory/adapter/output enumeration, software D3D11 device, composition swap chain, clear + CPU triangle read back through a staging texture, Present, DirectComposition commit, hatch/arc/palette/org GDI checks; structured-buffer support and DirectWrite must honestly report unsupported |

Notes:

- **Menu**: the runtime draws a real menu bar, so `menu.c` can be
  driven from the bar itself; its buttons remain as an alternative
  that posts the same `WM_COMMAND` messages a menu click sends.
  The `menu_*.c` tests go further: each one verifies the menu by
  reading it back through the API (counts, ids, text, state) and
  shows `FAIL` if a self-check fails, before asking for the
  clicks or keys listed on screen.
- **Menu keyboard**: `menu_keyboard.c` has no buttons on purpose;
  it only passes when a command arrives from keyboard menu
  navigation. `WM_INITMENU` / `WM_INITMENUPOPUP` / `WM_MENUSELECT`
  counts are shown for diagnosis but are not part of PASS.
- **Menu context**: right-click (or Shift+F10) for the
  `WM_CONTEXTMENU` menu; the button covers `TPM_RETURNCMD`.
- **Menu dynamic**: the EndMenu button only reports its return
  value, since no menu is open when it is clicked.
- **Menu test 2 series** (`menu2_*.c`): a second, deeper round
  of menu tests. They follow the same rules (API read-back
  self-checks, on-screen PASS/Pending/FAIL, exit codes), and
  unsupported behavior is reported as FAIL or left Pending,
  never counted as PASS. A few checks are visual by nature and
  say so in the source: TrackPopupMenu alignment/animation/RTL
  placement and whether menu bitmaps are painted in the popup
  (their handles and pixel colors are verified by API). The
  focus value sampled while a menu is open is shown for
  diagnosis only; PASS checks focus after the menu closes.
- **Keyboard**: on SagamiOS, Escape closes the window (like a
  dialog), so Escape is not part of the test.
- `test_ext.h` declares the Win32 constants/prototypes the tests
  need beyond `../win32.h`, plus the shared window/loop helpers.
  `menu_test.h` holds the helpers shared by the `menu_*.c` tests
  (status line, self-check bookkeeping, menu queries).

- **DXGI/D3D11**: this test verifies the SagamiOS software DX
  device. Its shader blobs are only magic-validated by this
  runtime (there is no DXBC execution), so it is not a portable
  Windows shader test; the pixel read-back checks the CPU
  vertex-buffer rasteriser and swap-chain presentation instead.
