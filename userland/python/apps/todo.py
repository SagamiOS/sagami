"""Todo: a tkinter task list bundled with SagamiOS.

Tasks persist on the ramfs in /tmp/todo.txt, one per line as
"0|text" (open) or "1|text" (done). The ramfs is cleared on reboot.
"""
import tkinter as tk
from tkinter import messagebox

TODO_PATH = "/tmp/todo.txt"


class Todo(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Todo")
        self.geometry("540x520")
        self.tasks = []  # list of [done, text]
        self.entry_text = tk.StringVar(value="")
        self.status = tk.StringVar(value="Ready")
        self.show_done = tk.IntVar(value=1)

        bar = tk.Frame(self)
        bar.pack(fill="x", padx=10, pady=10)
        entry = tk.Entry(bar, textvariable=self.entry_text, width=34)
        entry.pack(side="left", padx=4)
        entry.bind("<Return>", self.add_from_event)
        entry.focus_set()
        tk.Button(bar, text="Add", command=self.add_task).pack(
            side="left", padx=3)

        body = tk.Frame(self)
        body.pack(fill="both", expand=True, padx=10, pady=4)
        self.listbox = tk.Listbox(body, height=16, width=52)
        scroll = tk.Scrollbar(body, command=self.listbox.yview)
        self.listbox.config(yscrollcommand=scroll.set)
        self.listbox.pack(side="left", fill="both", expand=True)
        scroll.pack(side="right", fill="y")

        options = tk.Frame(self)
        options.pack(fill="x", padx=10, pady=4)
        tk.Checkbutton(options, text="Show done tasks",
                       variable=self.show_done,
                       command=self.refresh).pack(side="left")

        actions = tk.Frame(self)
        actions.pack(pady=6)
        tk.Button(actions, text="Toggle Done",
                  command=self.toggle_task).pack(side="left", padx=3)
        tk.Button(actions, text="Delete",
                  command=self.delete_task).pack(side="left", padx=3)
        tk.Button(actions, text="Clear Done",
                  command=self.clear_done).pack(side="left", padx=3)
        tk.Button(actions, text="Save",
                  command=self.save_tasks).pack(side="left", padx=3)
        tk.Label(self, textvariable=self.status).pack(pady=4)

        self.load_tasks()
        self.refresh()

    def visible_tasks(self):
        result = []
        for index in range(len(self.tasks)):
            if self.show_done.get() or not self.tasks[index][0]:
                result.append(index)
        return result

    def refresh(self):
        self.listbox.delete(0, "end")
        for index in self.visible_tasks():
            done, text = self.tasks[index]
            mark = "[x] " if done else "[ ] "
            self.listbox.insert("end", mark + text)
        open_count = 0
        for done, text in self.tasks:
            if not done:
                open_count += 1
        self.status.set(str(open_count) + " open, " +
                        str(len(self.tasks) - open_count) + " done")

    def selected_index(self):
        selection = self.listbox.curselection()
        if len(selection) == 0:
            self.status.set("Select a task first")
            return -1
        return self.visible_tasks()[selection[0]]

    def add_from_event(self, event):
        self.add_task()

    def add_task(self):
        text = self.entry_text.get().strip()
        if text == "":
            self.status.set("Type a task first")
            return
        self.tasks.append([False, text])
        self.entry_text.set("")
        self.refresh()
        self.save_tasks(quiet=True)

    def toggle_task(self):
        index = self.selected_index()
        if index < 0:
            return
        self.tasks[index][0] = not self.tasks[index][0]
        self.refresh()
        self.save_tasks(quiet=True)

    def delete_task(self):
        index = self.selected_index()
        if index < 0:
            return
        removed = self.tasks.pop(index)
        self.refresh()
        self.save_tasks(quiet=True)
        self.status.set("Deleted: " + removed[1])

    def clear_done(self):
        kept = []
        for task in self.tasks:
            if not task[0]:
                kept.append(task)
        self.tasks = kept
        self.refresh()
        self.save_tasks(quiet=True)

    def load_tasks(self):
        try:
            handle = open(TODO_PATH, "r")
            lines = handle.read().split("\n")
            handle.close()
        except OSError:
            self.tasks = [[False, "Try the bundled tkinter apps"],
                          [False, "Write a note in Notepad"]]
            return
        self.tasks = []
        for line in lines:
            if len(line) >= 2 and line[1] == "|":
                self.tasks.append([line[0] == "1", line[2:]])

    def save_tasks(self, quiet=False):
        try:
            handle = open(TODO_PATH, "w")
            for done, text in self.tasks:
                handle.write(("1|" if done else "0|") + text + "\n")
            handle.close()
        except OSError:
            if not quiet:
                messagebox.showerror("Todo", "Cannot save " + TODO_PATH)
            return
        if not quiet:
            self.status.set("Saved to " + TODO_PATH)


Todo().mainloop()
