"""tkinter sample: menus, a toplevel window, scrollbars and images.

Run it from the terminal:

    python /tmp/gui_windows.py

(copy this file into the ramfs first). The toplevel opens inside the
same client window; drag it by its titlebar and close it with the X.
"""
import tkinter as tk

root = tk.Tk()
root.title("Windows and menus")
root.geometry("520x420")

status = tk.StringVar(value="ready")


def note(text):
    status.set(text)


# Menu bar with a cascade submenu.
menubar = tk.Menu(root)
file_menu = tk.Menu(menubar, tearoff=0)
file_menu.add_command(label="New", command=lambda: note("new"))
file_menu.add_separator()
recent = tk.Menu(file_menu, tearoff=0)
recent.add_command(label="notes.txt", command=lambda: note("notes.txt"))
recent.add_command(label="todo.txt", command=lambda: note("todo.txt"))
file_menu.add_cascade(label="Recent", menu=recent)
file_menu.add_separator()
file_menu.add_command(label="Quit", command=root.destroy)
menubar.add_cascade(label="File", menu=file_menu)
help_menu = tk.Menu(menubar, tearoff=0)
help_menu.add_command(label="About", command=lambda: note("about"))
menubar.add_cascade(label="Help", menu=help_menu)
root.config(menu=menubar)

tk.Label(root, textvariable=status).pack(pady=6)

# A small PPM image built in code (red/green/blue/yellow 2x2, zoomed).
photo = tk.PhotoImage(
    data="P3\n2 2\n255\n255 0 0  0 255 0\n0 0 255  255 255 0\n")
big_photo = photo.zoom(24)
tk.Label(root, image=big_photo).pack(pady=4)

# Listbox with a scrollbar.
frame = tk.Frame(root)
frame.pack(fill="both", expand=True, padx=12, pady=6)
scrollbar = tk.Scrollbar(frame, orient="vertical")
listbox = tk.Listbox(frame, height=8, yscrollcommand=scrollbar.set)
scrollbar.config(command=listbox.yview)
for i in range(30):
    listbox.insert(tk.END, "item " + str(i))
scrollbar.pack(side="right", fill="y")
listbox.pack(side="left", fill="both", expand=True)


def open_child():
    child = tk.Toplevel(root)
    child.title("Child window")
    child.geometry("300x210+90+80")
    tk.Label(child, text="Drag me by the titlebar").pack(pady=8)
    canvas = tk.Canvas(child, width=240, height=110, bg="white")
    canvas.pack(pady=4)
    canvas.create_polygon(20, 90, 120, 15, 220, 90,
                          fill="orange", outline="brown", width=2)
    canvas.create_image(120, 62, image=big_photo)
    tk.Button(child, text="Close", command=child.destroy).pack(pady=6)


tk.Button(root, text="Open child window", command=open_child).pack(pady=6)

root.mainloop()
