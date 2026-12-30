# Win32 test programs

Eighteen small Win32 programs that exercise the SagamiOS Win32
runtime one feature at a time. Each is a real PE32+ `.exe` built
the same way as `../sample.c` (clang + lld-link, no Windows SDK),
and each also runs on Windows.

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
- **Keyboard**: on SagamiOS, Escape closes the window (like a
  dialog), so Escape is not part of the test.
- `test_ext.h` declares the Win32 constants/prototypes the tests
  need beyond `../win32.h`, plus the shared window/loop helpers.
  `menu_test.h` holds the helpers shared by the `menu_*.c` tests
  (status line, self-check bookkeeping, menu queries).
