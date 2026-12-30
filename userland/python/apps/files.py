"""PyFiles: a tkinter file manager bundled with SagamiOS.

Browse directories, preview text files, and create / rename / delete
entries. Writes only succeed on the ramfs under /tmp; failures are
shown in the status line instead of being hidden.
"""
import os
import tkinter as tk
from tkinter import messagebox


class PyFiles(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("PyFiles")
        self.geometry("760x520")
        self.current = "/tmp"
        self.entries = []
        self.path_text = tk.StringVar(value=self.current)
        self.name_text = tk.StringVar(value="")
        self.status = tk.StringVar(value="Ready")

        bar = tk.Frame(self)
        bar.pack(fill="x", padx=8, pady=6)
        tk.Button(bar, text="Up", command=self.go_up).pack(
            side="left", padx=2)
        tk.Entry(bar, textvariable=self.path_text, width=36).pack(
            side="left", padx=4)
        tk.Button(bar, text="Go", command=self.go_path).pack(
            side="left", padx=2)
        tk.Button(bar, text="Refresh", command=self.refresh).pack(
            side="left", padx=2)

        body = tk.Frame(self)
        body.pack(fill="both", expand=True, padx=8, pady=4)
        left = tk.Frame(body)
        left.pack(side="left", fill="both", expand=True)
        self.listbox = tk.Listbox(left, height=16, width=34)
        scroll = tk.Scrollbar(left, command=self.listbox.yview)
        self.listbox.config(yscrollcommand=scroll.set)
        self.listbox.pack(side="left", fill="both", expand=True)
        scroll.pack(side="right", fill="y")
        self.listbox.bind("<<ListboxSelect>>", self.on_select)

        right = tk.Frame(body)
        right.pack(side="right", fill="both", expand=True, padx=6)
        tk.Label(right, text="Preview").pack()
        self.preview = tk.Text(right, width=44, height=16, wrap="word")
        self.preview.pack(fill="both", expand=True)

        actions = tk.Frame(self)
        actions.pack(fill="x", padx=8, pady=6)
        tk.Label(actions, text="Name:").pack(side="left")
        tk.Entry(actions, textvariable=self.name_text, width=20).pack(
            side="left", padx=4)
        tk.Button(actions, text="Open", command=self.open_selected).pack(
            side="left", padx=2)
        tk.Button(actions, text="New File",
                  command=self.new_file).pack(side="left", padx=2)
        tk.Button(actions, text="New Folder",
                  command=self.new_folder).pack(side="left", padx=2)
        tk.Button(actions, text="Rename", command=self.rename).pack(
            side="left", padx=2)
        tk.Button(actions, text="Delete", command=self.delete).pack(
            side="left", padx=2)
        tk.Label(self, textvariable=self.status).pack(
            fill="x", padx=8, pady=4)
        self.refresh()

    def join(self, name):
        if self.current == "/":
            return "/" + name
        return self.current + "/" + name

    def refresh(self):
        try:
            names = sorted(os.listdir(self.current))
        except OSError:
            self.status.set("Cannot list " + self.current)
            return
        self.entries = names
        self.listbox.delete(0, "end")
        for name in names:
            suffix = "/" if os.path.isdir(self.join(name)) else ""
            self.listbox.insert("end", name + suffix)
        self.path_text.set(self.current)
        self.status.set(str(len(names)) + " entries in " + self.current)

    def selected_name(self):
        selection = self.listbox.curselection()
        if len(selection) == 0:
            self.status.set("Select an entry first")
            return ""
        return self.entries[selection[0]]

    def on_select(self, event):
        selection = self.listbox.curselection()
        if len(selection) == 0:
            return
        name = self.entries[selection[0]]
        self.name_text.set(name)
        path = self.join(name)
        self.preview.delete("1.0", "end")
        if os.path.isdir(path):
            self.preview.insert("1.0", path + " is a directory.\n"
                                "Press Open to enter it.")
            return
        try:
            handle = open(path, "r")
            data = handle.read()
            handle.close()
        except OSError:
            self.preview.insert("1.0", "Cannot read " + path)
            return
        shown = data[:4000]
        self.preview.insert("1.0", shown)
        if len(data) > len(shown):
            self.preview.insert("end", "\n... (truncated)")
        self.status.set(path + " (" + str(len(data)) + " chars)")

    def open_selected(self):
        name = self.selected_name()
        if name == "":
            return
        path = self.join(name)
        if os.path.isdir(path):
            self.current = path
            self.refresh()
        else:
            self.on_select(None)
            self.status.set("Previewing " + path +
                            " (edit it in Notepad)")

    def go_up(self):
        if self.current != "/":
            parent = os.path.dirname(self.current)
            self.current = parent if parent != "" else "/"
            self.refresh()

    def go_path(self):
        path = self.path_text.get().strip()
        if os.path.isdir(path):
            self.current = path
            self.refresh()
        else:
            self.status.set("Not a directory: " + path)

    def new_file(self):
        name = self.name_text.get().strip()
        if name == "" or "/" in name:
            self.status.set("Type a file name without /")
            return
        try:
            handle = open(self.join(name), "w")
            handle.write("")
            handle.close()
        except OSError:
            messagebox.showerror(
                "PyFiles", "Cannot create here (writable area is /tmp)")
            return
        self.refresh()
        self.status.set("Created " + self.join(name))

    def new_folder(self):
        name = self.name_text.get().strip()
        if name == "" or "/" in name:
            self.status.set("Type a folder name without /")
            return
        try:
            os.mkdir(self.join(name))
        except OSError:
            messagebox.showerror(
                "PyFiles", "Cannot create here (writable area is /tmp)")
            return
        self.refresh()
        self.status.set("Created folder " + self.join(name))

    def rename(self):
        old = self.selected_name()
        new = self.name_text.get().strip()
        if old == "" or new == "" or "/" in new:
            self.status.set("Select an entry and type the new name")
            return
        try:
            os.rename(self.join(old), self.join(new))
        except OSError:
            messagebox.showerror("PyFiles", "Rename failed")
            return
        self.refresh()
        self.status.set("Renamed to " + new)

    def delete(self):
        name = self.selected_name()
        if name == "":
            return
        if not messagebox.askyesno("PyFiles", "Delete " + name + "?"):
            return
        try:
            os.remove(self.join(name))
        except OSError:
            messagebox.showerror(
                "PyFiles",
                "Delete failed (folders must be empty, /tmp only)")
            return
        self.refresh()
        self.status.set("Deleted " + name)


PyFiles().mainloop()
