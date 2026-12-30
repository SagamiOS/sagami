# PyQt5/PyQt6-compatible GUI layer for the SagamiOS Python subset.
#
# This is original code written for SagamiOS. It is NOT Qt and NOT
# PyQt: there is no Qt library, no moc/sip binding and no third-party
# code. It implements the practical PyQt API surface (QApplication,
# QMainWindow, widgets, layouts, signals/slots, dialogs, timers) on
# top of the tkinter-compatible layer, which presents real frames in
# a desktop window. The three pyqt_*.py files are concatenated into
# py_pyqt_source.h by tools/regen_pyqt_source.py and executed lazily
# on the first PyQt5/PyQt6 import; see README.md for the exact
# supported range and the honest list of what is not supported.
#
# The same source also runs on CPython's tkinter, which is how the
# host comparison screenshot was produced.
import tkinter as tk
import os
import sys
import time

try:
    from tkinter import messagebox as _messagebox
except Exception:
    _messagebox = None

_qt_app = None
_qt_root = None
_qt_root_claimed = False
_qt_version = 6

# Every live QWidget registers itself here (see pyqt_widgets.py) so
# an application style sheet can be applied to widgets that already
# exist, not only to ones created afterwards. Entries are removed
# on deleteLater() and pruned when their tk widget is gone.
_qt_widgets = []

# Installed by pyqt_widgets.py (concatenated after this file): takes
# the application style sheet text and applies it to every
# registered widget. None while only this file has been loaded.
_stylesheet_apply_app = None


def _qt_register_widget(widget):
    if widget not in _qt_widgets:
        _qt_widgets.append(widget)


def _qt_unregister_widget(widget):
    if widget in _qt_widgets:
        _qt_widgets.remove(widget)


def _root():
    if _qt_root is None:
        raise RuntimeError(
            "QWidget: Must construct a QApplication before a QWidget")
    return _qt_root


def _parent_tk(parent):
    if parent is None:
        return _root()
    widget = getattr(parent, "_w", None)
    if widget is not None:
        return widget
    return _root()


# ------------------------------------------------------------------
# Signals and slots
# ------------------------------------------------------------------
class _Signal(object):
    """A bound signal: connect() slots, emit() calls them.

    Slots may take fewer arguments than the signal emits (the common
    PyQt case is clicked(bool) connected to a no-argument slot), so
    emit() retries with progressively fewer arguments on TypeError.
    """

    def __init__(self, *types):
        self._types = types
        self._slots = []

    def connect(self, slot):
        if slot not in self._slots:
            self._slots.append(slot)
        return slot

    def disconnect(self, slot=None):
        if slot is None:
            self._slots = []
        elif slot in self._slots:
            self._slots.remove(slot)

    def emit(self, *args):
        for slot in list(self._slots):
            count = len(args)
            while True:
                try:
                    if count == 0:
                        slot()
                    elif count == 1:
                        slot(args[0])
                    elif count == 2:
                        slot(args[0], args[1])
                    elif count == 3:
                        slot(args[0], args[1], args[2])
                    else:
                        slot(*args)
                    break
                except TypeError:
                    if count == 0:
                        raise
                    count -= 1


class pyqtSignal(object):
    """Class-level signal declaration, as in PyQt:

        class Counter(QObject):
            value_changed = pyqtSignal(int)
    """

    def __init__(self, *types):
        self._types = types
        self._bound = {}

    def __get__(self, obj, objtype=None):
        if obj is None:
            return self
        key = id(obj)
        signal = self._bound.get(key)
        if signal is None:
            signal = _Signal(*self._types)
            self._bound[key] = signal
        return signal


# PyQt6 spelling.
pyqtBoundSignal = _Signal


def pyqtSlot(*types, **kwargs):
    def decorate(func):
        return func
    return decorate


# ------------------------------------------------------------------
# Enum values (both PyQt5 unscoped and PyQt6 scoped spellings)
# ------------------------------------------------------------------
class _Enum(object):
    def __init__(self, value, name=""):
        self._value = value
        self._name = name

    def __int__(self):
        return self._value

    def __eq__(self, other):
        if isinstance(other, _Enum):
            return self._value == other._value
        return self._value == other

    def __ne__(self, other):
        return not self.__eq__(other)

    def __or__(self, other):
        return _Enum(self._value | int(other), self._name)

    def __and__(self, other):
        return _Enum(self._value & int(other), self._name)

    def __hash__(self):
        return hash(self._value)

    def __repr__(self):
        return self._name if self._name else str(self._value)

    __str__ = __repr__


def _enum(name, value):
    return _Enum(value, name)


class Qt(object):
    # AlignmentFlag
    AlignLeft = _enum("Qt.AlignLeft", 0x0001)
    AlignRight = _enum("Qt.AlignRight", 0x0002)
    AlignHCenter = _enum("Qt.AlignHCenter", 0x0004)
    AlignJustify = _enum("Qt.AlignJustify", 0x0008)
    AlignTop = _enum("Qt.AlignTop", 0x0020)
    AlignBottom = _enum("Qt.AlignBottom", 0x0040)
    AlignVCenter = _enum("Qt.AlignVCenter", 0x0080)
    AlignCenter = _enum("Qt.AlignCenter", 0x0084)
    AlignBaseline = _enum("Qt.AlignBaseline", 0x0100)
    # Orientation
    Horizontal = _enum("Qt.Horizontal", 1)
    Vertical = _enum("Qt.Vertical", 2)
    # CheckState
    Unchecked = _enum("Qt.Unchecked", 0)
    PartiallyChecked = _enum("Qt.PartiallyChecked", 1)
    Checked = _enum("Qt.Checked", 2)
    # SortOrder
    AscendingOrder = _enum("Qt.AscendingOrder", 0)
    DescendingOrder = _enum("Qt.DescendingOrder", 1)
    # MouseButton
    NoButton = _enum("Qt.NoButton", 0)
    LeftButton = _enum("Qt.LeftButton", 1)
    RightButton = _enum("Qt.RightButton", 2)
    MiddleButton = _enum("Qt.MiddleButton", 4)
    # Key (subset, values follow Qt)
    Key_Escape = _enum("Qt.Key_Escape", 0x01000000)
    Key_Tab = _enum("Qt.Key_Tab", 0x01000001)
    Key_Backtab = _enum("Qt.Key_Backtab", 0x01000002)
    Key_Backspace = _enum("Qt.Key_Backspace", 0x01000003)
    Key_Return = _enum("Qt.Key_Return", 0x01000004)
    Key_Enter = _enum("Qt.Key_Enter", 0x01000005)
    Key_Delete = _enum("Qt.Key_Delete", 0x01000007)
    Key_Home = _enum("Qt.Key_Home", 0x01000010)
    Key_End = _enum("Qt.Key_End", 0x01000011)
    Key_Left = _enum("Qt.Key_Left", 0x01000012)
    Key_Up = _enum("Qt.Key_Up", 0x01000013)
    Key_Right = _enum("Qt.Key_Right", 0x01000014)
    Key_Down = _enum("Qt.Key_Down", 0x01000015)
    Key_Space = _enum("Qt.Key_Space", 0x20)
    # KeyboardModifier
    NoModifier = _enum("Qt.NoModifier", 0)
    ShiftModifier = _enum("Qt.ShiftModifier", 0x02000000)
    ControlModifier = _enum("Qt.ControlModifier", 0x04000000)
    AltModifier = _enum("Qt.AltModifier", 0x08000000)
    MetaModifier = _enum("Qt.MetaModifier", 0x10000000)
    # WindowType
    Widget = _enum("Qt.Widget", 0)
    Window = _enum("Qt.Window", 1)
    Dialog = _enum("Qt.Dialog", 3)
    Popup = _enum("Qt.Popup", 9)
    ToolTip = _enum("Qt.ToolTip", 11)
    FramelessWindowHint = _enum("Qt.FramelessWindowHint", 0x800)
    WindowStaysOnTopHint = _enum("Qt.WindowStaysOnTopHint", 0x40000)
    # WidgetAttribute
    WA_DeleteOnClose = _enum("Qt.WA_DeleteOnClose", 55)
    WA_TranslucentBackground = _enum("Qt.WA_TranslucentBackground", 120)
    # FocusPolicy
    NoFocus = _enum("Qt.NoFocus", 0)
    TabFocus = _enum("Qt.TabFocus", 1)
    ClickFocus = _enum("Qt.ClickFocus", 2)
    StrongFocus = _enum("Qt.StrongFocus", 11)
    # ScrollBarPolicy
    ScrollBarAsNeeded = _enum("Qt.ScrollBarAsNeeded", 0)
    ScrollBarAlwaysOff = _enum("Qt.ScrollBarAlwaysOff", 1)
    ScrollBarAlwaysOn = _enum("Qt.ScrollBarAlwaysOn", 2)
    # TextFormat / misc
    PlainText = _enum("Qt.PlainText", 0)
    RichText = _enum("Qt.RichText", 1)
    AutoText = _enum("Qt.AutoText", 2)
    CaseSensitive = _enum("Qt.CaseSensitive", 1)
    CaseInsensitive = _enum("Qt.CaseInsensitive", 0)
    # ItemFlag
    NoItemFlags = _enum("Qt.NoItemFlags", 0)
    ItemIsSelectable = _enum("Qt.ItemIsSelectable", 1)
    ItemIsEditable = _enum("Qt.ItemIsEditable", 2)
    ItemIsEnabled = _enum("Qt.ItemIsEnabled", 32)
    # ContextMenuPolicy
    NoContextMenu = _enum("Qt.NoContextMenu", 0)
    DefaultContextMenu = _enum("Qt.DefaultContextMenu", 1)
    CustomContextMenu = _enum("Qt.CustomContextMenu", 3)
    # CursorShape
    ArrowCursor = _enum("Qt.ArrowCursor", 0)
    PointingHandCursor = _enum("Qt.PointingHandCursor", 13)
    IBeamCursor = _enum("Qt.IBeamCursor", 4)
    WaitCursor = _enum("Qt.WaitCursor", 3)
    # GlobalColor
    white = _enum("Qt.white", 3)
    black = _enum("Qt.black", 2)
    red = _enum("Qt.red", 7)
    green = _enum("Qt.green", 8)
    blue = _enum("Qt.blue", 9)
    gray = _enum("Qt.gray", 5)
    transparent = _enum("Qt.transparent", 19)
    # ToolBarArea / DockWidgetArea
    LeftToolBarArea = _enum("Qt.LeftToolBarArea", 1)
    RightToolBarArea = _enum("Qt.RightToolBarArea", 2)
    TopToolBarArea = _enum("Qt.TopToolBarArea", 4)
    BottomToolBarArea = _enum("Qt.BottomToolBarArea", 8)
    LeftDockWidgetArea = _enum("Qt.LeftDockWidgetArea", 1)
    RightDockWidgetArea = _enum("Qt.RightDockWidgetArea", 2)
    TopDockWidgetArea = _enum("Qt.TopDockWidgetArea", 4)
    BottomDockWidgetArea = _enum("Qt.BottomDockWidgetArea", 8)
    # AspectRatioMode / TransformationMode
    IgnoreAspectRatio = _enum("Qt.IgnoreAspectRatio", 0)
    KeepAspectRatio = _enum("Qt.KeepAspectRatio", 1)
    SmoothTransformation = _enum("Qt.SmoothTransformation", 1)
    FastTransformation = _enum("Qt.FastTransformation", 0)

    class AlignmentFlag(object):
        AlignLeft = _enum("Qt.AlignLeft", 0x0001)
        AlignRight = _enum("Qt.AlignRight", 0x0002)
        AlignHCenter = _enum("Qt.AlignHCenter", 0x0004)
        AlignJustify = _enum("Qt.AlignJustify", 0x0008)
        AlignTop = _enum("Qt.AlignTop", 0x0020)
        AlignBottom = _enum("Qt.AlignBottom", 0x0040)
        AlignVCenter = _enum("Qt.AlignVCenter", 0x0080)
        AlignCenter = _enum("Qt.AlignCenter", 0x0084)
        AlignBaseline = _enum("Qt.AlignBaseline", 0x0100)

    class Orientation(object):
        Horizontal = _enum("Qt.Horizontal", 1)
        Vertical = _enum("Qt.Vertical", 2)

    class CheckState(object):
        Unchecked = _enum("Qt.Unchecked", 0)
        PartiallyChecked = _enum("Qt.PartiallyChecked", 1)
        Checked = _enum("Qt.Checked", 2)

    class SortOrder(object):
        AscendingOrder = _enum("Qt.AscendingOrder", 0)
        DescendingOrder = _enum("Qt.DescendingOrder", 1)

    class MouseButton(object):
        NoButton = _enum("Qt.NoButton", 0)
        LeftButton = _enum("Qt.LeftButton", 1)
        RightButton = _enum("Qt.RightButton", 2)
        MiddleButton = _enum("Qt.MiddleButton", 4)

    class Key(object):
        Key_Escape = _enum("Qt.Key_Escape", 0x01000000)
        Key_Tab = _enum("Qt.Key_Tab", 0x01000001)
        Key_Backspace = _enum("Qt.Key_Backspace", 0x01000003)
        Key_Return = _enum("Qt.Key_Return", 0x01000004)
        Key_Enter = _enum("Qt.Key_Enter", 0x01000005)
        Key_Delete = _enum("Qt.Key_Delete", 0x01000007)
        Key_Home = _enum("Qt.Key_Home", 0x01000010)
        Key_End = _enum("Qt.Key_End", 0x01000011)
        Key_Left = _enum("Qt.Key_Left", 0x01000012)
        Key_Up = _enum("Qt.Key_Up", 0x01000013)
        Key_Right = _enum("Qt.Key_Right", 0x01000014)
        Key_Down = _enum("Qt.Key_Down", 0x01000015)
        Key_Space = _enum("Qt.Key_Space", 0x20)

    class KeyboardModifier(object):
        NoModifier = _enum("Qt.NoModifier", 0)
        ShiftModifier = _enum("Qt.ShiftModifier", 0x02000000)
        ControlModifier = _enum("Qt.ControlModifier", 0x04000000)
        AltModifier = _enum("Qt.AltModifier", 0x08000000)
        MetaModifier = _enum("Qt.MetaModifier", 0x10000000)

    class WindowType(object):
        Widget = _enum("Qt.Widget", 0)
        Window = _enum("Qt.Window", 1)
        Dialog = _enum("Qt.Dialog", 3)
        Popup = _enum("Qt.Popup", 9)
        ToolTip = _enum("Qt.ToolTip", 11)
        FramelessWindowHint = _enum("Qt.FramelessWindowHint", 0x800)
        WindowStaysOnTopHint = _enum("Qt.WindowStaysOnTopHint", 0x40000)

    class WidgetAttribute(object):
        WA_DeleteOnClose = _enum("Qt.WA_DeleteOnClose", 55)
        WA_TranslucentBackground = _enum("Qt.WA_TranslucentBackground", 120)

    class FocusPolicy(object):
        NoFocus = _enum("Qt.NoFocus", 0)
        TabFocus = _enum("Qt.TabFocus", 1)
        ClickFocus = _enum("Qt.ClickFocus", 2)
        StrongFocus = _enum("Qt.StrongFocus", 11)

    class ScrollBarPolicy(object):
        ScrollBarAsNeeded = _enum("Qt.ScrollBarAsNeeded", 0)
        ScrollBarAlwaysOff = _enum("Qt.ScrollBarAlwaysOff", 1)
        ScrollBarAlwaysOn = _enum("Qt.ScrollBarAlwaysOn", 2)

    class TextFormat(object):
        PlainText = _enum("Qt.PlainText", 0)
        RichText = _enum("Qt.RichText", 1)
        AutoText = _enum("Qt.AutoText", 2)

    class CaseSensitivity(object):
        CaseSensitive = _enum("Qt.CaseSensitive", 1)
        CaseInsensitive = _enum("Qt.CaseInsensitive", 0)

    class ItemFlag(object):
        NoItemFlags = _enum("Qt.NoItemFlags", 0)
        ItemIsSelectable = _enum("Qt.ItemIsSelectable", 1)
        ItemIsEditable = _enum("Qt.ItemIsEditable", 2)
        ItemIsEnabled = _enum("Qt.ItemIsEnabled", 32)

    class ContextMenuPolicy(object):
        NoContextMenu = _enum("Qt.NoContextMenu", 0)
        DefaultContextMenu = _enum("Qt.DefaultContextMenu", 1)
        CustomContextMenu = _enum("Qt.CustomContextMenu", 3)

    class CursorShape(object):
        ArrowCursor = _enum("Qt.ArrowCursor", 0)
        PointingHandCursor = _enum("Qt.PointingHandCursor", 13)
        IBeamCursor = _enum("Qt.IBeamCursor", 4)
        WaitCursor = _enum("Qt.WaitCursor", 3)

    class GlobalColor(object):
        white = _enum("Qt.white", 3)
        black = _enum("Qt.black", 2)
        red = _enum("Qt.red", 7)
        green = _enum("Qt.green", 8)
        blue = _enum("Qt.blue", 9)
        gray = _enum("Qt.gray", 5)
        transparent = _enum("Qt.transparent", 19)

    class ToolBarArea(object):
        LeftToolBarArea = _enum("Qt.LeftToolBarArea", 1)
        RightToolBarArea = _enum("Qt.RightToolBarArea", 2)
        TopToolBarArea = _enum("Qt.TopToolBarArea", 4)
        BottomToolBarArea = _enum("Qt.BottomToolBarArea", 8)

    class DockWidgetArea(object):
        LeftDockWidgetArea = _enum("Qt.LeftDockWidgetArea", 1)
        RightDockWidgetArea = _enum("Qt.RightDockWidgetArea", 2)
        TopDockWidgetArea = _enum("Qt.TopDockWidgetArea", 4)
        BottomDockWidgetArea = _enum("Qt.BottomDockWidgetArea", 8)

    class AspectRatioMode(object):
        IgnoreAspectRatio = _enum("Qt.IgnoreAspectRatio", 0)
        KeepAspectRatio = _enum("Qt.KeepAspectRatio", 1)

    class TransformationMode(object):
        SmoothTransformation = _enum("Qt.SmoothTransformation", 1)
        FastTransformation = _enum("Qt.FastTransformation", 0)


# ------------------------------------------------------------------
# Value types
# ------------------------------------------------------------------
class QSize(object):
    def __init__(self, width=0, height=0):
        self._w = int(width)
        self._h = int(height)

    def width(self):
        return self._w

    def height(self):
        return self._h

    def setWidth(self, width):
        self._w = int(width)

    def setHeight(self, height):
        self._h = int(height)

    def isValid(self):
        return self._w >= 0 and self._h >= 0

    def __eq__(self, other):
        return isinstance(other, QSize) and self._w == other._w \
            and self._h == other._h

    def __repr__(self):
        return "QSize(%d, %d)" % (self._w, self._h)


class QPoint(object):
    def __init__(self, x=0, y=0):
        self._x = int(x)
        self._y = int(y)

    def x(self):
        return self._x

    def y(self):
        return self._y

    def setX(self, x):
        self._x = int(x)

    def setY(self, y):
        self._y = int(y)

    def __eq__(self, other):
        return isinstance(other, QPoint) and self._x == other._x \
            and self._y == other._y

    def __repr__(self):
        return "QPoint(%d, %d)" % (self._x, self._y)


class QRect(object):
    def __init__(self, x=0, y=0, width=0, height=0):
        if isinstance(x, QPoint):
            self._x = x.x()
            self._y = x.y()
            self._w = y.width() if isinstance(y, QSize) else int(y)
            self._h = y.height() if isinstance(y, QSize) else int(width)
        else:
            self._x = int(x)
            self._y = int(y)
            self._w = int(width)
            self._h = int(height)

    def x(self):
        return self._x

    def y(self):
        return self._y

    def width(self):
        return self._w

    def height(self):
        return self._h

    def left(self):
        return self._x

    def top(self):
        return self._y

    def right(self):
        return self._x + self._w - 1

    def bottom(self):
        return self._y + self._h - 1

    def center(self):
        return QPoint(self._x + self._w // 2, self._y + self._h // 2)

    def contains(self, point):
        return self._x <= point.x() < self._x + self._w and \
            self._y <= point.y() < self._y + self._h

    def __repr__(self):
        return "QRect(%d, %d, %d, %d)" % (self._x, self._y, self._w, self._h)


_NAMED_COLORS = {
    "white": (255, 255, 255), "black": (0, 0, 0), "red": (255, 0, 0),
    "green": (0, 128, 0), "blue": (0, 0, 255), "gray": (128, 128, 128),
    "grey": (128, 128, 128), "yellow": (255, 255, 0),
    "cyan": (0, 255, 255), "magenta": (255, 0, 255),
    "orange": (255, 165, 0), "purple": (128, 0, 128),
    "transparent": (0, 0, 0),
}


class QColor(object):
    def __init__(self, *args):
        self._r = 0
        self._g = 0
        self._b = 0
        self._a = 255
        self._valid = True
        if len(args) == 1:
            value = args[0]
            if isinstance(value, QColor):
                self._r, self._g, self._b, self._a = \
                    value._r, value._g, value._b, value._a
            elif isinstance(value, str):
                self.setNamedColor(value)
            elif isinstance(value, _Enum):
                names = {3: "white", 2: "black", 7: "red", 8: "green",
                         9: "blue", 5: "gray"}
                self.setNamedColor(names.get(int(value), "black"))
            else:
                packed = int(value)
                self._r = (packed >> 16) & 255
                self._g = (packed >> 8) & 255
                self._b = packed & 255
        elif len(args) >= 3:
            self._r = int(args[0])
            self._g = int(args[1])
            self._b = int(args[2])
            if len(args) > 3:
                self._a = int(args[3])

    def setNamedColor(self, name):
        text = str(name).strip().lower()
        if text.startswith("#") and len(text) == 7:
            self._r = int(text[1:3], 16)
            self._g = int(text[3:5], 16)
            self._b = int(text[5:7], 16)
            self._valid = True
        elif text in _NAMED_COLORS:
            self._r, self._g, self._b = _NAMED_COLORS[text]
            self._valid = True
        else:
            self._valid = False

    def red(self):
        return self._r

    def green(self):
        return self._g

    def blue(self):
        return self._b

    def alpha(self):
        return self._a

    def isValid(self):
        return self._valid

    def name(self):
        return "#%02x%02x%02x" % (self._r, self._g, self._b)

    def __repr__(self):
        return "QColor(%s)" % self.name()


class QFont(object):
    Bold = _enum("QFont.Bold", 75)
    Normal = _enum("QFont.Normal", 50)
    Light = _enum("QFont.Light", 25)

    class Weight(object):
        Bold = _enum("QFont.Bold", 75)
        Normal = _enum("QFont.Normal", 50)
        Light = _enum("QFont.Light", 25)

    def __init__(self, family="", point_size=-1, weight=-1, italic=False):
        self._family = str(family)
        self._size = int(point_size)
        self._weight = weight
        self._italic = bool(italic)
        self._bold = int(weight) >= 75 if isinstance(weight, _Enum) \
            else weight >= 75

    def family(self):
        return self._family

    def setFamily(self, family):
        self._family = str(family)

    def pointSize(self):
        return self._size

    def setPointSize(self, size):
        self._size = int(size)

    def setPixelSize(self, size):
        self._size = int(size)

    def pixelSize(self):
        return self._size

    def bold(self):
        return self._bold

    def setBold(self, bold):
        self._bold = bool(bold)

    def italic(self):
        return self._italic

    def setItalic(self, italic):
        self._italic = bool(italic)


class QIcon(object):
    def __init__(self, path=""):
        self._path = str(path) if path else ""

    def isNull(self):
        return not self._path


class QPixmap(object):
    def __init__(self, *args):
        self._w = 0
        self._h = 0
        self._path = ""
        if len(args) == 1 and isinstance(args[0], str):
            self._path = args[0]
        elif len(args) == 2:
            self._w = int(args[0])
            self._h = int(args[1])
        elif len(args) == 1 and isinstance(args[0], QSize):
            self._w = args[0].width()
            self._h = args[0].height()

    def width(self):
        return self._w

    def height(self):
        return self._h

    def size(self):
        return QSize(self._w, self._h)

    def isNull(self):
        return self._w == 0 and self._h == 0 and not self._path

    def fill(self, color=None):
        pass

    def scaled(self, *args, **kwargs):
        if len(args) >= 2:
            return QPixmap(int(args[0]), int(args[1]))
        if args and isinstance(args[0], QSize):
            return QPixmap(args[0].width(), args[0].height())
        return QPixmap(self._w, self._h)

    def save(self, path, format=None):
        return False


class QBrush(object):
    def __init__(self, color=None):
        self._color = color if isinstance(color, QColor) else QColor(color) \
            if color is not None else QColor()

    def color(self):
        return self._color


class QPen(object):
    def __init__(self, *args):
        self._color = QColor()
        self._width = 1
        for arg in args:
            if isinstance(arg, QColor):
                self._color = arg
            elif isinstance(arg, int):
                self._width = arg

    def color(self):
        return self._color

    def setColor(self, color):
        self._color = color if isinstance(color, QColor) else QColor(color)

    def width(self):
        return self._width

    def setWidth(self, width):
        self._width = int(width)


class QPalette(object):
    Window = _enum("QPalette.Window", 10)
    WindowText = _enum("QPalette.WindowText", 0)
    Base = _enum("QPalette.Base", 9)
    Text = _enum("QPalette.Text", 6)
    Button = _enum("QPalette.Button", 1)
    ButtonText = _enum("QPalette.ButtonText", 8)
    Highlight = _enum("QPalette.Highlight", 12)

    class ColorRole(object):
        Window = _enum("QPalette.Window", 10)
        WindowText = _enum("QPalette.WindowText", 0)
        Base = _enum("QPalette.Base", 9)
        Text = _enum("QPalette.Text", 6)
        Button = _enum("QPalette.Button", 1)
        ButtonText = _enum("QPalette.ButtonText", 8)
        Highlight = _enum("QPalette.Highlight", 12)

    def __init__(self):
        self._colors = {}

    def setColor(self, role, color):
        self._colors[int(role)] = color if isinstance(color, QColor) \
            else QColor(color)

    def color(self, role):
        return self._colors.get(int(role), QColor())


class QCursor(object):
    def __init__(self, shape=None):
        self._shape = shape

    @staticmethod
    def pos():
        return QPoint(0, 0)


class QKeySequence(object):
    def __init__(self, text=""):
        self._text = str(text)

    def toString(self):
        return self._text

    def __str__(self):
        return self._text


class QUrl(object):
    def __init__(self, url=""):
        self._url = str(url)

    @staticmethod
    def fromLocalFile(path):
        return QUrl("file://" + str(path))

    def toLocalFile(self):
        if self._url.startswith("file://"):
            return self._url[7:]
        return self._url

    def toString(self):
        return self._url

    def isValid(self):
        return bool(self._url)


class QDate(object):
    def __init__(self, year=2000, month=1, day=1):
        self._y = int(year)
        self._m = int(month)
        self._d = int(day)

    @staticmethod
    def currentDate():
        now = time.localtime()
        return QDate(now[0], now[1], now[2])

    def year(self):
        return self._y

    def month(self):
        return self._m

    def day(self):
        return self._d

    def toString(self, format=None):
        return "%04d-%02d-%02d" % (self._y, self._m, self._d)


class QTime(object):
    def __init__(self, hour=0, minute=0, second=0):
        self._h = int(hour)
        self._m = int(minute)
        self._s = int(second)

    @staticmethod
    def currentTime():
        now = time.localtime()
        return QTime(now[3], now[4], now[5])

    def hour(self):
        return self._h

    def minute(self):
        return self._m

    def second(self):
        return self._s

    def toString(self, format=None):
        return "%02d:%02d:%02d" % (self._h, self._m, self._s)


class QDateTime(object):
    def __init__(self, date=None, time_value=None):
        self._date = date if date is not None else QDate()
        self._time = time_value if time_value is not None else QTime()

    @staticmethod
    def currentDateTime():
        return QDateTime(QDate.currentDate(), QTime.currentTime())

    def date(self):
        return self._date

    def time(self):
        return self._time

    def toString(self, format=None):
        return self._date.toString() + " " + self._time.toString()

    def toSecsSinceEpoch(self):
        return int(time.time())


# ------------------------------------------------------------------
# QObject / events / timers / settings
# ------------------------------------------------------------------
class QObject(object):
    destroyed = pyqtSignal(object)

    def __init__(self, parent=None):
        self._parent = parent
        self._object_name = ""
        self._signals_blocked = False
        self._children = []
        if parent is not None and hasattr(parent, "_children"):
            parent._children.append(self)

    def parent(self):
        return self._parent

    def setParent(self, parent):
        self._parent = parent

    def objectName(self):
        return self._object_name

    def setObjectName(self, name):
        self._object_name = str(name)
        # #objectName style-sheet rules may start or stop matching
        # this widget (and descendant rules below it).
        refresh = getattr(self, "_stylesheet_refresh", None)
        if refresh is not None:
            try:
                refresh()
            except Exception:
                pass

    def blockSignals(self, block):
        old = self._signals_blocked
        self._signals_blocked = bool(block)
        return old

    def signalsBlocked(self):
        return self._signals_blocked

    def findChild(self, kind, name=""):
        for child in self._children:
            if isinstance(child, kind) and \
                    (not name or child.objectName() == name):
                return child
            found = child.findChild(kind, name) \
                if hasattr(child, "findChild") else None
            if found is not None:
                return found
        return None

    def findChildren(self, kind, name=""):
        out = []
        for child in self._children:
            if isinstance(child, kind) and \
                    (not name or child.objectName() == name):
                out.append(child)
            if hasattr(child, "findChildren"):
                out.extend(child.findChildren(kind, name))
        return out

    def deleteLater(self):
        _qt_unregister_widget(self)
        widget = getattr(self, "_w", None)
        if widget is not None:
            try:
                widget.destroy()
            except Exception:
                pass


class QEvent(object):
    None_ = _enum("QEvent.None", 0)
    Timer = _enum("QEvent.Timer", 1)
    MouseButtonPress = _enum("QEvent.MouseButtonPress", 2)
    MouseButtonRelease = _enum("QEvent.MouseButtonRelease", 3)
    MouseMove = _enum("QEvent.MouseMove", 5)
    KeyPress = _enum("QEvent.KeyPress", 6)
    KeyRelease = _enum("QEvent.KeyRelease", 7)
    Paint = _enum("QEvent.Paint", 12)
    Resize = _enum("QEvent.Resize", 14)
    Close = _enum("QEvent.Close", 19)
    Show = _enum("QEvent.Show", 17)
    Hide = _enum("QEvent.Hide", 18)

    class Type(object):
        None_ = _enum("QEvent.None", 0)
        Timer = _enum("QEvent.Timer", 1)
        MouseButtonPress = _enum("QEvent.MouseButtonPress", 2)
        MouseButtonRelease = _enum("QEvent.MouseButtonRelease", 3)
        MouseMove = _enum("QEvent.MouseMove", 5)
        KeyPress = _enum("QEvent.KeyPress", 6)
        KeyRelease = _enum("QEvent.KeyRelease", 7)
        Paint = _enum("QEvent.Paint", 12)
        Resize = _enum("QEvent.Resize", 14)
        Close = _enum("QEvent.Close", 19)
        Show = _enum("QEvent.Show", 17)
        Hide = _enum("QEvent.Hide", 18)

    def __init__(self, kind=None):
        self._type = kind
        self._accepted = True

    def type(self):
        return self._type

    def accept(self):
        self._accepted = True

    def ignore(self):
        self._accepted = False

    def isAccepted(self):
        return self._accepted

    def setAccepted(self, accepted):
        self._accepted = bool(accepted)


class QCloseEvent(QEvent):
    def __init__(self):
        QEvent.__init__(self, QEvent.Close)


class QMouseEvent(QEvent):
    def __init__(self, x=0, y=0, button=None):
        QEvent.__init__(self, QEvent.MouseButtonPress)
        self._pos = QPoint(x, y)
        self._button = button if button is not None else Qt.LeftButton

    def pos(self):
        return self._pos

    def position(self):
        return self._pos

    def x(self):
        return self._pos.x()

    def y(self):
        return self._pos.y()

    def button(self):
        return self._button

    def buttons(self):
        return self._button


class QKeyEvent(QEvent):
    def __init__(self, key=0, text=""):
        QEvent.__init__(self, QEvent.KeyPress)
        self._key = key
        self._text = text

    def key(self):
        return self._key

    def text(self):
        return self._text

    def modifiers(self):
        return Qt.NoModifier


class QResizeEvent(QEvent):
    def __init__(self, size=None, old_size=None):
        QEvent.__init__(self, QEvent.Resize)
        self._size = size if size is not None else QSize()
        self._old = old_size if old_size is not None else QSize()

    def size(self):
        return self._size

    def oldSize(self):
        return self._old


class QPaintEvent(QEvent):
    def __init__(self, rect=None):
        QEvent.__init__(self, QEvent.Paint)
        self._rect = rect if rect is not None else QRect()

    def rect(self):
        return self._rect


class QTimer(QObject):
    timeout = pyqtSignal()

    def __init__(self, parent=None):
        QObject.__init__(self, parent)
        self._interval = 1000
        self._single = False
        self._active = False
        self._after_id = None

    def setInterval(self, msec):
        self._interval = int(msec)

    def interval(self):
        return self._interval

    def setSingleShot(self, single):
        self._single = bool(single)

    def isSingleShot(self):
        return self._single

    def isActive(self):
        return self._active

    def start(self, msec=None):
        if msec is not None:
            self._interval = int(msec)
        self.stop()
        self._active = True
        self._schedule()

    def stop(self):
        self._active = False
        if self._after_id is not None and _qt_root is not None:
            try:
                _qt_root.after_cancel(self._after_id)
            except Exception:
                pass
            self._after_id = None

    def _schedule(self):
        if not self._active or _qt_root is None:
            return
        self._after_id = _qt_root.after(self._interval, self._fire)

    def _fire(self):
        self._after_id = None
        if not self._active:
            return
        if self._single:
            self._active = False
        self.timeout.emit()
        if self._active and not self._single:
            self._schedule()

    @staticmethod
    def singleShot(msec, slot):
        timer = QTimer()
        timer.setSingleShot(True)
        timer.timeout.connect(slot)
        timer.start(int(msec))
        return timer


class QSettings(object):
    IniFormat = _enum("QSettings.IniFormat", 1)
    NativeFormat = _enum("QSettings.NativeFormat", 0)
    UserScope = _enum("QSettings.UserScope", 1)

    class Format(object):
        IniFormat = _enum("QSettings.IniFormat", 1)
        NativeFormat = _enum("QSettings.NativeFormat", 0)

    class Scope(object):
        UserScope = _enum("QSettings.UserScope", 1)

    def __init__(self, *args):
        self._path = "/tmp/sagami-pyqt-settings.ini"
        self._values = {}
        if args and isinstance(args[0], str) and args[0].endswith(".ini"):
            self._path = args[0]
        elif len(args) >= 2:
            self._path = "/tmp/%s-%s.ini" % (str(args[0]), str(args[1]))
        self._load()

    def _load(self):
        try:
            handle = open(self._path, "r")
            for line in handle.read().split("\n"):
                if "=" in line:
                    key, value = line.split("=", 1)
                    self._values[key.strip()] = value.strip()
            handle.close()
        except Exception:
            pass

    def setValue(self, key, value):
        self._values[str(key)] = str(value)

    def value(self, key, default=None, type=None):
        raw = self._values.get(str(key))
        if raw is None:
            return default
        if type is int:
            try:
                return int(raw)
            except Exception:
                return default
        if type is float:
            try:
                return float(raw)
            except Exception:
                return default
        if type is bool:
            return raw.lower() in ("true", "1", "yes")
        return raw

    def contains(self, key):
        return str(key) in self._values

    def remove(self, key):
        if str(key) in self._values:
            del self._values[str(key)]

    def sync(self):
        try:
            handle = open(self._path, "w")
            for key in self._values:
                handle.write(key + "=" + self._values[key] + "\n")
            handle.close()
        except Exception:
            pass

    def fileName(self):
        return self._path


class QThread(QObject):
    started = pyqtSignal()
    finished = pyqtSignal()

    def __init__(self, parent=None):
        QObject.__init__(self, parent)
        self._running = False

    def run(self):
        pass

    def start(self):
        # No real threads in the subset: run synchronously and say so
        # in the README rather than pretending to be concurrent.
        self._running = True
        self.started.emit()
        self.run()
        self._running = False
        self.finished.emit()

    def isRunning(self):
        return self._running

    def wait(self, msec=None):
        return True

    def quit(self):
        self._running = False

    @staticmethod
    def msleep(msec):
        time.sleep(int(msec) / 1000.0)

    @staticmethod
    def sleep(seconds):
        time.sleep(float(seconds))


class QCoreApplication(QObject):
    def __init__(self, argv=None):
        global _qt_app, _qt_root
        QObject.__init__(self, None)
        self._argv = list(argv) if argv else []
        if _qt_root is None:
            _qt_root = tk.Tk()
            _qt_root.title("SagamiOS")
            _qt_root.geometry("640x480")
        _qt_app = self
        self._app_name = ""
        self._org_name = ""
        self._stylesheet = ""

    @staticmethod
    def instance():
        return _qt_app

    @staticmethod
    def arguments():
        return list(_qt_app._argv) if _qt_app is not None else []

    def exec(self):
        _root().mainloop()
        return 0

    exec_ = exec

    def quit(self):
        if _qt_root is not None:
            try:
                _qt_root.destroy()
            except Exception:
                pass

    def exit(self, code=0):
        self.quit()

    @staticmethod
    def processEvents():
        if _qt_root is not None:
            _qt_root.update()

    @staticmethod
    def sendPostedEvents():
        QCoreApplication.processEvents()

    def setApplicationName(self, name):
        self._app_name = str(name)

    def applicationName(self):
        return self._app_name

    def setOrganizationName(self, name):
        self._org_name = str(name)

    def organizationName(self):
        return self._org_name

    def setStyleSheet(self, sheet):
        self._stylesheet = str(sheet)

    def styleSheet(self):
        return self._stylesheet

    def setStyle(self, style):
        self._style = str(style)


class QGuiApplication(QCoreApplication):
    def setStyleSheet(self, sheet):
        QCoreApplication.setStyleSheet(self, sheet)
        # The rules apply to every widget that already exists and
        # to widgets created later (pyqt_widgets.py installs the
        # applier; it also recolours the root window from a bare /
        # universal / QWidget background rule).
        if _stylesheet_apply_app is not None:
            _stylesheet_apply_app(str(sheet))
        elif _qt_root is not None:
            text = str(sheet)
            marker = "background-color:"
            index = text.find(marker)
            if index >= 0:
                rest = text[index + len(marker):].strip()
                color = rest.split(";")[0].split("}")[0].strip()
                try:
                    _qt_root.config(bg=color)
                except Exception:
                    pass


class QApplication(QGuiApplication):

    @staticmethod
    def primaryScreen():
        return QScreen()

    @staticmethod
    def screens():
        return [QScreen()]

    @staticmethod
    def desktop():
        return QScreen()

    @staticmethod
    def clipboard():
        return QClipboard()

    @staticmethod
    def activeWindow():
        return None

    @staticmethod
    def focusWidget():
        return None

    @staticmethod
    def setQuitOnLastWindowClosed(quit):
        pass


class QScreen(object):
    def size(self):
        root = _root()
        return QSize(root.winfo_screenwidth(), root.winfo_screenheight())

    def geometry(self):
        size = self.size()
        return QRect(0, 0, size.width(), size.height())

    def availableGeometry(self):
        return self.geometry()


class QClipboard(object):
    def __init__(self):
        self._text = ""

    def text(self):
        return self._text

    def setText(self, text):
        self._text = str(text)
        if _qt_root is not None:
            try:
                _qt_root.clipboard_clear()
                _qt_root.clipboard_append(self._text)
            except Exception:
                pass


class QEventLoop(QObject):
    def __init__(self, parent=None):
        QObject.__init__(self, parent)
        self._running = False

    def exec(self):
        self._running = True
        while self._running and _qt_root is not None:
            try:
                _qt_root.update()
            except Exception:
                break
            time.sleep(0.016)
        return 0

    exec_ = exec

    def quit(self):
        self._running = False

    def exit(self, code=0):
        self._running = False


def qApp():
    return _qt_app
