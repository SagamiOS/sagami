# Python on SagamiOS

The terminal has a built-in `python` command (alias `python3`) backed
by a small, original Python 3 subset interpreter written for SagamiOS
in this directory. It is **not** CPython and **not** MicroPython: no
third-party code is used, so there is nothing extra to fetch and the
interpreter is covered by the repository license. The trade-off is a
deliberately limited language surface, documented honestly below.

MicroPython was considered first, but porting it needs a libc shim
(malloc/printf/setjmp), its qstr code generation step, and roughly a
hundred translation units wired into the single-ELF userland build;
CPython plus Tcl/Tk would additionally need a full libc, dynamic
loading and a POSIX filesystem layer. That is a much larger change
than the shell-integrated interpreter here, so instead the subset
below keeps growing toward CPython/tkinter compatibility (classes,
inheritance, `super()`, Toplevel/Menu/Scrollbar/PhotoImage) with
zero build-time dependencies and no third-party code (CPython is
PSF-licensed and Tcl/Tk is BSD-style, so licensing is not the
blocker; size and platform assumptions are).

## Usage

```text
python                  interactive REPL (>>> prompt, exit() to leave)
python script.py        run a script file
python /tmp/foo.py a b  script arguments land in sys.argv[1:]
python -c "print(1+1)"  run a one-liner
python --demo           run the built-in demo script
python --gui-demo       run the built-in tkinter GUI demo
python --pyqt-demo      run the built-in PyQt GUI demo
python --apps           list the bundled tkinter apps
python --app NAME       run a bundled app (see below)
python --version
```

In the REPL, blocks work as usual: a line ending with `:` opens a
`...` continuation prompt and a blank line runs the block. Expression
statements echo their value. Ctrl-C interrupts a running script or
abandons the current line; Ctrl-D on an empty line leaves the REPL.

Scripts live on the writable ramfs. Create one from the shell:

```text
echo print('hello from a script') > /tmp/hello.py
echo total = sum(range(101)) >> /tmp/hello.py
echo for i in range(3): print(i, i * i) >> /tmp/hello.py
echo print('total', total) >> /tmp/hello.py
python /tmp/hello.py
```

Note that `echo` redirection writes its arguments literally and the
shell strips leading spaces, so indented block bodies cannot be
created line-by-line this way; use one-line suites as above, write
the file from Python itself (`open('/tmp/x.py', 'w')`), or use the
REPL. See `examples/hello.py` for a fuller sample script.

## Supported

- Literals: int (decimal/hex/octal/binary, `_` separators), float,
  str (single/double/triple quotes, escapes, raw and f-strings with
  format specs like `{x:.2f}`, `{n:04x}`, `{s:>8}`), bool, None,
  list, tuple, dict, set.
- Operators: `+ - * / // % **`, shifts, bitwise, comparisons
  (including chaining, `in`, `is`), `and`/`or`/`not`, conditional
  expressions, walrus `:=`, augmented assignment, tuple unpacking
  (including `*rest`), indexing and slicing with steps.
- Statements: `if/elif/else`, `while`/`for` with `else`, `break`,
  `continue`, `def` (defaults, `*args`, `**kwargs`, decorators,
  recursion, closures, `global`/`nonlocal`, annotations parsed and
  ignored), `lambda`, `return`, `try/except/else/finally`, `with`
  (closes files), `class` (single/multiple inheritance with C3 MRO,
  `super()`, `__init__`/`__new__`, `@staticmethod`/`@classmethod`/
  `@property`, special methods such as `__str__`/`__len__`/`__eq__`/
  `__getitem__`/`__iter__`/`__call__`), `import` / `from ... import ...`, `del`, `assert`,
  `raise`, `pass`, semicolons, comments.
- Comprehensions: list, set, dict, and generator expressions passed
  to a call (evaluated eagerly as lists), with `if` filters.
- Built-ins: `print` (sep/end), `input`, `len`, `range`, `enumerate`,
  `zip`, `map`, `filter`, `sorted`/`list.sort` (key/reverse),
  `reversed`, `sum`, `min`, `max`, `abs`, `round`, `pow`, `divmod`,
  `int`, `float`, `str`, `bool`, `list`, `tuple`, `set`, `dict`,
  `type`, `isinstance`, `repr`, `chr`, `ord`, `hex`, `oct`, `bin`,
  `id`, `hash`, `callable`, `hasattr`, `getattr`, `open`, `exit`,
  `quit`, `help`, `dir`, `globals`, `locals`, `eval`, `exec`,
  `format`, `any`, `all`, `__import__`.
- Methods: the common `str` methods (upper/lower/title/strip/split/
  join/replace/startswith/endswith/find/index/count/format/zfill/
  center/ljust/rjust/isdigit/.../partition/removeprefix/...),
  `list`/`tuple` methods, `dict` methods (get/keys/values/items/pop/
  setdefault/update/copy/clear), `set` methods, and file
  `read/readline/readlines/write/close`.
- Modules: `math` (sqrt/floor/ceil/sin/cos/tan/asin/acos/atan/atan2/
  exp/log/log2/log10/pow/hypot/radians/degrees/gcd/factorial/isqrt/
  trunc/isfinite/isinf/isnan/fmod/copysign/prod, pi/e/tau/inf/nan),
  `sys` (argv/version/platform/maxsize/exit/stdout.write), `os`
  (getcwd/listdir/remove/unlink/mkdir/rename/name/sep, `os.path`
  join/basename/dirname/exists/isfile/isdir/splitext), `time`
  (time/monotonic/sleep, plus `localtime`/`gmtime`/`strftime` from
  the RTC; `tm_wday`/`tm_yday` are not tracked), `random`
  (seed/random/randint/randrange/choice/shuffle/uniform), `string`
  constants, `tkinter`, and `PyQt5`/`PyQt6` (see below).
- Standard library shim (`stdlib_shim.py`, original code, loaded
  lazily): `json`, `re` (backtracking engine: classes, groups,
  alternation, lookahead, backreferences), `collections`
  (Counter/defaultdict/OrderedDict/deque/namedtuple/ChainMap),
  `itertools`, `functools` (partial/reduce/lru_cache/...),
  `datetime` (date/time/datetime/timedelta, isoformat, strftime/
  strptime), `pathlib`, `csv`, `urllib.parse` (+ `urllib.request`
  for `data:` URLs only; http raises OSError, there is no network
  stack in the interpreter), `textwrap`, `statistics`, `heapq`,
  `bisect`, `base64`/`binascii`, `hashlib` (md5/sha1/sha256 in pure
  Python), `copy`, `operator`, `io` (StringIO/BytesIO), and simple
  `enum`/`dataclasses`/`typing`. Limits, honestly: there is no
  bytes type, so base64/hashlib/BytesIO use str (one char per
  byte; hexdigest is exact); sha384/sha512, re lookbehind,
  recursive `**` glob and `stat` raise NotImplementedError;
  `enum` class syntax gives raw values (no metaclass), dataclass
  fields need defaults, and collections types are not dict/list
  subclasses.
- Other GUI libraries (`gui_shim.py`, on the tkinter layer):
  `pygame` (display/event/draw/font/time/key/mouse, Surface
  fill/blit; no image loading, mixer, sprite or pixel access),
  `customtkinter` (CTk/CTkLabel/CTkButton/CTkEntry/CTkCheckBox/
  CTkFrame, appearance mode; flat rendering, no rounded corners),
  `wx` (App/Frame/Panel/Button/StaticText/TextCtrl/BoxSizer/Bind;
  no menus, DC drawing or GridSizer), `PySimpleGUI` (Window/Text/
  Button/Input/Checkbox/read/popup), `dearpygui` (context/viewport/
  window/add_text/add_button/add_input_text/add_checkbox/
  add_slider_int, get/set_value; no docking or plots), and
  `kivy` (App/build/run, BoxLayout/Label/Button/TextInput, Clock;
  no canvas graphics or kv language). Unknown names raise
  AttributeError instead of silently succeeding.
- Errors look like Python: `NameError`, `TypeError`, `IndexError`,
  `KeyError`, `ZeroDivisionError`, `ValueError`, `AttributeError`,
  `SyntaxError` with file and line, and they can be caught with
  `try/except`. The exception value bound by `except ... as e` is a
  string like `"ZeroDivisionError: float division by zero"`.

## GUI programs (tkinter)

`import tkinter` works: GUI programs open in the desktop client
window (the same window DOOM uses, so the two cannot run at the
same time) and are driven by real pointer and keyboard input.
Try `python --gui-demo`, or see `examples/gui_counter.py`. Ctrl-Q
quits a GUI program, and closing the window returns to the shell
prompt.

Supported, close enough that ordinary small tkinter programs run
as written:

- Widgets: `Tk`, `Toplevel` (multiple, drawn as child windows in
  the client frame, with title/geometry/destroy/withdraw/deiconify/
  transient/grab), `Frame`, `LabelFrame`, `Label`, `Button`,
  `Entry`, `Text`, `Checkbutton`, `Radiobutton`, `Scale`,
  `Listbox`, `Scrollbar` (with `xview`/`yview` and
  `xscrollcommand`/`yscrollcommand` wiring), `Menu`
  (`config(menu=...)`, `add_command`/`add_separator`/`add_cascade`,
  context menus via `post`), `PhotoImage`/`BitmapImage`
  (PPM/PGM/PBM and XBM, `data=`/`file=`, `subsample`/`zoom`),
  `Canvas` (`create_line/rectangle/oval/polygon/text/image`,
  `coords`, `move`, `itemconfig`, `delete`, `bbox`).
  Subclassing works as in CPython: `class App(tk.Tk)` with
  `super().__init__()`, bound methods as `command=`, and passing
  `self` as a parent widget. `tkinter.ttk` opens too, but its
  widgets are the plain ones above, not themed ttk widgets.
- Geometry: `pack`, `grid`, `place` with the usual options
  (`side/fill/expand/padx/pady/anchor`, `row/column/rowspan/
  columnspan/sticky`, `grid_columnconfigure`/`grid_rowconfigure`
  weights, `x/y/relx/rely/width/height/anchor`).
- Variables: `StringVar`, `IntVar`, `DoubleVar`, `BooleanVar`
  with `get`/`set`/`trace_add`, `textvariable`/`variable`
  binding, `config`/`configure`/`cget`, and `widget["text"]`
  style option access.
- Events: `command=` callbacks, `bind`/`bind_all` for
  `<Button-1>`, `<Button-3>`, `<ButtonRelease-1>`, `<B1-Motion>`,
  `<Motion>`, `<Enter>`, `<Leave>`, key sequences such as
  `<Return>`, `<KeyPress>`, and `<<ListboxSelect>>`.
- `after` timers with real `after_cancel`/`after_idle`, `update`/`update_idletasks`, `mainloop`,
  `title`, `geometry`, `destroy`, `quit`, `focus_set`,
  `winfo_width/height/reqwidth/reqheight/exists/children`.
- `tkinter.messagebox`: `showinfo`, `showerror`, `showwarning`,
  `askyesno`, `askokcancel` as modal dialogs in the window.
- Colors as `#rgb`, `#rrggbb`, or basic color names. Entry
  editing (cursor keys, Backspace, `show=` masking) works.

Not supported, honestly:

- This is a tkinter-compatible API, not Tcl/Tk itself: there is
  no Tcl interpreter, and `Toplevel` windows are drawn inside the
  single desktop client frame (clamped to it), not as separate
  OS windows. DOOM and a Python GUI share that frame and cannot
  run at the same time.
- `PhotoImage` reads PPM/PGM/PBM only (no PNG/GIF/JPEG), up to
  131072 pixels. `Canvas.create_arc` draws a full ellipse.
  Menu tearoff rows are not drawn and accelerators are display-only.
- Text is printable ASCII in a fixed bitmap font. The `font`
  option is accepted and stored but does not change rendering,
  and many fine widget options are likewise accepted without
  visual effect.

## GUI programs (PyQt5 / PyQt6)

`from PyQt6.QtWidgets import QApplication, QMainWindow, ...` and
the PyQt5 spellings both work, including
`from PyQt5.QtWidgets import *`, `import PyQt6.QtWidgets`, scoped
PyQt6 enums (`Qt.AlignmentFlag.AlignCenter`) and unscoped PyQt5
enums (`Qt.AlignCenter`), and `app.exec()` / `app.exec_()`.
Try `python --pyqt-demo`, or see `examples/pyqt_counter.py`; the
same file runs on real PyQt6. Ctrl-Q quits, as with tkinter.

This is a PyQt-compatible API layer written in Python
(`pyqt_core.py`, `pyqt_widgets.py`, `pyqt_dialogs.py`, embedded by
`tools/regen_pyqt_source.py` and executed lazily on first import)
on top of the tkinter layer above. It is **not** Qt and not PyQt:
there is no Qt library, no moc/sip, and no third-party code.

Supported, close enough that ordinary small PyQt programs run as
written:

- Core: `QApplication`/`QGuiApplication`/`QCoreApplication`
  (`exec`/`exec_`, `quit`, `processEvents`, `instance`),
  `QObject`, `pyqtSignal`/`pyqtSlot` with `connect`/`disconnect`/
  `emit` (slots may take fewer arguments than the signal emits, so
  `clicked` connects to a no-argument slot), `QTimer`
  (`start`/`stop`/`singleShot`, `timeout`), `QSettings` (ini file
  under `/tmp`), `QEventLoop`, `QSize`/`QPoint`/`QRect`, `QDate`/
  `QTime`/`QDateTime`, `QUrl`, `Qt` enums (both spellings).
- Widgets: `QMainWindow` (central widget, `menuBar`, `statusBar`,
  `addToolBar`, `addDockWidget`), `QWidget`, `QDialog`
  (`exec`/`accept`/`reject`), `QLabel`, `QPushButton`,
  `QToolButton`, `QCheckBox`, `QRadioButton`, `QButtonGroup`,
  `QLineEdit` (echo modes, placeholder, `returnPressed`,
  `textChanged`), `QTextEdit`/`QPlainTextEdit`, `QListWidget`,
  `QComboBox`, `QSpinBox`/`QDoubleSpinBox`, `QSlider`/`QDial`/
  `QScrollBar`, `QProgressBar`, `QGroupBox`, `QTabWidget`,
  `QStackedWidget`, `QSplitter`, `QScrollArea`, `QTableWidget`,
  `QTreeWidget`, `QCalendarWidget`, `QLCDNumber`, `QDateEdit`,
  `QTimeEdit`, `QFrame`, with the usual `setText`/`text`,
  `setEnabled`, `show`/`hide`/`close`, `resize`/`move`/
  `setGeometry`, `setWindowTitle`, `setStyleSheet` (see below), `setToolTip`, and subclassing with
  `mousePressEvent`/`keyPressEvent`/`paintEvent`/`closeEvent`
  overrides. `QPushButton`/`QToolButton` draw the Fusion-style
  button face (measured from real PyQt6: light gradient, hover,
  sunken pressed/checked via `setDown`/`setChecked`, blue
  `setDefault` border, disabled greying, dotted focus rectangle,
  flat tool buttons); dragging the pointer off a pressed button
  pops it back up and releasing outside cancels, as in Qt.
  tkinter `Button` uses the same bevel in the dark theme, with
  the classic 1px label shift when sunk. Widget size hints match
  the measured real PyQt6/Fusion values (QPushButton 80x25 minimum,
  QLabel 17 high, QLineEdit/QComboBox/QProgressBar 25, QCheckBox
  22), and box-layout stretch grows only along the layout direction
  for fixed-height widgets, so a row of buttons stays 25px tall.
- Layouts: `QVBoxLayout`, `QHBoxLayout`, `QBoxLayout`,
  `QGridLayout` (row/column spans and stretch), `QFormLayout`
  (`addRow`), nested `addLayout`, `addStretch`/`addSpacing`,
  contents margins and spacing. Widgets are reparented into the
  layout as in Qt, so creating them without a parent and adding
  them to a layout works.
- Menus and actions: `QAction` (`triggered`, checkable,
  Ctrl+letter shortcuts), `QMenu`/`QMenuBar` (`addMenu`,
  `addAction`, `addSeparator`, context-menu `exec`), `QToolBar`,
  `QStatusBar.showMessage`, `QDockWidget`.
- Dialogs: `QMessageBox` (`information`/`warning`/`critical`/
  `question`/`about`, `StandardButton` values), `QFileDialog`
  (`getOpenFileName`/`getSaveFileName`/`getExistingDirectory`
  returning the usual tuples), `QInputDialog`
  (`getText`/`getInt`/`getDouble`/`getItem`), `QColorDialog`,
  `QFontDialog`, `QProgressDialog`, `QDialogButtonBox`.
- Stylesheets: `setStyleSheet` on a widget, a parent, or the
  `QApplication` (applies to existing and later widgets). Selectors:
  bare properties, `ClassName` (including subclasses), `.ClassName`
  (exact), `*`, `#objectName`, compounds, comma lists, descendant
  and child combinators, and pseudo-states `:hover`, `:pressed`,
  `:disabled`, `:checked` (plus `:enabled`/`:unchecked`/`:focus`/
  `:default`/`:flat`/`:read-only` and negation). Cascade by
  specificity. Reflected in drawing: `color`, `background(-color)`
  (rgb()/rgba()/#hex/named; gradients approximate to the first
  stop), `border` (1px frame on QFrame), `padding` (frame size),
  `min/max-width/height`, `text-align`. Kept but not drawn on
  SagamiOS (fixed bitmap font / renderer limits): `border-radius`,
  border width/color, `margin`, `font-*`, `selection-*` colors,
  and unknown properties. Sub-controls (`::indicator`), attribute
  selectors and `:not(...)` are parsed and ignored.
- Gui: `QColor`, `QFont`, `QIcon`, `QPixmap` (size only),
  `QBrush`, `QPen`, `QPalette`, `QCursor`, `QKeySequence`,
  `QPainter` (`drawLine`/`drawRect`/`fillRect`/`drawEllipse`/
  `drawText`/`drawPoint` on a canvas-backed widget), validators.

Not supported, honestly:

- This is not complete PyQt: no `QtNetwork`, `QtSql`,
  `QtMultimedia`, `QtWebEngine`, `QGraphicsView` scene graph,
  model/view (`QAbstractItemModel`), `QUiLoader`/`.ui` files,
  `QResource`, translations (`tr()` is not provided), or
  `QObject` meta-object introspection. Unknown names raise
  `AttributeError` instead of silently succeeding.
- One client frame, as with tkinter: the first top-level window
  uses it, `QDialog` opens as a child window inside it, and DOOM
  cannot run at the same time. Multiple independent top-level
  `QWidget` windows are not separate OS windows.
- `QThread.start()` runs `run()` synchronously (no real threads);
  `QPixmap` does not load image files; stylesheets only apply
  `color`/`background-color`; fonts are the fixed bitmap font;
  text is printable ASCII. `QFileDialog` filters are accepted but
  not applied to the listing.

## Bundled apps

Six practical programs in `apps/` are embedded into the shell at
build time (`tools/appgen.cpp` turns the `.py` files into a header;
the `.py` files are the single source of truth):

```text
python --apps           list them
python --app notepad    Notepad: open/save/find/word count
python --app calculator Calculator: keypad, history in /tmp
python --app todo       Todo: tasks persisted in /tmp/todo.txt
python --app clock      Clock: analog/digital RTC clock, stopwatch, timer
python --app files      PyFiles: browse/preview/create/rename/delete
python --app pyqt       PyQt demo (same as python --pyqt-demo)
```

The shell shortcuts `notepad`, `calc`, `todo`, `clock`, and
`pyfiles` do the same. Desktop icons above the taskbar and the
right-click menu also launch them: the desktop queues a launch
request that the shell runs at its next prompt (no keystrokes are
injected into a running program), and while a client window is
already open the icon brings that window forward instead, since
DOOM and Python GUI programs share one client frame.

Honest limits: there is no file dialog, so Notepad/PyFiles use a
path/name entry; writes only succeed under `/tmp` (ramfs, cleared
on reboot) and failures are shown, not hidden; text is ASCII only;
the stopwatch/timer tick once a second.

## Not supported (yet)

- Generators (`yield`), `async`/`await`, `match`, metaclasses
  (the `metaclass=` keyword is parsed and ignored), `__slots__`
  (ignored), dataclasses/Enum. Python-defined descriptors
  (`__get__`) and `@property` do work.
  `str`/`int`/`list` subclasses pass `isinstance` but do not carry
  the built-in storage, so they do not behave as strings/lists.
- The wider standard library: only the modules listed above exist;
  anything else raises `ModuleNotFoundError`. No `json`, `re`, `os`
  process control, sockets, or threads from Python.
- Arbitrary-precision integers: ints are signed 64-bit and wrap on
  overflow. Floats are IEEE doubles; `repr` matches CPython for
  typical values.
- Nested comprehension clauses (`for x in a for y in x`), star
  imports, multiple `except` handlers (the first matching handler
  runs; `except (A, B)` matches only `A`), exception objects,
  tracebacks beyond file/line, `iter()`/`next()` protocol objects.
- Mutable default arguments are re-evaluated on each call (no shared
  list surprise, but also not CPython semantics). Reading a local
  before assignment falls back to outer scopes instead of raising
  `UnboundLocalError`.
- Unicode: strings are byte strings; `chr()` is ASCII-only and
  string methods treat bytes as characters.
- Memory: a session allocates from a fixed 24 MiB arena with no
  garbage collection. It resets when the `python` command exits;
  programs that allocate without bound end with `MemoryError`
  instead of taking the shell down. Script files are read up to
  32 KiB. The interpreter runs on its own 512 KiB stack (the user
  stack is only a few pages); function recursion is capped at
  depth 100 with `RecursionError`.

## Layout

```text
sagami_python.h   public entry points (session, run, REPL)
py_value.h        values, arena, formatting, equality
py_lexer.h        tokenizer with INDENT/DEDENT generation
py_parser.h       recursive-descent parser / AST
py_eval.h         evaluator, operators, statements
py_builtins.h     built-in table, attribute access, modules
py_methods.h      str/list/dict/set/file methods
py_call.h         built-in function dispatch
py_class.h        classes, inheritance, super(), special methods
py_tkinter.h      tkinter widgets, options, layout
py_tk_image.h     PhotoImage/BitmapImage (PPM/PGM/PBM/XBM)
py_tk_render.h    tkinter drawing into the client frame
py_tk_api.h       tkinter constructors and widget methods
py_tk_events.h    tkinter pointer/key events, timers, dialogs
py_pyqt.h         PyQt5/PyQt6 module wiring (lazy shim load)
pyqt_core.py      PyQt shim: signals, enums, QObject, QApplication
pyqt_widgets.py   PyQt shim: widgets and layouts
pyqt_dialogs.py   PyQt shim: main window, menus, dialogs, painter
py_pyqt_source.h  generated embedding of the three pyqt_*.py files
apps/             bundled apps (embedded at build time)
examples/         sample scripts
tests/            host-side test (run-host-test.sh)
```

The interpreter is header-only and included by exactly one
translation unit: the terminal shell
(`userland/apps/terminal/python_command.h` bridges it to stdin,
stdout, and the ramfs), or the host test.

## Tests

```sh
userland/python/tests/run-host-test.sh
```

builds the interpreter with the host compiler and runs script cases
whose expected output matches CPython, including error cases, the
REPL echo behaviour, and tkinter cases driven by a fake GUI window
with scripted pointer/key events.
