"""PyQt sample for SagamiOS.

The same file runs on real PyQt6 (and PyQt5, with the import changed
and exec_() instead of exec()). On SagamiOS:

    python --pyqt-demo
"""
import sys

from PyQt6.QtCore import Qt
from PyQt6.QtWidgets import (
    QApplication,
    QCheckBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QListWidget,
    QMainWindow,
    QMessageBox,
    QProgressBar,
    QPushButton,
    QVBoxLayout,
    QWidget,
)


class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("PyQt on SagamiOS")
        self.resize(520, 460)
        self.count = 0

        central = QWidget(self)
        layout = QVBoxLayout(central)
        layout.setContentsMargins(24, 24, 24, 24)
        layout.setSpacing(12)

        title = QLabel("Hello from PyQt!", central)
        title.setAlignment(Qt.AlignmentFlag.AlignCenter)
        layout.addWidget(title)

        self.status = QLabel("Count: 0", central)
        self.status.setAlignment(Qt.AlignmentFlag.AlignCenter)
        layout.addWidget(self.status)

        self.edit = QLineEdit("SagamiOS", central)
        self.edit.setPlaceholderText("Type something here...")
        layout.addWidget(self.edit)

        buttons = QHBoxLayout()
        increment = QPushButton("Increment", central)
        increment.clicked.connect(self.increment)
        buttons.addWidget(increment, 1)
        greet = QPushButton("Greet", central)
        greet.clicked.connect(self.greet)
        buttons.addWidget(greet, 1)
        layout.addLayout(buttons)

        self.check = QCheckBox("Progress follows the count", central)
        self.check.setChecked(True)
        layout.addWidget(self.check)

        self.items = QListWidget(central)
        self.items.addItems(["QApplication", "QMainWindow", "Signals"])
        self.items.setCurrentRow(0)
        layout.addWidget(self.items)

        self.bar = QProgressBar(central)
        self.bar.setRange(0, 10)
        self.bar.setValue(0)
        layout.addWidget(self.bar)

        self.setCentralWidget(central)

        file_menu = self.menuBar().addMenu("File")
        file_menu.addAction("Greet", self.greet)
        file_menu.addSeparator()
        file_menu.addAction("Quit", self.close)
        self.statusBar().showMessage("PyQt5/PyQt6 compatible layer")

    def increment(self):
        self.count += 1
        self.status.setText("Count: %d" % self.count)
        if self.check.isChecked():
            self.bar.setValue(min(10, self.count))

    def greet(self):
        QMessageBox.information(
            self, "Hello", "Hello, " + self.edit.text() + "!")


def main():
    app = QApplication(sys.argv)
    window = MainWindow()
    window.show()
    return app.exec()


if __name__ == "__main__":
    sys.exit(main())
