// PyQt5/PyQt6-compatible module surface for the SagamiOS Python
// subset. The implementation is an original Python-level shim
// (pyqt_core.py + pyqt_widgets.py + pyqt_dialogs.py, embedded by
// tools/regen_pyqt_source.py) executed lazily on first import into
// its own namespace, on top of the tkinter-compatible layer. This
// header only wires the shim into the module system: both
// `from PyQt5.QtWidgets import ...` and the PyQt6 spellings resolve
// to the same classes, with version strings reported per import.
#pragma once

#include "py_pyqt_source.h"

static struct PyEnv* py_qt_env;

static void py_qt_reset(void) {
    py_qt_env = PY_NONE;
}

static int py_qt_is_module(const char* name) {
    return py_streq(name, "PyQt5") || py_streq(name, "PyQt6") ||
           py_streq(name, "PyQt5.QtWidgets") ||
           py_streq(name, "PyQt6.QtWidgets") ||
           py_streq(name, "PyQt5.QtCore") ||
           py_streq(name, "PyQt6.QtCore") ||
           py_streq(name, "PyQt5.QtGui") ||
           py_streq(name, "PyQt6.QtGui");
}

static const char* const py_qt_widgets_names[] = {
    "QApplication", "QMainWindow", "QWidget", "QDialog", "QLabel",
    "QPushButton", "QToolButton", "QAbstractButton", "QCheckBox",
    "QRadioButton", "QButtonGroup", "QLineEdit", "QTextEdit",
    "QPlainTextEdit", "QListWidget", "QListWidgetItem", "QComboBox",
    "QSpinBox", "QDoubleSpinBox", "QSlider", "QProgressBar",
    "QGroupBox", "QTabWidget", "QStackedWidget", "QSplitter",
    "QScrollArea", "QTableWidget", "QTableWidgetItem", "QTreeWidget",
    "QTreeWidgetItem", "QCalendarWidget", "QLCDNumber", "QDial",
    "QScrollBar", "QDateEdit", "QTimeEdit", "QFrame", "QLayout",
    "QBoxLayout", "QVBoxLayout", "QHBoxLayout", "QGridLayout",
    "QFormLayout", "QSpacerItem", "QSizePolicy", "QMenu", "QMenuBar",
    "QToolBar", "QStatusBar", "QDockWidget", "QAction", "QMessageBox",
    "QFileDialog", "QInputDialog", "QColorDialog", "QFontDialog",
    "QProgressDialog", "QDialogButtonBox",
};

static const char* const py_qt_core_names[] = {
    "Qt", "QObject", "pyqtSignal", "pyqtSlot", "pyqtBoundSignal",
    "QTimer", "QSettings", "QThread", "QCoreApplication",
    "QEventLoop", "QEvent", "QCloseEvent", "QMouseEvent",
    "QKeyEvent", "QResizeEvent", "QPaintEvent", "QSize", "QPoint",
    "QRect", "QUrl", "QDate", "QTime", "QDateTime",
    "QRegularExpression", "qVersion", "PYQT_VERSION_STR",
    "QT_VERSION_STR",
};

static const char* const py_qt_gui_names[] = {
    "QColor", "QFont", "QIcon", "QPixmap", "QBrush", "QPen",
    "QPalette", "QCursor", "QKeySequence", "QPainter",
    "QGuiApplication", "QAction", "QValidator", "QIntValidator",
    "QDoubleValidator", "QRegExpValidator",
    "QRegularExpressionValidator", "QClipboard", "QScreen",
};

static int py_qt_name_in(const char* const* table, int count,
                         const char* name, int length) {
    for (int i = 0; i < count; ++i) {
        if (py_slice_eq(name, length, table[i])) return 1;
    }
    return 0;
}

static int py_qt_ensure_loaded(int line) {
    if (py_qt_env != PY_NONE) return 1;
    struct PyEnv* env = py_env_new(py_global_env, 0);
    env->global_env = env; // shim globals stay in the shim namespace
    struct PyNode* module = py_parse_module(py_pyqt_shim_source);
    if (module == PY_NONE) return 0;
    py_exec_stmt(module, env);
    if (py_error) {
        // Keep the original error; it points into the shim source.
        (void)line;
        return 0;
    }
    py_qt_env = env;
    return 1;
}

static PyValue py_qt_module_constant(const char* module, const char* name,
                                     int length, int* found) {
    *found = 0;
    int is5 = module[4] == '5';
    // Submodule access: PyQt5.QtWidgets etc.
    if (py_streq(module, "PyQt5") || py_streq(module, "PyQt6")) {
        if (py_slice_eq(name, length, "QtWidgets") ||
            py_slice_eq(name, length, "QtCore") ||
            py_slice_eq(name, length, "QtGui")) {
            char full[24];
            int pos = 0;
            for (int i = 0; module[i] != '\0'; ++i) full[pos++] = module[i];
            full[pos++] = '.';
            for (int i = 0; i < length && pos < 23; ++i) {
                full[pos++] = name[i];
            }
            full[pos] = '\0';
            *found = 1;
            return py_make_module(full, pos, 0);
        }
        return py_none();
    }
    const char* const* table = PY_NONE;
    int count = 0;
    if (py_streq(module + 6, "QtWidgets")) {
        table = py_qt_widgets_names;
        count = (int)(sizeof(py_qt_widgets_names) /
                      sizeof(py_qt_widgets_names[0]));
    } else if (py_streq(module + 6, "QtCore")) {
        table = py_qt_core_names;
        count = (int)(sizeof(py_qt_core_names) /
                      sizeof(py_qt_core_names[0]));
    } else if (py_streq(module + 6, "QtGui")) {
        table = py_qt_gui_names;
        count = (int)(sizeof(py_qt_gui_names) /
                      sizeof(py_qt_gui_names[0]));
    }
    if (table == PY_NONE || !py_qt_name_in(table, count, name, length)) {
        return py_none();
    }
    if (py_slice_eq(name, length, "PYQT_VERSION_STR") ||
        py_slice_eq(name, length, "QT_VERSION_STR")) {
        *found = 1;
        return py_str(is5 ? "5.15.0" : "6.5.0");
    }
    if (!py_qt_ensure_loaded(0)) {
        *found = 1;
        return py_none();
    }
    py_env_set_local(py_qt_env, "_qt_version", 11, py_int(is5 ? 5 : 6));
    PyValue value;
    if (!py_env_lookup(py_qt_env, name, length, &value)) {
        return py_none();
    }
    *found = 1;
    return value;
}

static int py_qt_star_import(const char* module, struct PyEnv* env,
                             int line) {
    if (!py_qt_is_module(module)) return 0;
    if (py_streq(module, "PyQt5") || py_streq(module, "PyQt6")) {
        return 0;
    }
    const char* const* table = PY_NONE;
    int count = 0;
    if (py_streq(module + 6, "QtWidgets")) {
        table = py_qt_widgets_names;
        count = (int)(sizeof(py_qt_widgets_names) /
                      sizeof(py_qt_widgets_names[0]));
    } else if (py_streq(module + 6, "QtCore")) {
        table = py_qt_core_names;
        count = (int)(sizeof(py_qt_core_names) /
                      sizeof(py_qt_core_names[0]));
    } else if (py_streq(module + 6, "QtGui")) {
        table = py_qt_gui_names;
        count = (int)(sizeof(py_qt_gui_names) /
                      sizeof(py_qt_gui_names[0]));
    }
    if (table == PY_NONE) return 0;
    PyValue module_value = py_make_module(module, py_str_len(module), line);
    if (py_error) return 0;
    for (int i = 0; i < count; ++i) {
        PyValue value;
        if (py_get_attr(module_value, table[i], py_str_len(table[i]),
                        line, &value)) {
            py_env_assign(env, table[i], py_str_len(table[i]), value);
        } else {
            py_clear_error();
        }
    }
    return 1;
}
