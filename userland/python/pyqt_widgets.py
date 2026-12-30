# PyQt-compatible widgets and layouts (see pyqt_core.py header).
# Concatenated after pyqt_core.py into one module namespace.


def _align_anchor(alignment):
    value = int(alignment) if alignment is not None else 0
    if value & 0x0001:
        horizontal = "w"
    elif value & 0x0002:
        horizontal = "e"
    else:
        horizontal = ""
    if value & 0x0020:
        vertical = "n"
    elif value & 0x0040:
        vertical = "s"
    else:
        vertical = ""
    anchor = vertical + horizontal
    return anchor if anchor else "center"


def _stylesheet_colors(sheet):
    colors = {}
    for part in str(sheet).split(";"):
        if ":" not in part:
            continue
        key, value = part.split(":", 1)
        key = key.strip().lower()
        value = value.strip().split("}")[0].strip()
        if key in ("color", "background-color", "background"):
            colors[key] = value
    return colors


class QSizePolicy(object):
    Fixed = _enum("QSizePolicy.Fixed", 0)
    Minimum = _enum("QSizePolicy.Minimum", 1)
    Maximum = _enum("QSizePolicy.Maximum", 4)
    Preferred = _enum("QSizePolicy.Preferred", 5)
    Expanding = _enum("QSizePolicy.Expanding", 7)
    MinimumExpanding = _enum("QSizePolicy.MinimumExpanding", 3)
    Ignored = _enum("QSizePolicy.Ignored", 13)

    class Policy(object):
        Fixed = _enum("QSizePolicy.Fixed", 0)
        Minimum = _enum("QSizePolicy.Minimum", 1)
        Maximum = _enum("QSizePolicy.Maximum", 4)
        Preferred = _enum("QSizePolicy.Preferred", 5)
        Expanding = _enum("QSizePolicy.Expanding", 7)
        MinimumExpanding = _enum("QSizePolicy.MinimumExpanding", 3)
        Ignored = _enum("QSizePolicy.Ignored", 13)

    def __init__(self, horizontal=None, vertical=None):
        self._h = horizontal
        self._v = vertical

    def horizontalPolicy(self):
        return self._h

    def verticalPolicy(self):
        return self._v

    def setHorizontalStretch(self, stretch):
        self._h_stretch = int(stretch)

    def setVerticalStretch(self, stretch):
        self._v_stretch = int(stretch)


class QLayout(QObject):
    def __init__(self, parent=None):
        QObject.__init__(self, parent if isinstance(parent, QObject)
                         else None)
        self._container = None
        self._items = []
        self._margins = (8, 8, 8, 8)
        self._spacing = 6
        if parent is not None and hasattr(parent, "setLayout"):
            parent.setLayout(self)

    def setContentsMargins(self, left, top=None, right=None, bottom=None):
        if top is None:
            self._margins = (int(left), int(left), int(left), int(left))
        else:
            self._margins = (int(left), int(top), int(right), int(bottom))

    def contentsMargins(self):
        return self._margins

    def setSpacing(self, spacing):
        self._spacing = int(spacing)

    def spacing(self):
        return self._spacing

    def setAlignment(self, alignment):
        self._alignment = alignment

    def _set_container(self, container):
        self._container = container
        pending = self._items
        self._items = []
        for item in pending:
            self._apply(item)

    def _apply(self, item):
        raise NotImplementedError("QLayout._apply")

    def addWidget(self, widget, *args, **kwargs):
        item = ("widget", widget, args, kwargs)
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)
        return widget

    def addLayout(self, layout, *args, **kwargs):
        item = ("layout", layout, args, kwargs)
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)
        return layout

    def addItem(self, item):
        pass

    def addStretch(self, stretch=0):
        item = ("stretch", stretch, (), {})
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)

    def addSpacing(self, size):
        item = ("spacing", int(size), (), {})
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)

    def count(self):
        return len(self._items)

    def _pack_options(self, widget, stretch):
        expand = stretch > 0 or getattr(widget, "_expanding", False)
        return expand

    def _subframe(self):
        frame = tk.Frame(self._container)
        return frame


class QBoxLayout(QLayout):
    LeftToRight = _enum("QBoxLayout.LeftToRight", 0)
    RightToLeft = _enum("QBoxLayout.RightToLeft", 1)
    TopToBottom = _enum("QBoxLayout.TopToBottom", 2)
    BottomToTop = _enum("QBoxLayout.BottomToTop", 3)

    class Direction(object):
        LeftToRight = _enum("QBoxLayout.LeftToRight", 0)
        RightToLeft = _enum("QBoxLayout.RightToLeft", 1)
        TopToBottom = _enum("QBoxLayout.TopToBottom", 2)
        BottomToTop = _enum("QBoxLayout.BottomToTop", 3)

    def __init__(self, direction=None, parent=None):
        self._direction = direction
        QLayout.__init__(self, parent)

    def _vertical(self):
        return int(self._direction) in (2, 3) \
            if self._direction is not None else True

    def _apply(self, item):
        kind, value, args, kwargs = item
        left, top, right, bottom = self._margins
        vertical = self._vertical()
        if kind == "stretch":
            spacer = tk.Frame(self._container)
            if vertical:
                spacer.pack(side="top", fill="both", expand=True)
            else:
                spacer.pack(side="left", fill="both", expand=True)
            return
        if kind == "spacing":
            spacer = tk.Frame(self._container,
                              width=1 if vertical else value,
                              height=value if vertical else 1)
            spacer.pack(side="top" if vertical else "left")
            return
        stretch = int(args[0]) if args else int(kwargs.get("stretch", 0))
        if kind == "layout":
            frame = self._subframe()
            frame.pack(side="top" if vertical else "left",
                       fill="both", expand=True,
                       padx=(left, right), pady=(top, bottom))
            value._set_container(frame)
            return
        widget = value
        expand = self._pack_options(widget, stretch)
        if vertical:
            widget._w.pack(in_=self._container, side="top", fill="both" if expand else "x",
                           expand=expand, padx=(left, right),
                           pady=(self._spacing // 2, self._spacing // 2))
        else:
            widget._w.pack(in_=self._container, side="left", fill="both" if expand else "y",
                           expand=expand, pady=(top, bottom),
                           padx=(self._spacing // 2, self._spacing // 2))
        widget._managed = True
        widget._visible = True


class QVBoxLayout(QBoxLayout):
    def __init__(self, parent=None):
        QBoxLayout.__init__(self, QBoxLayout.TopToBottom, parent)


class QHBoxLayout(QBoxLayout):
    def __init__(self, parent=None):
        QBoxLayout.__init__(self, QBoxLayout.LeftToRight, parent)


class QGridLayout(QLayout):
    def __init__(self, parent=None):
        QLayout.__init__(self, parent)
        self._row_stretch = {}
        self._col_stretch = {}

    def setRowStretch(self, row, stretch):
        self._row_stretch[int(row)] = int(stretch)
        if self._container is not None:
            self._container.grid_rowconfigure(int(row),
                                              weight=int(stretch))

    def setColumnStretch(self, column, stretch):
        self._col_stretch[int(column)] = int(stretch)
        if self._container is not None:
            self._container.grid_columnconfigure(int(column),
                                                 weight=int(stretch))

    def setHorizontalSpacing(self, spacing):
        self._spacing = int(spacing)

    def setVerticalSpacing(self, spacing):
        self._spacing = int(spacing)

    def _apply(self, item):
        kind, value, args, kwargs = item
        if kind in ("stretch", "spacing"):
            return
        row = int(args[0]) if len(args) > 0 else 0
        column = int(args[1]) if len(args) > 1 else 0
        rowspan = int(args[2]) if len(args) > 2 else 1
        colspan = int(args[3]) if len(args) > 3 else 1
        left, top, right, bottom = self._margins
        if kind == "layout":
            frame = self._subframe()
            frame.grid(row=row, column=column, rowspan=rowspan,
                       columnspan=colspan, sticky="nsew",
                       padx=(left, right), pady=(top, bottom))
            value._set_container(frame)
            return
        value._w.grid(in_=self._container, row=row, column=column, rowspan=rowspan,
                      columnspan=colspan, sticky="nsew",
                      padx=max(2, self._spacing // 2),
                      pady=max(2, self._spacing // 2))
        value._managed = True
        value._visible = True
        for col in self._col_stretch:
            self._container.grid_columnconfigure(
                col, weight=self._col_stretch[col])
        for r in self._row_stretch:
            self._container.grid_rowconfigure(
                r, weight=self._row_stretch[r])


class QFormLayout(QLayout):
    def __init__(self, parent=None):
        QLayout.__init__(self, parent)
        self._row = 0

    def addRow(self, label, field=None):
        item = ("row", (label, field), (), {})
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)

    def _apply(self, item):
        kind, value, args, kwargs = item
        if kind == "widget":
            value._w.grid(in_=self._container, row=self._row, column=0, columnspan=2,
                          sticky="nsew", padx=6, pady=3)
            value._managed = True
            value._visible = True
            self._row += 1
            return
        if kind != "row":
            return
        label, field = value
        if isinstance(label, str):
            label = QLabel(label)
            # QLabel was created parentless; its tk widget already
            # lives under the root, grid still reparents visually in
            # this layer because geometry is computed from the grid
            # master chain at render time.
        label._w.grid(in_=self._container, row=self._row, column=0, sticky="e",
                      padx=6, pady=3)
        label._managed = True
        label._visible = True
        if field is not None:
            if hasattr(field, "_w"):
                field._w.grid(in_=self._container, row=self._row, column=1, sticky="nsew",
                              padx=6, pady=3)
                field._managed = True
                field._visible = True
            elif hasattr(field, "_set_container"):
                frame = self._subframe()
                frame.grid(row=self._row, column=1, sticky="nsew",
                           padx=6, pady=3)
                field._set_container(frame)
        self._container.grid_columnconfigure(1, weight=1)
        self._row += 1


class QSpacerItem(object):
    def __init__(self, width=0, height=0, *args):
        self._w = int(width)
        self._h = int(height)


# ------------------------------------------------------------------
# QWidget base
# ------------------------------------------------------------------
class QWidget(QObject):
    customContextMenuRequested = pyqtSignal(object)

    def __init__(self, parent=None, flags=None):
        QObject.__init__(self, parent)
        self._parent_qt = parent
        self._layout = None
        self._managed = False
        self._visible = False
        self._enabled = True
        self._title = getattr(self, "_title", "")
        self._tooltip = ""
        self._stylesheet = ""
        self._font = QFont()
        self._palette = QPalette()
        self._expanding = False
        self._fixed_size = None
        self._min_size = (0, 0)
        self._max_size = (16777215, 16777215)
        self._geometry = (0, 0, 0, 0)
        self._window = None
        self._is_window = parent is None
        self._w = self._make_tk_widget(parent)
        self._bind_events()

    def _make_tk_widget(self, parent):
        return tk.Frame(_parent_tk(parent))

    def _bind_events(self):
        cls = type(self)
        try:
            if cls.mousePressEvent is not QWidget.mousePressEvent:
                self._w.bind("<Button-1>", self._on_mouse_press)
            if cls.mouseReleaseEvent is not QWidget.mouseReleaseEvent:
                self._w.bind("<ButtonRelease-1>", self._on_mouse_release)
            if cls.mouseMoveEvent is not QWidget.mouseMoveEvent:
                self._w.bind("<Motion>", self._on_mouse_move)
            if cls.keyPressEvent is not QWidget.keyPressEvent:
                self._w.bind("<KeyPress>", self._on_key_press)
        except Exception:
            pass

    def _on_mouse_press(self, event):
        self.mousePressEvent(QMouseEvent(
            getattr(event, "x", 0), getattr(event, "y", 0),
            Qt.LeftButton))

    def _on_mouse_release(self, event):
        self.mouseReleaseEvent(QMouseEvent(
            getattr(event, "x", 0), getattr(event, "y", 0),
            Qt.LeftButton))

    def _on_mouse_move(self, event):
        self.mouseMoveEvent(QMouseEvent(
            getattr(event, "x", 0), getattr(event, "y", 0),
            Qt.NoButton))

    def _on_key_press(self, event):
        text = getattr(event, "char", "") or ""
        self.keyPressEvent(QKeyEvent(ord(text[0]) if text else 0, text))

    # Event handlers subclasses may override.
    def mousePressEvent(self, event):
        pass

    def mouseReleaseEvent(self, event):
        pass

    def mouseMoveEvent(self, event):
        pass

    def keyPressEvent(self, event):
        pass

    def paintEvent(self, event):
        pass

    def resizeEvent(self, event):
        pass

    def closeEvent(self, event):
        event.accept()

    def showEvent(self, event):
        pass

    def hideEvent(self, event):
        pass

    def event(self, event):
        return False

    # Layout
    def setLayout(self, layout):
        self._layout = layout
        layout._set_container(self._w)
        return layout

    def layout(self):
        return self._layout

    # Window / visibility
    def setWindowTitle(self, title):
        self._title = str(title)
        if self._window is not None:
            self._window.title(self._title)
        elif self._is_window and _qt_root is not None:
            _qt_root.title(self._title)

    def windowTitle(self):
        return self._title

    def setWindowIcon(self, icon):
        self._icon = icon

    def show(self):
        if not self._managed:
            if self._window is not None:
                self._w.pack(fill="both", expand=True)
                self._window.deiconify()
            elif self._is_window:
                self._claim_root()
                self._w.pack(fill="both", expand=True)
            else:
                self._w.pack(fill="both", expand=True)
            self._managed = True
        elif self._window is not None:
            self._window.deiconify()
        self._visible = True
        self.showEvent(QEvent(QEvent.Show))
        self._paint_if_needed()
        if _qt_root is not None:
            try:
                _qt_root.update_idletasks()
            except Exception:
                pass

    def _claim_root(self):
        global _qt_root_claimed
        if not _qt_root_claimed:
            _qt_root_claimed = True
            if self._title:
                _qt_root.title(self._title)
            if self._geometry[2] > 0:
                _qt_root.geometry("%dx%d" % (self._geometry[2],
                                             self._geometry[3]))

    def _paint_if_needed(self):
        if type(self).paintEvent is not QWidget.paintEvent:
            width = self.width() or self._geometry[2] or 400
            height = self.height() or self._geometry[3] or 300
            self.paintEvent(QPaintEvent(QRect(0, 0, width, height)))

    def showMaximized(self):
        self.show()

    def showFullScreen(self):
        self.show()

    def showMinimized(self):
        self.hide()

    def hide(self):
        if self._window is not None:
            self._window.withdraw()
        elif self._managed:
            try:
                self._w.pack_forget()
            except Exception:
                try:
                    self._w.grid_forget()
                except Exception:
                    pass
            self._managed = False
        self._visible = False
        self.hideEvent(QEvent(QEvent.Hide))

    def setVisible(self, visible):
        if visible:
            self.show()
        else:
            self.hide()

    def isVisible(self):
        return self._visible

    def isHidden(self):
        return not self._visible

    def close(self):
        event = QCloseEvent()
        if type(self).closeEvent is not QWidget.closeEvent:
            self.closeEvent(event)
            if not event.isAccepted():
                return False
        if self._window is not None:
            self._window.destroy()
            self._window = None
        elif self._is_window and _qt_root is not None:
            _qt_root.destroy()
        else:
            self.hide()
        self._visible = False
        return True

    def raise_(self):
        try:
            self._w.lift()
        except Exception:
            pass

    def lower(self):
        try:
            self._w.lower()
        except Exception:
            pass

    def activateWindow(self):
        self.raise_()

    def isWindow(self):
        return self._is_window

    def window(self):
        return self

    def parentWidget(self):
        return self._parent_qt

    # Geometry
    def resize(self, width, height=None):
        if isinstance(width, QSize):
            height = width.height()
            width = width.width()
        x, y, _w, _h = self._geometry
        self._geometry = (x, y, int(width), int(height))
        if self._is_window and _qt_root is not None \
                and self._window is None:
            _qt_root.geometry("%dx%d" % (int(width), int(height)))
        elif self._window is not None:
            self._window.geometry("%dx%d" % (int(width), int(height)))
        else:
            try:
                self._w.config(width=int(width), height=int(height))
            except Exception:
                pass
        self.resizeEvent(QResizeEvent(QSize(int(width), int(height))))

    def move(self, x, y=None):
        if isinstance(x, QPoint):
            y = x.y()
            x = x.x()
        _x, _y, w, h = self._geometry
        self._geometry = (int(x), int(y), w, h)
        if not self._is_window:
            self._w.place(x=int(x), y=int(y))
            self._managed = True
            self._visible = True

    def setGeometry(self, x, y=None, width=None, height=None):
        if isinstance(x, QRect):
            width = x.width()
            height = x.height()
            y = x.y()
            x = x.x()
        self._geometry = (int(x), int(y), int(width), int(height))
        if self._is_window:
            self.resize(int(width), int(height))
        else:
            self._w.place(x=int(x), y=int(y), width=int(width),
                          height=int(height))
            self._managed = True
            self._visible = True

    def geometry(self):
        return QRect(self._geometry[0], self._geometry[1],
                     self.width(), self.height())

    def width(self):
        try:
            value = self._w.winfo_width()
            if value > 1:
                return value
        except Exception:
            pass
        return self._geometry[2]

    def height(self):
        try:
            value = self._w.winfo_height()
            if value > 1:
                return value
        except Exception:
            pass
        return self._geometry[3]

    def size(self):
        return QSize(self.width(), self.height())

    def pos(self):
        return QPoint(self._geometry[0], self._geometry[1])

    def x(self):
        return self._geometry[0]

    def y(self):
        return self._geometry[1]

    def rect(self):
        return QRect(0, 0, self.width(), self.height())

    def setFixedSize(self, width, height=None):
        if isinstance(width, QSize):
            height = width.height()
            width = width.width()
        self._fixed_size = (int(width), int(height))
        self.resize(int(width), int(height))

    def setFixedWidth(self, width):
        self._fixed_size = (int(width), self._geometry[3])
        try:
            self._w.config(width=int(width))
        except Exception:
            pass

    def setFixedHeight(self, height):
        self._fixed_size = (self._geometry[2], int(height))
        try:
            self._w.config(height=int(height))
        except Exception:
            pass

    def setMinimumSize(self, width, height=None):
        if isinstance(width, QSize):
            height = width.height()
            width = width.width()
        self._min_size = (int(width), int(height))
        if self._is_window and _qt_root is not None:
            try:
                _qt_root.minsize(int(width), int(height))
            except Exception:
                pass

    def setMaximumSize(self, width, height=None):
        if isinstance(width, QSize):
            height = width.height()
            width = width.width()
        self._max_size = (int(width), int(height))

    def setMinimumWidth(self, width):
        self._min_size = (int(width), self._min_size[1])

    def setMinimumHeight(self, height):
        self._min_size = (self._min_size[0], int(height))

    def setMaximumWidth(self, width):
        self._max_size = (int(width), self._max_size[1])

    def setMaximumHeight(self, height):
        self._max_size = (self._max_size[0], int(height))

    def minimumSize(self):
        return QSize(self._min_size[0], self._min_size[1])

    def sizeHint(self):
        return QSize(max(self._geometry[2], 80),
                     max(self._geometry[3], 24))

    def adjustSize(self):
        pass

    def update(self):
        self._paint_if_needed()
        if _qt_root is not None:
            try:
                _qt_root.update_idletasks()
            except Exception:
                pass

    def repaint(self):
        self.update()

    # Appearance / state
    def setEnabled(self, enabled):
        self._enabled = bool(enabled)
        try:
            self._w.config(state="normal" if enabled else "disabled")
        except Exception:
            pass

    def isEnabled(self):
        return self._enabled

    def setDisabled(self, disabled):
        self.setEnabled(not disabled)

    def setStyleSheet(self, sheet):
        self._stylesheet = str(sheet)
        colors = _stylesheet_colors(sheet)
        options = {}
        if "color" in colors:
            options["fg"] = colors["color"]
        background = colors.get("background-color") or \
            colors.get("background")
        if background:
            options["bg"] = background
        if options:
            try:
                self._w.config(**options)
            except Exception:
                pass

    def styleSheet(self):
        return self._stylesheet

    def setFont(self, font):
        self._font = font

    def font(self):
        return self._font

    def setPalette(self, palette):
        self._palette = palette

    def palette(self):
        return self._palette

    def setToolTip(self, text):
        self._tooltip = str(text)

    def toolTip(self):
        return self._tooltip

    def setCursor(self, cursor):
        self._cursor = cursor

    def setFocus(self, reason=None):
        try:
            self._w.focus_set()
        except Exception:
            pass

    def hasFocus(self):
        return False

    def setFocusPolicy(self, policy):
        self._focus_policy = policy

    def setSizePolicy(self, horizontal, vertical=None):
        if isinstance(horizontal, QSizePolicy):
            policy = horizontal
            self._expanding = int(policy.horizontalPolicy() or 0) >= 7 \
                or int(policy.verticalPolicy() or 0) >= 7
        else:
            self._expanding = int(horizontal) >= 7 or \
                (vertical is not None and int(vertical) >= 7)

    def setAttribute(self, attribute, on=True):
        if not hasattr(self, "_attributes"):
            self._attributes = {}
        self._attributes[int(attribute)] = bool(on)

    def testAttribute(self, attribute):
        return getattr(self, "_attributes", {}).get(int(attribute), False)

    def setWindowFlags(self, flags):
        self._window_flags = flags

    def setWindowModality(self, modality):
        self._modality = modality

    def setContextMenuPolicy(self, policy):
        self._context_policy = policy
        if int(policy) == int(Qt.CustomContextMenu):
            try:
                self._w.bind("<Button-3>", self._on_context_menu)
            except Exception:
                pass

    def _on_context_menu(self, event):
        self.customContextMenuRequested.emit(QPoint(
            getattr(event, "x", 0), getattr(event, "y", 0)))

    def mapToGlobal(self, point):
        return point

    def mapFromGlobal(self, point):
        return point

    def grabMouse(self):
        pass

    def releaseMouse(self):
        pass

    def setMouseTracking(self, tracking):
        self._mouse_tracking = bool(tracking)

    def setAcceptDrops(self, accept):
        self._accept_drops = bool(accept)


class QFrame(QWidget):
    NoFrame = _enum("QFrame.NoFrame", 0)
    Box = _enum("QFrame.Box", 1)
    Panel = _enum("QFrame.Panel", 2)
    StyledPanel = _enum("QFrame.StyledPanel", 6)
    HLine = _enum("QFrame.HLine", 4)
    VLine = _enum("QFrame.VLine", 5)
    Plain = _enum("QFrame.Plain", 0)
    Raised = _enum("QFrame.Raised", 32)
    Sunken = _enum("QFrame.Sunken", 48)

    class Shape(object):
        NoFrame = _enum("QFrame.NoFrame", 0)
        Box = _enum("QFrame.Box", 1)
        Panel = _enum("QFrame.Panel", 2)
        StyledPanel = _enum("QFrame.StyledPanel", 6)
        HLine = _enum("QFrame.HLine", 4)
        VLine = _enum("QFrame.VLine", 5)

    class Shadow(object):
        Plain = _enum("QFrame.Plain", 0)
        Raised = _enum("QFrame.Raised", 32)
        Sunken = _enum("QFrame.Sunken", 48)

    def setFrameShape(self, shape):
        self._frame_shape = shape
        relief = "flat"
        if int(shape) in (1, 2, 6):
            relief = "groove"
        try:
            self._w.config(relief=relief, bd=1)
        except Exception:
            pass

    def setFrameShadow(self, shadow):
        self._frame_shadow = shadow

    def setLineWidth(self, width):
        try:
            self._w.config(bd=int(width))
        except Exception:
            pass


class QLabel(QFrame):
    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._text = str(text)
        self._alignment = Qt.AlignLeft
        self._word_wrap = False
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.Label(_parent_tk(parent), text=self._text, anchor="w",
                        justify="left")

    def setText(self, text):
        self._text = str(text)
        self._w.config(text=self._text)

    def text(self):
        return self._text

    def setAlignment(self, alignment):
        self._alignment = alignment
        anchor = _align_anchor(alignment)
        justify = "center" if anchor in ("center", "n", "s") else \
            "right" if "e" in anchor else "left"
        self._w.config(anchor=anchor, justify=justify)

    def alignment(self):
        return self._alignment

    def setWordWrap(self, wrap):
        self._word_wrap = bool(wrap)
        self._w.config(wraplength=480 if wrap else 0)

    def wordWrap(self):
        return self._word_wrap

    def setPixmap(self, pixmap):
        self._pixmap = pixmap

    def pixmap(self):
        return getattr(self, "_pixmap", None)

    def setBuddy(self, buddy):
        self._buddy = buddy

    def setIndent(self, indent):
        self._indent = int(indent)

    def setMargin(self, margin):
        self._margin = int(margin)

    def clear(self):
        self.setText("")


class QAbstractButton(QWidget):
    clicked = pyqtSignal(bool)
    pressed = pyqtSignal()
    released = pyqtSignal()
    toggled = pyqtSignal(bool)

    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._text = str(text)
        self._checked = False
        self._checkable = False
        self._down = False
        self._default = False
        self._flat = False
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.Button(_parent_tk(parent), text=self._text, relief="qt",
                         command=self._on_click)

    def _sync_face(self):
        # Checked/down buttons sink like real Qt; tool buttons stay
        # flat until hovered or pressed.
        if self._checked or self._down:
            relief = "qtsunken"
        elif self._flat:
            relief = "qtflat"
        else:
            relief = "qt"
        try:
            self._w.config(relief=relief,
                           default="active" if self._default
                           else "normal")
        except Exception:
            pass

    def _on_click(self):
        if self._checkable:
            self._checked = not self._checked
            self._sync_checked()
            self.toggled.emit(self._checked)
        self.pressed.emit()
        self.clicked.emit(self._checked)
        self.released.emit()

    def setText(self, text):
        self._text = str(text)
        try:
            self._w.config(text=self._text)
        except Exception:
            pass

    def text(self):
        return self._text

    def setCheckable(self, checkable):
        self._checkable = bool(checkable)

    def isCheckable(self):
        return self._checkable

    def setChecked(self, checked):
        checked = bool(checked)
        if checked != self._checked:
            self._checked = checked
            self._sync_checked()
            self.toggled.emit(checked)

    def isChecked(self):
        return self._checked

    def _sync_checked(self):
        self._sync_face()

    def setDown(self, down):
        self._down = bool(down)
        self._sync_face()

    def isDown(self):
        return self._down

    def click(self):
        self._on_click()

    def setIcon(self, icon):
        self._icon = icon

    def setShortcut(self, shortcut):
        self._shortcut = shortcut

    def setAutoDefault(self, auto):
        self._auto_default = bool(auto)

    def setDefault(self, default):
        self._default = bool(default)
        self._sync_face()

    def isDefault(self):
        return self._default

    def setFlat(self, flat):
        self._flat = bool(flat)
        self._sync_face()

    def isFlat(self):
        return self._flat


class QPushButton(QAbstractButton):
    pass


class QToolButton(QAbstractButton):
    def __init__(self, parent=None):
        QAbstractButton.__init__(self, "", parent)
        self._flat = True
        self._sync_face()


class QCheckBox(QAbstractButton):
    stateChanged = pyqtSignal(int)

    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._text = str(text)
        self._checked = False
        self._checkable = True
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.IntVar(value=0)
        return tk.Checkbutton(_parent_tk(parent), text=self._text,
                              variable=self._var, command=self._on_toggle,
                              anchor="w")

    def _on_toggle(self):
        self._checked = bool(self._var.get())
        self.toggled.emit(self._checked)
        self.stateChanged.emit(2 if self._checked else 0)
        self.clicked.emit(self._checked)

    def _sync_checked(self):
        if self._var is not None:
            self._var.set(1 if self._checked else 0)

    def checkState(self):
        return Qt.Checked if self._checked else Qt.Unchecked

    def setCheckState(self, state):
        self.setChecked(int(state) == 2)


class QRadioButton(QAbstractButton):
    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._text = str(text)
        self._checked = False
        self._checkable = True
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.IntVar(value=0)
        return tk.Radiobutton(_parent_tk(parent), text=self._text,
                              variable=self._var, value=1,
                              command=self._on_toggle, anchor="w")

    def _on_toggle(self):
        self._checked = True
        # Exclusive within the same Qt parent.
        parent = self._parent_qt
        if parent is not None:
            for sibling in getattr(parent, "_children", []):
                if sibling is not self and \
                        isinstance(sibling, QRadioButton) and \
                        sibling._checked:
                    sibling._checked = False
                    sibling._sync_checked()
                    sibling.toggled.emit(False)
        self.toggled.emit(True)
        self.clicked.emit(True)

    def _sync_checked(self):
        if self._var is not None:
            self._var.set(1 if self._checked else 0)


class QButtonGroup(QObject):
    buttonClicked = pyqtSignal(object)
    idClicked = pyqtSignal(int)

    def __init__(self, parent=None):
        QObject.__init__(self, parent)
        self._buttons = []
        self._exclusive = True

    def addButton(self, button, id=-1):
        self._buttons.append((button, int(id)))
        button.clicked.connect(
            lambda checked=False, b=button, i=int(id):
            self._on_clicked(b, i))

    def _on_clicked(self, button, id):
        if self._exclusive:
            for other, _other_id in self._buttons:
                if other is not button and other.isChecked():
                    other.setChecked(False)
        self.buttonClicked.emit(button)
        self.idClicked.emit(id)

    def buttons(self):
        return [button for button, _id in self._buttons]

    def checkedButton(self):
        for button, _id in self._buttons:
            if button.isChecked():
                return button
        return None

    def checkedId(self):
        for button, id in self._buttons:
            if button.isChecked():
                return id
        return -1

    def setExclusive(self, exclusive):
        self._exclusive = bool(exclusive)


class QLineEdit(QWidget):
    textChanged = pyqtSignal(str)
    textEdited = pyqtSignal(str)
    returnPressed = pyqtSignal()
    editingFinished = pyqtSignal()
    selectionChanged = pyqtSignal()
    cursorPositionChanged = pyqtSignal(int, int)

    Normal = _enum("QLineEdit.Normal", 0)
    NoEcho = _enum("QLineEdit.NoEcho", 1)
    Password = _enum("QLineEdit.Password", 2)
    PasswordEchoOnEdit = _enum("QLineEdit.PasswordEchoOnEdit", 3)

    class EchoMode(object):
        Normal = _enum("QLineEdit.Normal", 0)
        NoEcho = _enum("QLineEdit.NoEcho", 1)
        Password = _enum("QLineEdit.Password", 2)
        PasswordEchoOnEdit = _enum("QLineEdit.PasswordEchoOnEdit", 3)

    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._initial = str(text)
        self._var = None
        self._placeholder = ""
        self._read_only = False
        self._echo_mode = QLineEdit.Normal
        self._max_length = 32767
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.StringVar(value=self._initial)
        entry = tk.Entry(_parent_tk(parent), textvariable=self._var)
        entry.bind("<Return>", self._on_return)
        entry.bind("<KeyRelease>", self._on_key_release)
        entry.bind("<FocusOut>", self._on_focus_out)
        return entry

    def _on_return(self, event=None):
        self.returnPressed.emit()
        self.editingFinished.emit()

    def _on_key_release(self, event=None):
        self.textChanged.emit(self.text())
        self.textEdited.emit(self.text())

    def _on_focus_out(self, event=None):
        self.editingFinished.emit()

    def setText(self, text):
        self._var.set(str(text))
        self.textChanged.emit(str(text))

    def text(self):
        return self._var.get()

    def clear(self):
        self.setText("")

    def setPlaceholderText(self, text):
        self._placeholder = str(text)

    def placeholderText(self):
        return self._placeholder

    def setEchoMode(self, mode):
        self._echo_mode = mode
        show = "*" if int(mode) in (1, 2, 3) else ""
        self._w.config(show=show)

    def echoMode(self):
        return self._echo_mode

    def setReadOnly(self, read_only):
        self._read_only = bool(read_only)
        self._w.config(state="disabled" if read_only else "normal")

    def isReadOnly(self):
        return self._read_only

    def setMaxLength(self, length):
        self._max_length = int(length)

    def maxLength(self):
        return self._max_length

    def selectAll(self):
        try:
            self._w.selection_range(0, "end")
        except Exception:
            pass

    def setSelection(self, start, length):
        try:
            self._w.selection_range(int(start), int(start) + int(length))
        except Exception:
            pass

    def selectedText(self):
        try:
            return self._w.selection_get()
        except Exception:
            return ""

    def cursorPosition(self):
        try:
            return self._w.index("insert")
        except Exception:
            return len(self.text())

    def setCursorPosition(self, position):
        try:
            self._w.icursor(int(position))
        except Exception:
            pass

    def insert(self, text):
        self.setText(self.text() + str(text))

    def setValidator(self, validator):
        self._validator = validator

    def setAlignment(self, alignment):
        self._alignment = alignment


class QTextEdit(QWidget):
    textChanged = pyqtSignal()
    cursorPositionChanged = pyqtSignal()
    selectionChanged = pyqtSignal()

    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._initial = str(text)
        QWidget.__init__(self, parent)
        self._expanding = True
        if self._initial:
            self.setPlainText(self._initial)

    def _make_tk_widget(self, parent):
        text = tk.Text(_parent_tk(parent), width=60, height=16,
                       wrap="word")
        text.bind("<KeyRelease>", self._on_key_release)
        return text

    def _on_key_release(self, event=None):
        self.textChanged.emit()

    def setPlainText(self, text):
        self._w.delete("1.0", "end")
        if text:
            self._w.insert("1.0", str(text))
        self.textChanged.emit()

    def toPlainText(self):
        return self._w.get("1.0", "end").rstrip("\n")

    def setText(self, text):
        self.setPlainText(text)

    def toHtml(self):
        return self.toPlainText()

    def setHtml(self, html):
        self.setPlainText(html)

    def append(self, text):
        current = self.toPlainText()
        self.setPlainText(current + ("\n" if current else "") + str(text))

    def clear(self):
        self.setPlainText("")

    def setReadOnly(self, read_only):
        self._read_only = bool(read_only)
        self._w.config(state="disabled" if read_only else "normal")

    def isReadOnly(self):
        return getattr(self, "_read_only", False)

    def setPlaceholderText(self, text):
        self._placeholder = str(text)

    def selectAll(self):
        try:
            self._w.tag_add("sel", "1.0", "end")
        except Exception:
            pass

    def copy(self):
        pass

    def paste(self):
        pass

    def undo(self):
        pass

    def redo(self):
        pass

    def document(self):
        return self

    def setLineWrapMode(self, mode):
        self._wrap_mode = mode


class QPlainTextEdit(QTextEdit):
    pass


class QListWidgetItem(object):
    def __init__(self, text=""):
        self._text = str(text)
        self._data = {}
        self._checked = None

    def text(self):
        return self._text

    def setText(self, text):
        self._text = str(text)

    def setData(self, role, value):
        self._data[int(role)] = value

    def data(self, role):
        return self._data.get(int(role))

    def setCheckState(self, state):
        self._checked = state

    def checkState(self):
        return self._checked

    def setToolTip(self, text):
        self._tooltip = str(text)


class QListWidget(QWidget):
    itemClicked = pyqtSignal(object)
    itemDoubleClicked = pyqtSignal(object)
    itemChanged = pyqtSignal(object)
    currentRowChanged = pyqtSignal(int)
    currentItemChanged = pyqtSignal(object, object)
    currentTextChanged = pyqtSignal(str)

    def __init__(self, parent=None):
        self._items = []
        self._current = -1
        QWidget.__init__(self, parent)
        self._expanding = True

    def _make_tk_widget(self, parent):
        listbox = tk.Listbox(_parent_tk(parent), height=10)
        listbox.bind("<<ListboxSelect>>", self._on_select)
        listbox.bind("<Double-Button-1>", self._on_double)
        return listbox

    def _on_select(self, event=None):
        selection = self._w.curselection()
        if not selection:
            return
        row = int(selection[0])
        previous = self._items[self._current] \
            if 0 <= self._current < len(self._items) else None
        self._current = row
        item = self._items[row]
        self.currentRowChanged.emit(row)
        self.currentItemChanged.emit(item, previous)
        self.currentTextChanged.emit(item.text())
        self.itemClicked.emit(item)

    def _on_double(self, event=None):
        item = self.currentItem()
        if item is not None:
            self.itemDoubleClicked.emit(item)

    def addItem(self, item):
        if isinstance(item, str):
            item = QListWidgetItem(item)
        self._items.append(item)
        self._w.insert("end", item.text())
        return item

    def addItems(self, labels):
        for label in labels:
            self.addItem(label)

    def insertItem(self, row, item):
        if isinstance(item, str):
            item = QListWidgetItem(item)
        self._items.insert(int(row), item)
        self._w.insert(int(row), item.text())

    def takeItem(self, row):
        row = int(row)
        if 0 <= row < len(self._items):
            item = self._items.pop(row)
            self._w.delete(row)
            return item
        return None

    def clear(self):
        self._items = []
        self._current = -1
        self._w.delete(0, "end")

    def count(self):
        return len(self._items)

    def item(self, row):
        row = int(row)
        if 0 <= row < len(self._items):
            return self._items[row]
        return None

    def currentRow(self):
        return self._current

    def setCurrentRow(self, row):
        row = int(row)
        if 0 <= row < len(self._items):
            self._current = row
            self._w.selection_clear(0, "end")
            self._w.selection_set(row)
            self.currentRowChanged.emit(row)

    def currentItem(self):
        return self.item(self._current)

    def setCurrentItem(self, item):
        if item in self._items:
            self.setCurrentRow(self._items.index(item))

    def selectedItems(self):
        item = self.currentItem()
        return [item] if item is not None else []

    def sortItems(self, order=None):
        labels = sorted([item.text() for item in self._items],
                        reverse=order is not None and int(order) == 1)
        self.clear()
        self.addItems(labels)

    def setSelectionMode(self, mode):
        self._selection_mode = mode


class QComboBox(QWidget):
    currentIndexChanged = pyqtSignal(int)
    currentTextChanged = pyqtSignal(str)
    activated = pyqtSignal(int)
    editTextChanged = pyqtSignal(str)

    def __init__(self, parent=None):
        self._items = []
        self._current = -1
        self._editable = False
        self._var = None
        self._listbox = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._var = tk.StringVar(value="")
        self._entry = tk.Entry(frame, textvariable=self._var)
        self._entry.pack(side="left", fill="x", expand=True)
        self._entry.bind("<KeyRelease>", self._on_edit)
        button = tk.Button(frame, text="v", width=2, relief="qt",
                           command=self._toggle_popup)
        button.pack(side="right")
        return frame

    def _on_edit(self, event=None):
        self.editTextChanged.emit(self.currentText())

    def _toggle_popup(self):
        if self._listbox is not None:
            self._listbox.destroy()
            self._listbox = None
            return
        self._listbox = tk.Listbox(self._w, height=min(8,
                                                       len(self._items)))
        for item in self._items:
            self._listbox.insert("end", item)
        self._listbox.pack(side="bottom", fill="x")
        self._listbox.bind("<<ListboxSelect>>", self._on_pick)

    def _on_pick(self, event=None):
        selection = self._listbox.curselection()
        if selection:
            self.setCurrentIndex(int(selection[0]))
            self.activated.emit(self._current)
        self._toggle_popup()

    def addItem(self, text, user_data=None):
        self._items.append(str(text))
        if self._current < 0:
            self._current = 0
            self._var.set(str(text))

    def addItems(self, texts):
        for text in texts:
            self.addItem(text)

    def insertItem(self, index, text):
        self._items.insert(int(index), str(text))

    def removeItem(self, index):
        if 0 <= int(index) < len(self._items):
            self._items.pop(int(index))

    def clear(self):
        self._items = []
        self._current = -1
        self._var.set("")

    def count(self):
        return len(self._items)

    def itemText(self, index):
        return self._items[int(index)]

    def currentIndex(self):
        return self._current

    def setCurrentIndex(self, index):
        index = int(index)
        if 0 <= index < len(self._items):
            self._current = index
            self._var.set(self._items[index])
            self.currentIndexChanged.emit(index)
            self.currentTextChanged.emit(self._items[index])

    def currentText(self):
        return self._var.get()

    def setCurrentText(self, text):
        if str(text) in self._items:
            self.setCurrentIndex(self._items.index(str(text)))
        else:
            self._var.set(str(text))

    def findText(self, text):
        return self._items.index(str(text)) if str(text) in self._items \
            else -1

    def setEditable(self, editable):
        self._editable = bool(editable)
        self._entry.config(state="normal" if editable else "readonly"
                           if False else "normal")

    def isEditable(self):
        return self._editable


class QSpinBox(QWidget):
    valueChanged = pyqtSignal(int)
    editingFinished = pyqtSignal()

    def __init__(self, parent=None):
        self._value = 0
        self._minimum = 0
        self._maximum = 99
        self._step = 1
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._var = tk.StringVar(value="0")
        entry = tk.Entry(frame, textvariable=self._var, width=8)
        entry.pack(side="left")
        entry.bind("<Return>", self._on_commit)
        entry.bind("<FocusOut>", self._on_commit)
        up = tk.Button(frame, text="+", width=2, relief="qt", command=self.stepUp)
        up.pack(side="left")
        down = tk.Button(frame, text="-", width=2, relief="qt", command=self.stepDown)
        down.pack(side="left")
        return frame

    def _on_commit(self, event=None):
        try:
            self.setValue(int(self._var.get()))
        except Exception:
            self._var.set(str(self._value))
        self.editingFinished.emit()

    def setValue(self, value):
        value = max(self._minimum, min(self._maximum, int(value)))
        if value != self._value:
            self._value = value
            self._var.set(str(value))
            self.valueChanged.emit(value)
        else:
            self._var.set(str(value))

    def value(self):
        return self._value

    def setRange(self, minimum, maximum):
        self._minimum = int(minimum)
        self._maximum = int(maximum)
        self.setValue(self._value)

    def setMinimum(self, minimum):
        self._minimum = int(minimum)

    def setMaximum(self, maximum):
        self._maximum = int(maximum)

    def minimum(self):
        return self._minimum

    def maximum(self):
        return self._maximum

    def setSingleStep(self, step):
        self._step = int(step)

    def stepUp(self):
        self.setValue(self._value + self._step)

    def stepDown(self):
        self.setValue(self._value - self._step)

    def setSuffix(self, suffix):
        self._suffix = str(suffix)

    def setPrefix(self, prefix):
        self._prefix = str(prefix)


class QDoubleSpinBox(QSpinBox):
    valueChanged = pyqtSignal(float)

    def setValue(self, value):
        value = max(self._minimum, min(self._maximum, float(value)))
        if value != self._value:
            self._value = value
            self._var.set(str(value))
            self.valueChanged.emit(value)
        else:
            self._var.set(str(value))

    def setDecimals(self, decimals):
        self._decimals = int(decimals)


class QSlider(QWidget):
    valueChanged = pyqtSignal(int)
    sliderMoved = pyqtSignal(int)
    sliderPressed = pyqtSignal()
    sliderReleased = pyqtSignal()

    def __init__(self, orientation=None, parent=None):
        if isinstance(orientation, QWidget):
            parent = orientation
            orientation = Qt.Horizontal
        self._orientation = orientation if orientation is not None \
            else Qt.Horizontal
        self._value = 0
        self._minimum = 0
        self._maximum = 99
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        orient = "vertical" if int(self._orientation) == 2 \
            else "horizontal"
        scale = tk.Scale(_parent_tk(parent), from_=0, to=99,
                         orient=orient, showvalue=False,
                         command=self._on_scale)
        return scale

    def _on_scale(self, value):
        self._value = int(float(value))
        self.valueChanged.emit(self._value)
        self.sliderMoved.emit(self._value)

    def setValue(self, value):
        self._value = max(self._minimum, min(self._maximum, int(value)))
        self._w.set(self._value)
        self.valueChanged.emit(self._value)

    def value(self):
        return self._value

    def setRange(self, minimum, maximum):
        self._minimum = int(minimum)
        self._maximum = int(maximum)
        self._w.config(from_=self._minimum, to=self._maximum)

    def setMinimum(self, minimum):
        self.setRange(int(minimum), self._maximum)

    def setMaximum(self, maximum):
        self.setRange(self._minimum, int(maximum))

    def minimum(self):
        return self._minimum

    def maximum(self):
        return self._maximum

    def setOrientation(self, orientation):
        self._orientation = orientation
        self._w.config(orient="vertical" if int(orientation) == 2
                       else "horizontal")

    def setTickPosition(self, position):
        self._tick_position = position

    def setTickInterval(self, interval):
        self._tick_interval = int(interval)


class QProgressBar(QWidget):
    valueChanged = pyqtSignal(int)

    def __init__(self, parent=None):
        self._value = 0
        self._minimum = 0
        self._maximum = 100
        self._format = "%p%"
        self._bar = None
        self._label = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._canvas = tk.Canvas(frame, width=220, height=18)
        self._canvas.pack(side="left", fill="x", expand=True)
        self._bar = self._canvas.create_rectangle(
            1, 1, 1, 17, fill="#5b8def", outline="")
        self._label = tk.Label(frame, text="0%")
        self._label.pack(side="right")
        return frame

    def setValue(self, value):
        self._value = max(self._minimum, min(self._maximum, int(value)))
        span = max(1, self._maximum - self._minimum)
        fraction = (self._value - self._minimum) / span
        try:
            self._canvas.coords(self._bar, 1, 1,
                                1 + int(218 * fraction), 17)
        except Exception:
            pass
        self._label.config(text="%d%%" % int(fraction * 100))
        self.valueChanged.emit(self._value)

    def value(self):
        return self._value

    def setRange(self, minimum, maximum):
        self._minimum = int(minimum)
        self._maximum = int(maximum)
        self.setValue(self._value)

    def setMinimum(self, minimum):
        self._minimum = int(minimum)

    def setMaximum(self, maximum):
        self._maximum = int(maximum)

    def setFormat(self, format):
        self._format = str(format)

    def setTextVisible(self, visible):
        self._text_visible = bool(visible)

    def reset(self):
        self.setValue(self._minimum)


class QGroupBox(QWidget):
    toggled = pyqtSignal(bool)

    def __init__(self, title="", parent=None):
        if isinstance(title, QWidget):
            parent = title
            title = ""
        self._title = str(title)
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.LabelFrame(_parent_tk(parent), text=self._title)

    def setTitle(self, title):
        self._title = str(title)
        self._w.config(text=self._title)

    def title(self):
        return self._title

    def setCheckable(self, checkable):
        self._checkable = bool(checkable)

    def setChecked(self, checked):
        self._checked = bool(checked)
        self.toggled.emit(bool(checked))

    def isChecked(self):
        return getattr(self, "_checked", False)


class QTabWidget(QWidget):
    currentChanged = pyqtSignal(int)
    tabCloseRequested = pyqtSignal(int)

    def __init__(self, parent=None):
        self._pages = []
        self._current = -1
        self._tab_bar = None
        self._page_frame = None
        QWidget.__init__(self, parent)
        self._expanding = True

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._tab_bar = tk.Frame(frame)
        self._tab_bar.pack(side="top", fill="x")
        self._page_frame = tk.Frame(frame)
        self._page_frame.pack(side="top", fill="both", expand=True)
        return frame

    def addTab(self, widget, label):
        index = len(self._pages)
        self._pages.append((widget, str(label)))
        button = tk.Button(
            self._tab_bar, text=str(label), relief="qt",
            command=lambda i=index: self.setCurrentIndex(i))
        button.pack(side="left")
        if self._current < 0:
            self.setCurrentIndex(index)
        return index

    def insertTab(self, index, widget, label):
        return self.addTab(widget, label)

    def removeTab(self, index):
        if 0 <= int(index) < len(self._pages):
            widget, _label = self._pages.pop(int(index))
            widget.hide()

    def setCurrentIndex(self, index):
        index = int(index)
        if not (0 <= index < len(self._pages)):
            return
        for i, (widget, _label) in enumerate(self._pages):
            if i == index:
                widget._w.pack(in_=self._page_frame, fill="both", expand=True)
                widget._managed = True
                widget._visible = True
            else:
                try:
                    widget._w.pack_forget()
                except Exception:
                    pass
                widget._managed = False
                widget._visible = False
        self._current = index
        self.currentChanged.emit(index)

    def currentIndex(self):
        return self._current

    def currentWidget(self):
        if 0 <= self._current < len(self._pages):
            return self._pages[self._current][0]
        return None

    def setCurrentWidget(self, widget):
        for i, (page, _label) in enumerate(self._pages):
            if page is widget:
                self.setCurrentIndex(i)
                return

    def count(self):
        return len(self._pages)

    def tabText(self, index):
        return self._pages[int(index)][1]

    def setTabText(self, index, text):
        widget, _label = self._pages[int(index)]
        self._pages[int(index)] = (widget, str(text))

    def setTabsClosable(self, closable):
        self._closable = bool(closable)


class QStackedWidget(QWidget):
    currentChanged = pyqtSignal(int)

    def __init__(self, parent=None):
        self._pages = []
        self._current = -1
        QWidget.__init__(self, parent)
        self._expanding = True

    def addWidget(self, widget):
        index = len(self._pages)
        self._pages.append(widget)
        if self._current < 0:
            self.setCurrentIndex(index)
        return index

    def insertWidget(self, index, widget):
        self._pages.insert(int(index), widget)
        return int(index)

    def removeWidget(self, widget):
        if widget in self._pages:
            self._pages.remove(widget)
            widget.hide()

    def setCurrentIndex(self, index):
        index = int(index)
        if not (0 <= index < len(self._pages)):
            return
        for i, widget in enumerate(self._pages):
            if i == index:
                widget._w.pack(in_=self._w, fill="both", expand=True)
                widget._managed = True
                widget._visible = True
            else:
                try:
                    widget._w.pack_forget()
                except Exception:
                    pass
                widget._managed = False
                widget._visible = False
        self._current = index
        self.currentChanged.emit(index)

    def currentIndex(self):
        return self._current

    def currentWidget(self):
        if 0 <= self._current < len(self._pages):
            return self._pages[self._current]
        return None

    def setCurrentWidget(self, widget):
        if widget in self._pages:
            self.setCurrentIndex(self._pages.index(widget))

    def count(self):
        return len(self._pages)


class QSplitter(QWidget):
    splitterMoved = pyqtSignal(int, int)

    def __init__(self, orientation=None, parent=None):
        if isinstance(orientation, QWidget):
            parent = orientation
            orientation = Qt.Horizontal
        self._orientation = orientation if orientation is not None \
            else Qt.Horizontal
        self._widgets = []
        QWidget.__init__(self, parent)
        self._expanding = True

    def addWidget(self, widget):
        self._widgets.append(widget)
        vertical = int(self._orientation) == 2
        widget._w.pack(in_=self._w, side="top" if vertical else "left",
                       fill="both", expand=True)
        widget._managed = True
        widget._visible = True

    def insertWidget(self, index, widget):
        self.addWidget(widget)

    def count(self):
        return len(self._widgets)

    def widget(self, index):
        return self._widgets[int(index)]

    def setSizes(self, sizes):
        self._sizes = list(sizes)

    def sizes(self):
        return getattr(self, "_sizes", [100] * len(self._widgets))

    def setOrientation(self, orientation):
        self._orientation = orientation


class QScrollArea(QWidget):
    def __init__(self, parent=None):
        self._content = None
        QWidget.__init__(self, parent)
        self._expanding = True

    def setWidget(self, widget):
        self._content = widget
        widget._w.pack(in_=self._w, fill="both", expand=True)
        widget._managed = True
        widget._visible = True

    def widget(self):
        return self._content

    def setWidgetResizable(self, resizable):
        self._resizable = bool(resizable)


class QTableWidgetItem(object):
    def __init__(self, text=""):
        self._text = str(text)
        self._data = {}
        self._checked = None

    def text(self):
        return self._text

    def setText(self, text):
        self._text = str(text)

    def setData(self, role, value):
        self._data[int(role)] = value

    def data(self, role):
        return self._data.get(int(role))

    def setCheckState(self, state):
        self._checked = state

    def checkState(self):
        return self._checked


class QTableWidget(QWidget):
    cellClicked = pyqtSignal(int, int)
    cellDoubleClicked = pyqtSignal(int, int)
    cellChanged = pyqtSignal(int, int)
    currentCellChanged = pyqtSignal(int, int, int, int)
    itemClicked = pyqtSignal(object)
    itemChanged = pyqtSignal(object)

    def __init__(self, rows=0, columns=0, parent=None):
        if isinstance(rows, QWidget):
            parent = rows
            rows = 0
        self._rows = int(rows)
        self._cols = int(columns)
        self._items = {}
        self._headers = []
        self._cells = {}
        self._current = (-1, -1)
        QWidget.__init__(self, parent)
        self._expanding = True
        self._rebuild()

    def _rebuild(self):
        for cell in list(self._cells.values()):
            try:
                cell.destroy()
            except Exception:
                pass
        self._cells = {}
        header_row = 1 if self._headers else 0
        for column, label in enumerate(self._headers):
            cell = tk.Label(self._w, text=label, relief="groove")
            cell.grid(row=0, column=column, sticky="nsew")
            self._cells[(-1, column)] = cell
        for row in range(self._rows):
            for column in range(self._cols):
                item = self._items.get((row, column))
                text = item.text() if item is not None else ""
                cell = tk.Entry(self._w, width=14)
                cell.insert(0, text)
                cell.grid(row=row + header_row, column=column,
                          sticky="nsew")
                cell.bind("<Button-1>",
                          lambda event, r=row, c=column:
                          self._on_cell(r, c))
                cell.bind("<KeyRelease>",
                          lambda event, r=row, c=column:
                          self._on_edit(r, c))
                self._cells[(row, column)] = cell
        for column in range(self._cols):
            self._w.grid_columnconfigure(column, weight=1)

    def _on_cell(self, row, column):
        previous = self._current
        self._current = (row, column)
        self.cellClicked.emit(row, column)
        self.currentCellChanged.emit(row, column,
                                     previous[0], previous[1])
        item = self.item(row, column)
        if item is not None:
            self.itemClicked.emit(item)

    def _on_edit(self, row, column):
        cell = self._cells.get((row, column))
        if cell is None:
            return
        item = self._items.get((row, column))
        if item is None:
            item = QTableWidgetItem()
            self._items[(row, column)] = item
        item.setText(cell.get())
        self.cellChanged.emit(row, column)
        self.itemChanged.emit(item)

    def setRowCount(self, rows):
        self._rows = int(rows)
        self._rebuild()

    def setColumnCount(self, columns):
        self._cols = int(columns)
        self._rebuild()

    def rowCount(self):
        return self._rows

    def columnCount(self):
        return self._cols

    def setHorizontalHeaderLabels(self, labels):
        self._headers = [str(label) for label in labels]
        if len(self._headers) > self._cols:
            self._cols = len(self._headers)
        self._rebuild()

    def setVerticalHeaderLabels(self, labels):
        self._vheaders = [str(label) for label in labels]

    def setItem(self, row, column, item):
        row = int(row)
        column = int(column)
        if row >= self._rows:
            self._rows = row + 1
        if column >= self._cols:
            self._cols = column + 1
        self._items[(row, column)] = item
        cell = self._cells.get((row, column))
        if cell is None:
            self._rebuild()
        else:
            cell.delete(0, "end")
            cell.insert(0, item.text())

    def item(self, row, column):
        return self._items.get((int(row), int(column)))

    def currentRow(self):
        return self._current[0]

    def currentColumn(self):
        return self._current[1]

    def setCurrentCell(self, row, column):
        self._current = (int(row), int(column))

    def insertRow(self, row):
        self.setRowCount(self._rows + 1)

    def removeRow(self, row):
        self.setRowCount(max(0, self._rows - 1))

    def clear(self):
        self._items = {}
        self._rebuild()

    def clearContents(self):
        self.clear()

    def setSelectionBehavior(self, behavior):
        self._selection_behavior = behavior

    def setEditTriggers(self, triggers):
        self._edit_triggers = triggers

    def horizontalHeader(self):
        return self

    def verticalHeader(self):
        return self

    def setStretchLastSection(self, stretch):
        pass

    def resizeColumnsToContents(self):
        pass

    def resizeRowsToContents(self):
        pass


class QTreeWidgetItem(object):
    def __init__(self, texts=None):
        if isinstance(texts, str):
            texts = [texts]
        self._texts = [str(text) for text in texts] if texts else [""]
        self._children = []

    def text(self, column=0):
        column = int(column)
        return self._texts[column] if column < len(self._texts) else ""

    def setText(self, column, text):
        column = int(column)
        while len(self._texts) <= column:
            self._texts.append("")
        self._texts[column] = str(text)

    def addChild(self, child):
        self._children.append(child)

    def childCount(self):
        return len(self._children)

    def child(self, index):
        return self._children[int(index)]


class QTreeWidget(QWidget):
    itemClicked = pyqtSignal(object, int)
    itemDoubleClicked = pyqtSignal(object, int)
    currentItemChanged = pyqtSignal(object, object)

    def __init__(self, parent=None):
        self._items = []
        self._flat = []
        QWidget.__init__(self, parent)
        self._expanding = True

    def _make_tk_widget(self, parent):
        listbox = tk.Listbox(_parent_tk(parent), height=12)
        listbox.bind("<<ListboxSelect>>", self._on_select)
        return listbox

    def _refresh(self):
        self._w.delete(0, "end")
        self._flat = []

        def walk(item, depth):
            self._flat.append(item)
            self._w.insert("end", "  " * depth + item.text(0))
            for child in item._children:
                walk(child, depth + 1)

        for item in self._items:
            walk(item, 0)

    def _on_select(self, event=None):
        selection = self._w.curselection()
        if selection and int(selection[0]) < len(self._flat):
            self.itemClicked.emit(self._flat[int(selection[0])], 0)

    def addTopLevelItem(self, item):
        self._items.append(item)
        self._refresh()

    def addTopLevelItems(self, items):
        for item in items:
            self._items.append(item)
        self._refresh()

    def setHeaderLabels(self, labels):
        self._headers = [str(label) for label in labels]

    def setColumnCount(self, count):
        self._cols = int(count)

    def clear(self):
        self._items = []
        self._refresh()

    def currentItem(self):
        selection = self._w.curselection()
        if selection and int(selection[0]) < len(self._flat):
            return self._flat[int(selection[0])]
        return None

    def expandAll(self):
        pass

    def collapseAll(self):
        pass


class QCalendarWidget(QWidget):
    clicked = pyqtSignal(object)
    selectionChanged = pyqtSignal()

    def __init__(self, parent=None):
        self._date = QDate.currentDate()
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._label = tk.Label(frame, text=self._date.toString())
        self._label.pack()
        grid = tk.Frame(frame)
        grid.pack()
        for day in range(1, 32):
            row = (day - 1) // 7
            column = (day - 1) % 7
            button = tk.Button(
                grid, text=str(day), width=3, relief="qt",
                command=lambda d=day: self._pick(d))
            button.grid(row=row, column=column)
        return frame

    def _pick(self, day):
        self._date = QDate(self._date.year(), self._date.month(), day)
        self._label.config(text=self._date.toString())
        self.clicked.emit(self._date)
        self.selectionChanged.emit()

    def selectedDate(self):
        return self._date

    def setSelectedDate(self, date):
        self._date = date
        self._label.config(text=date.toString())


class QLCDNumber(QWidget):
    def __init__(self, parent=None):
        self._value = 0
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.Label(_parent_tk(parent), text="0", anchor="e")

    def display(self, value):
        self._value = value
        self._w.config(text=str(value))

    def value(self):
        return self._value

    def intValue(self):
        return int(self._value)

    def setDigitCount(self, count):
        self._digits = int(count)


class QDial(QSlider):
    pass


class QScrollBar(QSlider):
    pass


class QDateEdit(QWidget):
    dateChanged = pyqtSignal(object)

    def __init__(self, date=None, parent=None):
        if isinstance(date, QWidget):
            parent = date
            date = None
        self._date = date if date is not None else QDate.currentDate()
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.StringVar(value=self._date.toString())
        entry = tk.Entry(_parent_tk(parent), textvariable=self._var)
        entry.bind("<Return>", self._on_commit)
        return entry

    def _on_commit(self, event=None):
        parts = self._var.get().split("-")
        if len(parts) == 3:
            try:
                self._date = QDate(int(parts[0]), int(parts[1]),
                                   int(parts[2]))
                self.dateChanged.emit(self._date)
            except Exception:
                pass

    def date(self):
        return self._date

    def setDate(self, date):
        self._date = date
        self._var.set(date.toString())
        self.dateChanged.emit(date)

    def setCalendarPopup(self, popup):
        self._popup = bool(popup)

    def setDisplayFormat(self, format):
        self._format = str(format)


class QTimeEdit(QDateEdit):
    timeChanged = pyqtSignal(object)

    def __init__(self, time_value=None, parent=None):
        if isinstance(time_value, QWidget):
            parent = time_value
            time_value = None
        self._time = time_value if time_value is not None \
            else QTime.currentTime()
        self._date = QDate.currentDate()
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.StringVar(value=self._time.toString())
        entry = tk.Entry(_parent_tk(parent), textvariable=self._var)
        entry.bind("<Return>", self._on_commit)
        return entry

    def _on_commit(self, event=None):
        parts = self._var.get().split(":")
        if len(parts) >= 2:
            try:
                self._time = QTime(int(parts[0]), int(parts[1]),
                                   int(parts[2]) if len(parts) > 2 else 0)
                self.timeChanged.emit(self._time)
            except Exception:
                pass

    def time(self):
        return self._time

    def setTime(self, time_value):
        self._time = time_value
        self._var.set(time_value.toString())
        self.timeChanged.emit(time_value)
