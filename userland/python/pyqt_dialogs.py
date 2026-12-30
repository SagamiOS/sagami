# PyQt-compatible main window, menus, dialogs and painting
# (see pyqt_core.py header). Concatenated after pyqt_widgets.py.


class QAction(QObject):
    triggered = pyqtSignal(bool)
    toggled = pyqtSignal(bool)
    changed = pyqtSignal()

    def __init__(self, text="", parent=None):
        if isinstance(text, QIcon):
            text = parent if isinstance(parent, str) else ""
            parent = None
        if isinstance(text, QObject):
            parent = text
            text = ""
        QObject.__init__(self, parent if isinstance(parent, QObject)
                         else None)
        self._text = str(text).replace("&", "")
        self._checked = False
        self._checkable = False
        self._enabled = True
        self._shortcut = ""
        self._tooltip = ""

    def setText(self, text):
        self._text = str(text).replace("&", "")
        self.changed.emit()

    def text(self):
        return self._text

    def setCheckable(self, checkable):
        self._checkable = bool(checkable)

    def isCheckable(self):
        return self._checkable

    def setChecked(self, checked):
        self._checked = bool(checked)
        self.toggled.emit(self._checked)

    def isChecked(self):
        return self._checked

    def setEnabled(self, enabled):
        self._enabled = bool(enabled)

    def isEnabled(self):
        return self._enabled

    def setShortcut(self, shortcut):
        self._shortcut = str(shortcut)
        # Bind Ctrl+X style shortcuts on the root window.
        text = self._shortcut.lower()
        if _qt_root is not None and text.startswith("ctrl+") \
                and len(text) == 6:
            try:
                _qt_root.bind_all("<Control-%s>" % text[5],
                                  lambda event: self.trigger())
            except Exception:
                pass

    def shortcut(self):
        return QKeySequence(self._shortcut)

    def setToolTip(self, text):
        self._tooltip = str(text)

    def setStatusTip(self, text):
        self._status_tip = str(text)

    def setIcon(self, icon):
        self._icon = icon

    def trigger(self):
        if self._checkable:
            self._checked = not self._checked
            self.toggled.emit(self._checked)
        self.triggered.emit(self._checked)

    def setData(self, data):
        self._data = data

    def data(self):
        return getattr(self, "_data", None)


class QMenu(QWidget):
    triggered = pyqtSignal(object)
    aboutToShow = pyqtSignal()

    def __init__(self, title="", parent=None):
        if isinstance(title, QWidget):
            parent = title
            title = ""
        self._title = str(title).replace("&", "")
        self._actions = []
        self._tk_menu = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        # A QMenu is not a visible widget; keep an unmapped frame as
        # the placeholder and build the real tk.Menu lazily so it can
        # attach to the right window.
        return tk.Frame(_parent_tk(parent))

    def _menu(self):
        if self._tk_menu is None:
            self._tk_menu = tk.Menu(_root(), tearoff=0)
        return self._tk_menu

    def setTitle(self, title):
        self._title = str(title).replace("&", "")

    def title(self):
        return self._title

    def addAction(self, action, slot=None):
        if isinstance(action, str):
            action = QAction(action, self)
            if slot is not None:
                action.triggered.connect(slot)
        self._actions.append(action)
        menu = self._menu()
        menu.add_command(label=action.text(),
                         command=lambda a=action: self._fire(a))
        return action

    def _fire(self, action):
        self.triggered.emit(action)
        action.trigger()

    def addMenu(self, title):
        if isinstance(title, QMenu):
            submenu = title
        else:
            submenu = QMenu(str(title), self)
        self._menu().add_cascade(label=submenu.title(),
                                 menu=submenu._menu())
        return submenu

    def addSeparator(self):
        self._menu().add_separator()
        return QAction("", self)

    def addActions(self, actions):
        for action in actions:
            self.addAction(action)

    def actions(self):
        return list(self._actions)

    def clear(self):
        self._actions = []
        self._tk_menu = None

    def exec(self, pos=None):
        self.aboutToShow.emit()
        x = pos.x() if isinstance(pos, QPoint) else 80
        y = pos.y() if isinstance(pos, QPoint) else 80
        try:
            self._menu().post(x, y)
        except Exception:
            pass
        return None

    exec_ = exec

    def popup(self, pos=None):
        return self.exec(pos)


class QMenuBar(QWidget):
    def __init__(self, parent=None):
        self._menus = []
        self._tk_menu = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.Frame(_parent_tk(parent))

    def _menu(self):
        if self._tk_menu is None:
            self._tk_menu = tk.Menu(_root(), tearoff=0)
            _root().config(menu=self._tk_menu)
        return self._tk_menu

    def addMenu(self, title):
        if isinstance(title, QMenu):
            menu = title
        else:
            menu = QMenu(str(title), self)
        self._menus.append(menu)
        self._menu().add_cascade(label=menu.title(), menu=menu._menu())
        return menu

    def addAction(self, action, slot=None):
        if isinstance(action, str):
            action = QAction(action, self)
            if slot is not None:
                action.triggered.connect(slot)
        self._menu().add_command(label=action.text(),
                                 command=action.trigger)
        return action

    def addSeparator(self):
        self._menu().add_separator()

    def setNativeMenuBar(self, native):
        pass


class QToolBar(QWidget):
    def __init__(self, title="", parent=None):
        if isinstance(title, QWidget):
            parent = title
            title = ""
        self._title = str(title)
        QWidget.__init__(self, parent)

    def addAction(self, action, slot=None):
        if isinstance(action, str):
            action = QAction(action, self)
            if slot is not None:
                action.triggered.connect(slot)
        button = tk.Button(self._w, text=action.text(), relief="qtflat",
                           command=action.trigger)
        button.pack(side="left", padx=2, pady=2)
        return action

    def addWidget(self, widget):
        widget._w.pack(in_=self._w, side="left", padx=2, pady=2)
        widget._managed = True
        widget._visible = True
        return widget

    def addSeparator(self):
        separator = tk.Frame(self._w, width=2)
        separator.pack(side="left", fill="y", padx=4)

    def setMovable(self, movable):
        self._movable = bool(movable)

    def setIconSize(self, size):
        self._icon_size = size


class QStatusBar(QWidget):
    messageChanged = pyqtSignal(str)

    def __init__(self, parent=None):
        self._message = ""
        self._label = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._label = tk.Label(frame, text="", anchor="w")
        self._label.pack(side="left", fill="x", expand=True)
        return frame

    def showMessage(self, message, timeout=0):
        self._message = str(message)
        self._label.config(text=self._message)
        self.messageChanged.emit(self._message)
        if timeout:
            QTimer.singleShot(int(timeout), self.clearMessage)

    def clearMessage(self):
        self.showMessage("")

    def currentMessage(self):
        return self._message

    def addWidget(self, widget, stretch=0):
        widget._w.pack(in_=self._w, side="left", padx=4)
        widget._managed = True
        widget._visible = True

    def addPermanentWidget(self, widget, stretch=0):
        widget._w.pack(in_=self._w, side="right", padx=4)
        widget._managed = True
        widget._visible = True

    def setSizeGripEnabled(self, enabled):
        pass


class QDockWidget(QWidget):
    visibilityChanged = pyqtSignal(bool)

    def __init__(self, title="", parent=None):
        if isinstance(title, QWidget):
            parent = title
            title = ""
        self._title = str(title)
        self._content = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.LabelFrame(_parent_tk(parent), text=self._title)

    def setWidget(self, widget):
        self._content = widget
        widget._w.pack(in_=self._w, fill="both", expand=True)
        widget._managed = True
        widget._visible = True

    def widget(self):
        return self._content

    def setWindowTitle(self, title):
        self._title = str(title)
        self._w.config(text=self._title)


class QMainWindow(QWidget):
    def __init__(self, parent=None, flags=None):
        self._central = None
        self._menu_bar = None
        self._status_bar = None
        self._toolbars = []
        self._docks = []
        QWidget.__init__(self, parent, flags)
        self._is_window = True
        self._geometry = (0, 0, 640, 480)
        _root().geometry("640x480")

    def setCentralWidget(self, widget):
        self._central = widget
        widget._w.pack(in_=self._w, fill="both", expand=True)
        widget._managed = True
        widget._visible = True

    def centralWidget(self):
        return self._central

    def menuBar(self):
        if self._menu_bar is None:
            self._menu_bar = QMenuBar(self)
            self._menu_bar._menu()
        return self._menu_bar

    def setMenuBar(self, menu_bar):
        self._menu_bar = menu_bar
        menu_bar._menu()

    def statusBar(self):
        if self._status_bar is None:
            self._status_bar = QStatusBar(self)
            self._status_bar._w.pack(in_=self._w, side="bottom", fill="x")
            self._status_bar._managed = True
            self._status_bar._visible = True
        return self._status_bar

    def setStatusBar(self, status_bar):
        self._status_bar = status_bar
        status_bar._w.pack(in_=self._w, side="bottom", fill="x")
        status_bar._managed = True
        status_bar._visible = True

    def addToolBar(self, area_or_toolbar, toolbar=None):
        if toolbar is None:
            toolbar = area_or_toolbar
            area = Qt.TopToolBarArea
        else:
            area = area_or_toolbar
        if isinstance(toolbar, str):
            toolbar = QToolBar(toolbar, self)
        side = "top"
        if int(area) == 8:
            side = "bottom"
        elif int(area) == 1:
            side = "left"
        elif int(area) == 2:
            side = "right"
        toolbar._w.pack(in_=self._w, side=side, fill="x" if side in ("top", "bottom")
                        else "y")
        toolbar._managed = True
        toolbar._visible = True
        self._toolbars.append(toolbar)
        return toolbar

    def addDockWidget(self, area, dock):
        side = "left" if int(area) == 1 else \
            "right" if int(area) == 2 else \
            "top" if int(area) == 4 else "bottom"
        dock._w.pack(in_=self._w, side=side, fill="y" if side in ("left", "right")
                     else "x")
        dock._managed = True
        dock._visible = True
        self._docks.append(dock)

    def setUnifiedTitleAndToolBarOnMac(self, unified):
        pass

    def saveState(self):
        return b""

    def restoreState(self, state):
        return True

    def saveGeometry(self):
        return b""

    def restoreGeometry(self, geometry):
        return True


class QDialog(QWidget):
    Accepted = _enum("QDialog.Accepted", 1)
    Rejected = _enum("QDialog.Rejected", 0)
    accepted = pyqtSignal()
    rejected = pyqtSignal()
    finished = pyqtSignal(int)

    class DialogCode(object):
        Accepted = _enum("QDialog.Accepted", 1)
        Rejected = _enum("QDialog.Rejected", 0)

    def __init__(self, parent=None, flags=None):
        self._result = 0
        self._modal_done = False
        QWidget.__init__(self, parent, flags)
        self._is_window = True
        # Dialogs are real child windows inside the client frame.
        self._window = tk.Toplevel(_root())
        self._window.title(self._title or "Dialog")
        self._window.withdraw()
        # Reparent the content frame visually by packing it into the
        # toplevel is not possible across masters in tkinter, so the
        # content frame was created under the root; instead build the
        # dialog body directly in the toplevel.
        self._body = tk.Frame(self._window)
        self._body.pack(fill="both", expand=True)
        self._w = self._body

    def setWindowTitle(self, title):
        self._title = str(title)
        if self._window is not None:
            self._window.title(self._title)

    def setLayout(self, layout):
        self._layout = layout
        layout._set_container(self._body)
        return layout

    def show(self):
        self._window.deiconify()
        self._visible = True
        self.showEvent(QEvent(QEvent.Show))
        if _qt_root is not None:
            try:
                _qt_root.update_idletasks()
            except Exception:
                pass

    def hide(self):
        self._window.withdraw()
        self._visible = False

    def exec(self):
        self._modal_done = False
        self.show()
        while not self._modal_done:
            try:
                _root().update()
            except Exception:
                break
            time.sleep(0.016)
        return self._result

    exec_ = exec

    def open(self):
        self.show()

    def accept(self):
        self._result = 1
        self._modal_done = True
        self.accepted.emit()
        self.finished.emit(1)
        self.hide()

    def reject(self):
        self._result = 0
        self._modal_done = True
        self.rejected.emit()
        self.finished.emit(0)
        self.hide()

    def done(self, result):
        self._result = int(result)
        self._modal_done = True
        self.finished.emit(int(result))
        self.hide()

    def result(self):
        return self._result

    def setResult(self, result):
        self._result = int(result)

    def setModal(self, modal):
        self._modal = bool(modal)

    def isModal(self):
        return getattr(self, "_modal", False)

    def close(self):
        self.reject()
        return True


class QDialogButtonBox(QWidget):
    accepted = pyqtSignal()
    rejected = pyqtSignal()
    clicked = pyqtSignal(object)

    Ok = _enum("QDialogButtonBox.Ok", 0x00000400)
    Cancel = _enum("QDialogButtonBox.Cancel", 0x00400000)
    Yes = _enum("QDialogButtonBox.Yes", 0x00004000)
    No = _enum("QDialogButtonBox.No", 0x00010000)
    Save = _enum("QDialogButtonBox.Save", 0x00000800)
    Close = _enum("QDialogButtonBox.Close", 0x00200000)
    Apply = _enum("QDialogButtonBox.Apply", 0x02000000)
    Reset = _enum("QDialogButtonBox.Reset", 0x04000000)

    class StandardButton(object):
        Ok = _enum("QDialogButtonBox.Ok", 0x00000400)
        Cancel = _enum("QDialogButtonBox.Cancel", 0x00400000)
        Yes = _enum("QDialogButtonBox.Yes", 0x00004000)
        No = _enum("QDialogButtonBox.No", 0x00010000)
        Save = _enum("QDialogButtonBox.Save", 0x00000800)
        Close = _enum("QDialogButtonBox.Close", 0x00200000)
        Apply = _enum("QDialogButtonBox.Apply", 0x02000000)
        Reset = _enum("QDialogButtonBox.Reset", 0x04000000)

    def __init__(self, buttons=None, parent=None):
        if isinstance(buttons, QWidget):
            parent = buttons
            buttons = None
        QWidget.__init__(self, parent)
        self._buttons = {}
        if buttons is not None:
            self.setStandardButtons(buttons)

    def setStandardButtons(self, buttons):
        value = int(buttons)
        names = [(0x00000400, "OK", True), (0x00400000, "Cancel", False),
                 (0x00004000, "Yes", True), (0x00010000, "No", False),
                 (0x00000800, "Save", True), (0x00200000, "Close", False),
                 (0x02000000, "Apply", True)]
        for flag, label, accept in names:
            if value & flag:
                self._add(label, accept)

    def _add(self, label, accept):
        button = QPushButton(label)
        button._w.pack(in_=self._w, side="right", padx=4, pady=4)
        button._managed = True
        button._visible = True
        button.clicked.connect(
            lambda checked=False, a=accept, b=button:
            self._on_click(a, b))
        self._buttons[label] = button
        return button

    def _on_click(self, accept, button):
        self.clicked.emit(button)
        if accept:
            self.accepted.emit()
        else:
            self.rejected.emit()

    def addButton(self, button_or_text, role=None):
        if isinstance(button_or_text, str):
            button = QPushButton(button_or_text)
        else:
            button = button_or_text
        button._w.pack(in_=self._w, side="right", padx=4, pady=4)
        button._managed = True
        button._visible = True
        return button

    def button(self, standard):
        names = {0x00000400: "OK", 0x00400000: "Cancel",
                 0x00004000: "Yes", 0x00010000: "No"}
        return self._buttons.get(names.get(int(standard), ""))


class QMessageBox(QDialog):
    NoButton = _enum("QMessageBox.NoButton", 0)
    Ok = _enum("QMessageBox.Ok", 0x00000400)
    Cancel = _enum("QMessageBox.Cancel", 0x00400000)
    Yes = _enum("QMessageBox.Yes", 0x00004000)
    No = _enum("QMessageBox.No", 0x00010000)
    Save = _enum("QMessageBox.Save", 0x00000800)
    Close = _enum("QMessageBox.Close", 0x00200000)
    Apply = _enum("QMessageBox.Apply", 0x02000000)
    Retry = _enum("QMessageBox.Retry", 0x00080000)
    Ignore = _enum("QMessageBox.Ignore", 0x00100000)
    Abort = _enum("QMessageBox.Abort", 0x00040000)
    Information = _enum("QMessageBox.Information", 1)
    Warning = _enum("QMessageBox.Warning", 2)
    Critical = _enum("QMessageBox.Critical", 3)
    Question = _enum("QMessageBox.Question", 4)
    NoIcon = _enum("QMessageBox.NoIcon", 0)

    class StandardButton(object):
        NoButton = _enum("QMessageBox.NoButton", 0)
        Ok = _enum("QMessageBox.Ok", 0x00000400)
        Cancel = _enum("QMessageBox.Cancel", 0x00400000)
        Yes = _enum("QMessageBox.Yes", 0x00004000)
        No = _enum("QMessageBox.No", 0x00010000)
        Save = _enum("QMessageBox.Save", 0x00000800)
        Close = _enum("QMessageBox.Close", 0x00200000)
        Apply = _enum("QMessageBox.Apply", 0x02000000)
        Retry = _enum("QMessageBox.Retry", 0x00080000)
        Ignore = _enum("QMessageBox.Ignore", 0x00100000)
        Abort = _enum("QMessageBox.Abort", 0x00040000)

    class Icon(object):
        NoIcon = _enum("QMessageBox.NoIcon", 0)
        Information = _enum("QMessageBox.Information", 1)
        Warning = _enum("QMessageBox.Warning", 2)
        Critical = _enum("QMessageBox.Critical", 3)
        Question = _enum("QMessageBox.Question", 4)

    def __init__(self, parent=None):
        QDialog.__init__(self, parent)
        self._text = ""
        self._informative = ""
        self._icon_kind = QMessageBox.NoIcon
        self._standard_buttons = QMessageBox.Ok

    def setText(self, text):
        self._text = str(text)

    def text(self):
        return self._text

    def setInformativeText(self, text):
        self._informative = str(text)

    def setIcon(self, icon):
        self._icon_kind = icon

    def setStandardButtons(self, buttons):
        self._standard_buttons = buttons

    def exec(self):
        return QMessageBox._show(self._icon_kind, self._title,
                                 self._text, self._standard_buttons)

    exec_ = exec

    @staticmethod
    def _show(icon, title, text, buttons):
        value = int(buttons) if buttons is not None else 0x00000400
        if _messagebox is None:
            return QMessageBox.Ok
        if value & 0x00004000 or int(icon) == 4:
            answer = _messagebox.askyesno(str(title), str(text))
            return QMessageBox.Yes if answer else QMessageBox.No
        if int(icon) == 3:
            _messagebox.showerror(str(title), str(text))
        elif int(icon) == 2:
            _messagebox.showwarning(str(title), str(text))
        else:
            _messagebox.showinfo(str(title), str(text))
        return QMessageBox.Ok

    @staticmethod
    def information(parent, title, text, buttons=None):
        return QMessageBox._show(QMessageBox.Information, title, text,
                                 buttons if buttons is not None
                                 else QMessageBox.Ok)

    @staticmethod
    def warning(parent, title, text, buttons=None):
        return QMessageBox._show(QMessageBox.Warning, title, text,
                                 buttons if buttons is not None
                                 else QMessageBox.Ok)

    @staticmethod
    def critical(parent, title, text, buttons=None):
        return QMessageBox._show(QMessageBox.Critical, title, text,
                                 buttons if buttons is not None
                                 else QMessageBox.Ok)

    @staticmethod
    def question(parent, title, text, buttons=None):
        return QMessageBox._show(
            QMessageBox.Question, title, text,
            buttons if buttons is not None
            else _Enum(int(QMessageBox.Yes) | int(QMessageBox.No),
                       "QMessageBox.Yes|No"))

    @staticmethod
    def about(parent, title, text):
        return QMessageBox._show(QMessageBox.Information, title, text,
                                 QMessageBox.Ok)


class QFileDialog(QDialog):
    def __init__(self, parent=None, caption="", directory="", filter=""):
        QDialog.__init__(self, parent)
        self._caption = str(caption)
        self._directory = str(directory) or "/tmp"
        self._filter = str(filter)
        self._selected = []

    @staticmethod
    def _pick(caption, directory, filter, save=False, directory_only=False):
        dialog = QDialog()
        dialog.setWindowTitle(caption or "Open")
        state = {"path": "", "done": False}
        current = {"dir": directory or "/tmp"}
        layout = QVBoxLayout()
        dialog.setLayout(layout)
        path_var = tk.StringVar(value=current["dir"])
        path_entry = tk.Entry(dialog._body, textvariable=path_var)
        path_entry.pack(fill="x", padx=8, pady=6)
        listbox = tk.Listbox(dialog._body, height=12)
        listbox.pack(fill="both", expand=True, padx=8, pady=4)

        def refresh():
            listbox.delete(0, "end")
            try:
                names = sorted(os.listdir(current["dir"]))
            except Exception:
                names = []
            listbox.insert("end", "..")
            for name in names:
                full = current["dir"].rstrip("/") + "/" + name
                suffix = "/" if os.path.isdir(full) else ""
                listbox.insert("end", name + suffix)

        def choose(event=None):
            selection = listbox.curselection()
            if not selection:
                return
            name = listbox.get(int(selection[0]))
            if name == "..":
                parent_dir = current["dir"].rstrip("/")
                index = parent_dir.rfind("/")
                current["dir"] = parent_dir[:index] if index > 0 else "/"
                path_var.set(current["dir"])
                refresh()
                return
            full = current["dir"].rstrip("/") + "/" + name.rstrip("/")
            if os.path.isdir(full) and not directory_only:
                current["dir"] = full
                path_var.set(full)
                refresh()
                return
            state["path"] = full
            path_var.set(full)

        def confirm():
            typed = path_var.get()
            state["path"] = typed
            state["done"] = True
            dialog.accept()

        def cancel():
            state["path"] = ""
            state["done"] = True
            dialog.reject()

        listbox.bind("<<ListboxSelect>>", choose)
        listbox.bind("<Double-Button-1>", lambda event: confirm())
        buttons = tk.Frame(dialog._body)
        buttons.pack(fill="x", padx=8, pady=6)
        tk.Button(buttons, text="Cancel", relief="qt", command=cancel).pack(
            side="right", padx=4)
        tk.Button(buttons, text="Save" if save else "Open", relief="qt",
                  command=confirm).pack(side="right", padx=4)
        refresh()
        dialog.exec()
        return state["path"]

    @staticmethod
    def getOpenFileName(parent=None, caption="", directory="",
                        filter="", options=None):
        path = QFileDialog._pick(caption, directory, filter)
        return (path, filter)

    @staticmethod
    def getOpenFileNames(parent=None, caption="", directory="",
                         filter="", options=None):
        path = QFileDialog._pick(caption, directory, filter)
        return ([path] if path else [], filter)

    @staticmethod
    def getSaveFileName(parent=None, caption="", directory="",
                        filter="", options=None):
        path = QFileDialog._pick(caption, directory, filter, save=True)
        return (path, filter)

    @staticmethod
    def getExistingDirectory(parent=None, caption="", directory="",
                             options=None):
        return QFileDialog._pick(caption, directory, "",
                                 directory_only=True)

    def selectedFiles(self):
        return list(self._selected)

    def setNameFilter(self, filter):
        self._filter = str(filter)

    def setDirectory(self, directory):
        self._directory = str(directory)


class QInputDialog(QDialog):
    def __init__(self, parent=None):
        QDialog.__init__(self, parent)

    @staticmethod
    def _ask(title, label, initial, items=None):
        dialog = QDialog()
        dialog.setWindowTitle(title or "Input")
        state = {"value": initial, "ok": False}
        tk.Label(dialog._body, text=str(label), anchor="w").pack(
            fill="x", padx=10, pady=6)
        if items is not None:
            listbox = tk.Listbox(dialog._body, height=min(8, len(items)))
            for item in items:
                listbox.insert("end", str(item))
            listbox.pack(fill="both", expand=True, padx=10, pady=4)

            def confirm():
                selection = listbox.curselection()
                if selection:
                    state["value"] = str(items[int(selection[0])])
                    state["ok"] = True
                dialog.accept()
        else:
            var = tk.StringVar(value=str(initial))
            entry = tk.Entry(dialog._body, textvariable=var)
            entry.pack(fill="x", padx=10, pady=4)
            entry.focus_set()

            def confirm():
                state["value"] = var.get()
                state["ok"] = True
                dialog.accept()

        buttons = tk.Frame(dialog._body)
        buttons.pack(fill="x", padx=10, pady=6)
        tk.Button(buttons, text="Cancel", relief="qt",
                  command=dialog.reject).pack(side="right", padx=4)
        tk.Button(buttons, text="OK", relief="qt", command=confirm).pack(
            side="right", padx=4)
        dialog.exec()
        return state["value"], state["ok"]

    @staticmethod
    def getText(parent, title, label, echo=None, text=""):
        return QInputDialog._ask(title, label, text)

    @staticmethod
    def getInt(parent, title, label, value=0, minimum=-2147483647,
               maximum=2147483647, step=1):
        text, ok = QInputDialog._ask(title, label, str(value))
        try:
            return (int(text), ok)
        except Exception:
            return (int(value), False)

    @staticmethod
    def getDouble(parent, title, label, value=0.0, minimum=-1e9,
                  maximum=1e9, decimals=1):
        text, ok = QInputDialog._ask(title, label, str(value))
        try:
            return (float(text), ok)
        except Exception:
            return (float(value), False)

    @staticmethod
    def getItem(parent, title, label, items, current=0, editable=True):
        return QInputDialog._ask(title, label, "", items=list(items))

    @staticmethod
    def getMultiLineText(parent, title, label, text=""):
        return QInputDialog._ask(title, label, text)


class QColorDialog(QDialog):
    @staticmethod
    def getColor(initial=None, parent=None, title="Select Color"):
        text, ok = QInputDialog._ask(title, "Color (#rrggbb or name):",
                                     initial.name()
                                     if isinstance(initial, QColor)
                                     else "#5b8def")
        color = QColor(text)
        if not ok:
            color._valid = False
        return color


class QFontDialog(QDialog):
    @staticmethod
    def getFont(initial=None, parent=None, title="Select Font"):
        text, ok = QInputDialog._ask(title, "Font size:",
                                     str(initial.pointSize())
                                     if isinstance(initial, QFont)
                                     and initial.pointSize() > 0
                                     else "12")
        try:
            size = int(text)
        except Exception:
            size = 12
            ok = False
        return (QFont("", size), ok)


class QProgressDialog(QDialog):
    canceled = pyqtSignal()

    def __init__(self, label="", cancel_text="Cancel", minimum=0,
                 maximum=100, parent=None):
        QDialog.__init__(self, parent)
        self._label = tk.Label(self._body, text=str(label), anchor="w")
        self._label.pack(fill="x", padx=10, pady=6)
        self._bar = QProgressBar()
        self._bar._w.pack(in_=self._body, fill="x", padx=10, pady=4)
        self._bar.setRange(int(minimum), int(maximum))
        if cancel_text:
            tk.Button(self._body, text=str(cancel_text), relief="qt",
                      command=self.cancel).pack(pady=6)

    def setValue(self, value):
        self._bar.setValue(int(value))
        if _qt_root is not None:
            _qt_root.update_idletasks()

    def value(self):
        return self._bar.value()

    def setLabelText(self, text):
        self._label.config(text=str(text))

    def setRange(self, minimum, maximum):
        self._bar.setRange(int(minimum), int(maximum))

    def cancel(self):
        self.canceled.emit()
        self.reject()

    def wasCanceled(self):
        return self.result() == 0


class QPainter(object):
    def __init__(self, widget=None):
        self._widget = widget
        self._pen = QPen()
        self._brush = QBrush()
        self._font = QFont()
        self._canvas = None
        if widget is not None:
            self.begin(widget)

    def begin(self, widget):
        self._widget = widget
        canvas = getattr(widget, "_qt_canvas", None)
        if canvas is None:
            canvas = tk.Canvas(widget._w, highlightthickness=0)
            canvas.pack(fill="both", expand=True)
            widget._qt_canvas = canvas
        self._canvas = canvas
        return True

    def end(self):
        pass

    def setPen(self, pen):
        if isinstance(pen, QColor):
            self._pen = QPen(pen)
        else:
            self._pen = pen

    def pen(self):
        return self._pen

    def setBrush(self, brush):
        if isinstance(brush, QColor):
            self._brush = QBrush(brush)
        else:
            self._brush = brush

    def brush(self):
        return self._brush

    def setFont(self, font):
        self._font = font

    def _fill(self):
        return self._brush.color().name()

    def _outline(self):
        return self._pen.color().name()

    def drawLine(self, x1, y1=None, x2=None, y2=None):
        if isinstance(x1, QPoint):
            x2, y2 = y1.x(), y1.y()
            x1, y1 = x1.x(), x1.y()
        self._canvas.create_line(int(x1), int(y1), int(x2), int(y2),
                                 fill=self._outline(),
                                 width=max(1, self._pen.width()))

    def drawRect(self, x, y=None, width=None, height=None):
        if isinstance(x, QRect):
            width, height = x.width(), x.height()
            x, y = x.x(), x.y()
        self._canvas.create_rectangle(
            int(x), int(y), int(x) + int(width), int(y) + int(height),
            fill=self._fill(), outline=self._outline())

    def fillRect(self, x, y=None, width=None, height=None, color=None):
        if isinstance(x, QRect):
            color = y
            width, height = x.width(), x.height()
            x, y = x.x(), x.y()
        fill = color.name() if isinstance(color, QColor) else self._fill()
        self._canvas.create_rectangle(
            int(x), int(y), int(x) + int(width), int(y) + int(height),
            fill=fill, outline="")

    def drawEllipse(self, x, y=None, width=None, height=None):
        if isinstance(x, QRect):
            width, height = x.width(), x.height()
            x, y = x.x(), x.y()
        elif isinstance(x, QPoint):
            radius_x = int(y)
            radius_y = int(width)
            x, y = x.x() - radius_x, x.y() - radius_y
            width, height = radius_x * 2, radius_y * 2
        self._canvas.create_oval(
            int(x), int(y), int(x) + int(width), int(y) + int(height),
            fill=self._fill(), outline=self._outline())

    def drawText(self, x, y=None, text=None):
        if isinstance(x, QPoint):
            text = y
            x, y = x.x(), x.y()
        elif isinstance(x, QRect):
            text = y if isinstance(y, str) else text
            x, y = x.x(), x.y()
        self._canvas.create_text(int(x), int(y), text=str(text),
                                 anchor="nw", fill=self._outline())

    def drawPoint(self, x, y=None):
        if isinstance(x, QPoint):
            x, y = x.x(), x.y()
        self._canvas.create_rectangle(int(x), int(y), int(x) + 1,
                                      int(y) + 1, fill=self._outline(),
                                      outline="")

    def drawPixmap(self, x, y, pixmap=None):
        pass

    def setRenderHint(self, hint, on=True):
        pass

    def translate(self, x, y=None):
        pass

    def save(self):
        pass

    def restore(self):
        pass


class QValidator(QObject):
    Invalid = _enum("QValidator.Invalid", 0)
    Intermediate = _enum("QValidator.Intermediate", 1)
    Acceptable = _enum("QValidator.Acceptable", 2)

    class State(object):
        Invalid = _enum("QValidator.Invalid", 0)
        Intermediate = _enum("QValidator.Intermediate", 1)
        Acceptable = _enum("QValidator.Acceptable", 2)

    def validate(self, text, pos=0):
        return (QValidator.Acceptable, text, pos)


class QIntValidator(QValidator):
    def __init__(self, minimum=None, maximum=None, parent=None):
        QObject.__init__(self, parent if isinstance(parent, QObject)
                         else None)
        self._min = minimum
        self._max = maximum

    def validate(self, text, pos=0):
        try:
            value = int(text)
        except Exception:
            return (QValidator.Invalid, text, pos)
        if self._min is not None and value < self._min:
            return (QValidator.Invalid, text, pos)
        if self._max is not None and value > self._max:
            return (QValidator.Invalid, text, pos)
        return (QValidator.Acceptable, text, pos)


class QDoubleValidator(QValidator):
    def __init__(self, minimum=None, maximum=None, decimals=2,
                 parent=None):
        QObject.__init__(self, parent if isinstance(parent, QObject)
                         else None)
        self._min = minimum
        self._max = maximum

    def validate(self, text, pos=0):
        try:
            value = float(text)
        except Exception:
            return (QValidator.Invalid, text, pos)
        return (QValidator.Acceptable, text, pos)


class QRegExpValidator(QValidator):
    def __init__(self, pattern=None, parent=None):
        QObject.__init__(self, parent if isinstance(parent, QObject)
                         else None)
        self._pattern = pattern


class QRegularExpression(object):
    def __init__(self, pattern=""):
        self._pattern = str(pattern)

    def pattern(self):
        return self._pattern

    def isValid(self):
        return True


class QRegularExpressionValidator(QValidator):
    def __init__(self, pattern=None, parent=None):
        QObject.__init__(self, parent if isinstance(parent, QObject)
                         else None)
        self._pattern = pattern


# Module-level helpers found in QtCore.
def qVersion():
    return "6.5.0" if _qt_version == 6 else "5.15.0"


PYQT_VERSION_STR = "6.5.0"
QT_VERSION_STR = "6.5.0"
