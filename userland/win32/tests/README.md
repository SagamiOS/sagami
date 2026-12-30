# Win32 test programs

Eight small Win32 programs that exercise the SagamiOS Win32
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

Notes:

- **Menu**: the runtime records menus (`CreateMenu`/`AppendMenuA`/
  `SetMenu` succeed) but does not draw a menu bar yet, so the test
  also provides buttons that post the same `WM_COMMAND` messages a
  menu click would send. The handler under test is identical.
- **Keyboard**: on SagamiOS, Escape closes the window (like a
  dialog), so Escape is not part of the test.
- `test_ext.h` declares the Win32 constants/prototypes the tests
  need beyond `../win32.h`, plus the shared window/loop helpers.
