"""tkinter sample for SagamiOS.

Run it from the terminal:

    python /tmp/gui_counter.py

(copy this file into the ramfs first), or try the built-in version
with `python --gui-demo`.
"""
import tkinter as tk
from tkinter import messagebox

root = tk.Tk()
root.title("Counter")
root.geometry("360x320")

count = tk.IntVar(value=0)
name = tk.StringVar(value="SagamiOS")

tk.Label(root, text="tkinter on SagamiOS").pack(pady=12)
tk.Label(root, textvariable=count).pack()


def increment():
    count.set(count.get() + 1)


tk.Button(root, text="Increment", command=increment, width=18).pack(pady=6)

entry = tk.Entry(root, textvariable=name, width=24)
entry.pack(pady=6)


def greet():
    messagebox.showinfo("Hello", "Hello, " + name.get() + "!")


tk.Button(root, text="Greet", command=greet, width=18).pack(pady=6)

canvas = tk.Canvas(root, width=220, height=70, bg="white")
canvas.pack(pady=8)
canvas.create_rectangle(10, 10, 90, 60, fill="blue", outline="navy")
canvas.create_oval(110, 10, 170, 60, fill="red", outline="maroon")
canvas.create_line(180, 60, 215, 15, fill="green", width=3)

tk.Button(root, text="Quit", command=root.destroy, width=18).pack(pady=6)

root.mainloop()
