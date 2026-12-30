"""Calculator: a tkinter calculator bundled with SagamiOS.

Expressions are restricted to digits and arithmetic operators before
evaluation. History can be saved to /tmp/calc-history.txt.
"""
import math
import tkinter as tk
from tkinter import messagebox

HISTORY_PATH = "/tmp/calc-history.txt"
ALLOWED = "0123456789.+-*/%() "


class Calculator(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Calculator")
        self.geometry("440x560")
        self.expr = tk.StringVar(value="")
        self.status = tk.StringVar(value="Ready")

        entry = tk.Entry(self, textvariable=self.expr, width=34)
        entry.pack(fill="x", padx=10, pady=10)
        entry.bind("<Return>", lambda event: self.evaluate())
        entry.focus_set()
        keys = [
            ["C", "(", ")", "/"],
            ["7", "8", "9", "*"],
            ["4", "5", "6", "-"],
            ["1", "2", "3", "+"],
            ["0", ".", "%", "="],
            ["sqrt", "x^2", "1/x", "back"],
        ]
        grid = tk.Frame(self)
        grid.pack(padx=10, pady=4)
        for row in range(len(keys)):
            for col in range(4):
                label = keys[row][col]
                button = tk.Button(
                    grid, text=label, width=8,
                    command=lambda value=label: self.press(value))
                button.grid(row=row, column=col, padx=3, pady=3)

        tk.Label(self, text="History").pack(pady=6)
        self.history = tk.Listbox(self, height=7, width=46)
        self.history.pack(fill="x", padx=10)
        self.history.bind("<<ListboxSelect>>", self.reuse)
        bar = tk.Frame(self)
        bar.pack(pady=8)
        tk.Button(bar, text="Save History",
                  command=self.save_history).pack(side="left", padx=3)
        tk.Button(bar, text="Load History",
                  command=self.load_history).pack(side="left", padx=3)
        tk.Button(bar, text="Clear History",
                  command=self.clear_history).pack(side="left", padx=3)
        tk.Label(self, textvariable=self.status).pack(pady=4)
        self.load_history(quiet=True)

    def press(self, value):
        current = self.expr.get()
        if value == "C":
            self.expr.set("")
        elif value == "back":
            self.expr.set(current[:-1])
        elif value == "=":
            self.evaluate()
        elif value == "sqrt":
            self.apply_unary("sqrt")
        elif value == "x^2":
            self.apply_unary("square")
        elif value == "1/x":
            self.apply_unary("inverse")
        else:
            self.expr.set(current + value)

    def checked_value(self):
        text = self.expr.get().strip()
        if text == "":
            raise ValueError("empty expression")
        for ch in text:
            if ch not in ALLOWED:
                raise ValueError("unsupported character: " + ch)
        return eval(text)

    def format_result(self, value):
        if isinstance(value, float) and value == int(value):
            return str(int(value))
        return str(value)

    def record(self, text):
        self.history.insert("end", text)
        self.history.see("end")

    def evaluate(self):
        text = self.expr.get().strip()
        try:
            result = self.checked_value()
        except Exception as error:
            self.status.set("Error: " + str(error))
            return
        shown = self.format_result(result)
        self.record(text + " = " + shown)
        self.expr.set(shown)
        self.status.set("= " + shown)

    def apply_unary(self, kind):
        try:
            value = float(self.checked_value())
            if kind == "sqrt":
                result = math.sqrt(value)
                label = "sqrt(" + self.expr.get() + ")"
            elif kind == "square":
                result = value * value
                label = "(" + self.expr.get() + ")^2"
            else:
                result = 1.0 / value
                label = "1/(" + self.expr.get() + ")"
        except Exception as error:
            self.status.set("Error: " + str(error))
            return
        shown = self.format_result(result)
        self.record(label + " = " + shown)
        self.expr.set(shown)
        self.status.set("= " + shown)

    def reuse(self, event):
        selection = self.history.curselection()
        if len(selection) == 0:
            return
        line = self.history.get(selection[0])
        if " = " in line:
            self.expr.set(line.split(" = ")[1])
            self.status.set("Reused result")

    def save_history(self):
        try:
            handle = open(HISTORY_PATH, "w")
            for line in self.history.get(0, "end"):
                handle.write(line + "\n")
            handle.close()
        except OSError:
            messagebox.showerror("Calculator",
                                 "Cannot save " + HISTORY_PATH)
            return
        self.status.set("History saved to " + HISTORY_PATH)

    def load_history(self, quiet=False):
        try:
            handle = open(HISTORY_PATH, "r")
            lines = handle.read().split("\n")
            handle.close()
        except OSError:
            if not quiet:
                self.status.set("No saved history yet")
            return
        self.history.delete(0, "end")
        for line in lines:
            if line.strip() != "":
                self.history.insert("end", line)
        self.status.set("History loaded")

    def clear_history(self):
        self.history.delete(0, "end")
        self.status.set("History cleared")


Calculator().mainloop()
