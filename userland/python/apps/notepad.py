"""Notepad: a small tkinter text editor bundled with SagamiOS.

Open/save use a path entry (there is no file dialog in this tkinter
subset). Writable files live on the ramfs, e.g. /tmp/notes.txt.
"""
import os
import tkinter as tk
from tkinter import messagebox


class Notepad(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Notepad")
        self.geometry("720x520")
        self.path = tk.StringVar(value="/tmp/notes.txt")
        self.status = tk.StringVar(value="Ready")
        self.find_text = tk.StringVar(value="")
        self.dirty = False

        menu = tk.Menu(self)
        file_menu = tk.Menu(menu, tearoff=0)
        file_menu.add_command(label="New", command=self.new_file)
        file_menu.add_command(label="Open", command=self.open_file)
        file_menu.add_command(label="Save", command=self.save_file)
        file_menu.add_separator()
        file_menu.add_command(label="Quit", command=self.quit_app)
        menu.add_cascade(label="File", menu=file_menu)
        self.config(menu=menu)

        bar = tk.Frame(self)
        bar.pack(fill="x", padx=8, pady=6)
        tk.Label(bar, text="Path:").pack(side="left")
        tk.Entry(bar, textvariable=self.path, width=34).pack(
            side="left", padx=4)
        tk.Button(bar, text="Open", command=self.open_file).pack(
            side="left", padx=2)
        tk.Button(bar, text="Save", command=self.save_file).pack(
            side="left", padx=2)
        tk.Button(bar, text="New", command=self.new_file).pack(
            side="left", padx=2)

        find_bar = tk.Frame(self)
        find_bar.pack(fill="x", padx=8, pady=2)
        tk.Label(find_bar, text="Find:").pack(side="left")
        tk.Entry(find_bar, textvariable=self.find_text, width=24).pack(
            side="left", padx=4)
        tk.Button(find_bar, text="Find Next",
                  command=self.find_next).pack(side="left", padx=2)
        tk.Button(find_bar, text="Count Words",
                  command=self.count_words).pack(side="left", padx=2)

        body = tk.Frame(self)
        body.pack(fill="both", expand=True, padx=8, pady=6)
        self.text = tk.Text(body, width=80, height=18, wrap="word")
        scroll = tk.Scrollbar(body, command=self.text.yview)
        self.text.config(yscrollcommand=scroll.set)
        self.text.pack(side="left", fill="both", expand=True)
        scroll.pack(side="right", fill="y")
        self.text.insert("1.0",
                         "Welcome to Notepad on SagamiOS.\n"
                         "Edit this text, then press Save.\n"
                         "Files are stored on the ramfs under /tmp.\n")
        self.text.bind("<KeyPress>", self.on_key)
        tk.Label(self, textvariable=self.status).pack(
            fill="x", padx=8, pady=4)

    def on_key(self, event):
        self.dirty = True
        self.status.set("Modified")

    def content(self):
        return self.text.get("1.0", "end")

    def new_file(self):
        if self.dirty and not messagebox.askyesno(
                "Notepad", "Discard unsaved changes?"):
            return
        self.text.delete("1.0", "end")
        self.dirty = False
        self.status.set("New document")

    def open_file(self):
        path = self.path.get().strip()
        try:
            handle = open(path, "r")
            data = handle.read()
            handle.close()
        except OSError:
            messagebox.showerror("Notepad", "Cannot open " + path)
            self.status.set("Open failed: " + path)
            return
        self.text.delete("1.0", "end")
        self.text.insert("1.0", data)
        self.dirty = False
        self.title("Notepad - " + os.path.basename(path))
        self.status.set("Opened " + path + " (" + str(len(data)) +
                        " chars)")

    def save_file(self):
        path = self.path.get().strip()
        data = self.content()
        try:
            handle = open(path, "w")
            handle.write(data)
            handle.close()
        except OSError:
            messagebox.showerror(
                "Notepad",
                "Cannot save " + path + " (writable area is /tmp)")
            self.status.set("Save failed: " + path)
            return
        self.dirty = False
        self.title("Notepad - " + os.path.basename(path))
        self.status.set("Saved " + path + " (" + str(len(data)) +
                        " chars)")

    def find_next(self):
        needle = self.find_text.get()
        if needle == "":
            self.status.set("Type text to find")
            return
        data = self.content()
        start = 0
        try:
            cursor = self.text.index("insert")
            parts = cursor.split(".")
            lines = data.split("\n")
            offset = 0
            for i in range(int(parts[0]) - 1):
                offset += len(lines[i]) + 1
            start = offset + int(parts[1]) + 1
        except Exception:
            start = 0
        found = data.find(needle, start)
        if found < 0:
            found = data.find(needle)
        if found < 0:
            self.status.set("Not found: " + needle)
            return
        before = data[:found]
        line = before.count("\n") + 1
        column = found - (before.rfind("\n") + 1)
        index = str(line) + "." + str(column)
        self.text.mark_set("insert", index)
        self.text.see(index)
        self.text.focus_set()
        self.status.set("Found at line " + str(line))

    def count_words(self):
        data = self.content()
        words = len(data.split())
        lines = data.count("\n") + 1
        self.status.set(str(words) + " words, " + str(len(data)) +
                        " chars, " + str(lines) + " lines")

    def quit_app(self):
        if self.dirty and not messagebox.askyesno(
                "Notepad", "Quit without saving?"):
            return
        self.destroy()


Notepad().mainloop()
