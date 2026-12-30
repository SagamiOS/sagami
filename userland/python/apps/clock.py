"""Clock: analog/digital clock, stopwatch and timer for SagamiOS.

The wall clock comes from the RTC through time.localtime(). Canvas
hands are created once and moved with coords() so the 1-second tick
does not allocate without bound in the interpreter arena.
"""
import math
import time
import tkinter as tk
from tkinter import messagebox


class Clock(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Clock")
        self.geometry("520x560")
        self.digital = tk.StringVar(value="--:--:--")
        self.date_text = tk.StringVar(value="")
        self.stopwatch_text = tk.StringVar(value="Stopwatch 00:00")
        self.timer_text = tk.StringVar(value="Timer idle")
        self.timer_minutes = tk.StringVar(value="5")
        self.sw_running = False
        self.sw_start = 0.0
        self.sw_elapsed = 0.0
        self.timer_end = 0.0
        self.timer_running = False

        self.canvas = tk.Canvas(self, width=280, height=280, bg="white")
        self.canvas.pack(pady=10)
        self.canvas.create_oval(20, 20, 260, 260, outline="navy", width=3)
        for hour in range(12):
            angle = hour * math.pi / 6.0
            x1 = 140 + 112 * math.sin(angle)
            y1 = 140 - 112 * math.cos(angle)
            x2 = 140 + 124 * math.sin(angle)
            y2 = 140 - 124 * math.cos(angle)
            self.canvas.create_line(x1, y1, x2, y2, fill="navy", width=3)
        self.hour_hand = self.canvas.create_line(
            140, 140, 140, 80, fill="black", width=5)
        self.minute_hand = self.canvas.create_line(
            140, 140, 140, 45, fill="blue", width=3)
        self.second_hand = self.canvas.create_line(
            140, 140, 140, 35, fill="red", width=1)
        self.canvas.create_oval(134, 134, 146, 146, fill="black")

        tk.Label(self, textvariable=self.digital).pack()
        tk.Label(self, textvariable=self.date_text).pack(pady=2)

        sw_bar = tk.Frame(self)
        sw_bar.pack(pady=8)
        tk.Label(sw_bar, textvariable=self.stopwatch_text).pack(
            side="left", padx=6)
        tk.Button(sw_bar, text="Start/Stop",
                  command=self.toggle_stopwatch).pack(side="left", padx=3)
        tk.Button(sw_bar, text="Reset",
                  command=self.reset_stopwatch).pack(side="left", padx=3)

        timer_bar = tk.Frame(self)
        timer_bar.pack(pady=4)
        tk.Label(timer_bar, text="Timer minutes:").pack(side="left")
        tk.Entry(timer_bar, textvariable=self.timer_minutes,
                 width=6).pack(side="left", padx=4)
        tk.Button(timer_bar, text="Start Timer",
                  command=self.start_timer).pack(side="left", padx=3)
        tk.Button(timer_bar, text="Cancel",
                  command=self.cancel_timer).pack(side="left", padx=3)
        tk.Label(self, textvariable=self.timer_text).pack(pady=6)

        self.tick()

    def hand(self, item, angle, length):
        x = 140 + length * math.sin(angle)
        y = 140 - length * math.cos(angle)
        self.canvas.coords(item, 140, 140, x, y)

    def tick(self):
        fields = time.localtime()
        hour, minute, second = fields[3], fields[4], fields[5]
        self.digital.set(time.strftime("%H:%M:%S", fields))
        self.date_text.set(time.strftime("%Y-%m-%d", fields))
        self.hand(self.hour_hand,
                  ((hour % 12) + minute / 60.0) * math.pi / 6.0, 62)
        self.hand(self.minute_hand,
                  (minute + second / 60.0) * math.pi / 30.0, 92)
        self.hand(self.second_hand, second * math.pi / 30.0, 104)

        if self.sw_running:
            elapsed = self.sw_elapsed + (time.monotonic() - self.sw_start)
            self.stopwatch_text.set(
                "Stopwatch " + self.format_elapsed(elapsed))
        if self.timer_running:
            remaining = self.timer_end - time.monotonic()
            if remaining <= 0:
                self.timer_running = False
                self.timer_text.set("Timer finished")
                messagebox.showinfo("Clock", "Timer finished")
            else:
                self.timer_text.set(
                    "Timer " + self.format_elapsed(remaining) + " left")
        self.after(1000, self.tick)

    def format_elapsed(self, seconds):
        total = int(seconds)
        # monotonic() has 1-second resolution on SagamiOS.
        return (str(total // 60).zfill(2) + ":" +
                str(total % 60).zfill(2))

    def toggle_stopwatch(self):
        if self.sw_running:
            self.sw_elapsed += time.monotonic() - self.sw_start
            self.sw_running = False
        else:
            self.sw_start = time.monotonic()
            self.sw_running = True

    def reset_stopwatch(self):
        self.sw_running = False
        self.sw_elapsed = 0.0
        self.stopwatch_text.set("Stopwatch 00:00")

    def start_timer(self):
        try:
            minutes = float(self.timer_minutes.get())
            if minutes <= 0:
                raise ValueError("minutes must be positive")
        except Exception:
            messagebox.showerror("Clock", "Enter timer minutes, e.g. 5")
            return
        self.timer_end = time.monotonic() + minutes * 60.0
        self.timer_running = True
        self.timer_text.set("Timer running")

    def cancel_timer(self):
        self.timer_running = False
        self.timer_text.set("Timer idle")


Clock().mainloop()
