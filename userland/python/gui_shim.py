# GUI library compatibility shims for the SagamiOS Python subset.
# Original code written for SagamiOS: none of these libraries is bundled or copied.
# Each is a practical subset of its public API on top of the tkinter-compatible
# layer, so programs open a real window and respond to real input. The same source
# also runs on CPython's tkinter (used for host testing). The parent interpreter
# exposes the modules through _GUI_MODULES at the end of this file; unlisted names
# raise AttributeError/ImportError as usual. Nothing fakes an unimplemented feature.
#
# pygame: init/quit, display.set_mode/set_caption/flip/update, event.get/poll/post
#   (QUIT/KEYDOWN/KEYUP/MOUSEBUTTONDOWN/UP/MOUSEMOTION), draw.rect/circle/line,
#   font.SysFont/Font+render, time.Clock/tick, key.get_pressed,
#   mouse.get_pos/get_pressed, Surface fill/blit/get_rect, Rect, K_* constants.
#   Drawing is a Canvas; a Surface records draw operations replayed by blit(), not
#   a pixel buffer. No image loading, mixer/sound, sprite, transform, pixel access
#   (get_at/set_at), alpha blending, fullscreen/OpenGL (flags ignored), joystick.
# customtkinter: CTk, CTkLabel, CTkButton, CTkEntry (placeholder),
#   CTkCheckBox, CTkFrame, CTkFont, set_appearance_mode, set_default_color_theme,
#   pack/grid/place. Rounded corners/hover animation are not drawn (flat widgets in
#   the appearance palette); "System" appearance uses the dark palette.
# wx: App (incl. OnInit subclassing), Frame, Panel, Button, StaticText, TextCtrl,
#   CheckBox, BoxSizer (nested sizers flatten into the parent), Bind(EVT_BUTTON/
#   EVT_TEXT/EVT_CHECKBOX/EVT_CLOSE), MainLoop, Show, MessageBox, CallAfter.
#   No menus/toolbars, grid sizers, DC painting, validators, most EVT_* types.
# PySimpleGUI: Window(layout)/read(timeout)/close/refresh/finalize, Text, Button,
#   Input/InputText, Checkbox, popup, theme, WIN_CLOSED,
#   TIMEOUT_KEY, window[key].update(). No graphs/tables/trees/menus/tabs/Frame.
# dearpygui: create_context/create_viewport/setup_dearpygui/show_viewport/
#   start_dearpygui/destroy_context, window (context manager or add_window),
#   add_text/add_button/add_input_text/add_checkbox/add_slider_int,
#   get_value/set_value by tag, is_dearpygui_running/render_dearpygui_frame.
#   Windows stack vertically in the viewport; no docking/floating/plotting/nodes.
# kivy: App subclass with build()/run()/stop(), BoxLayout,
#   Label, Button (bind on_press/on_release), TextInput,
#   Clock.schedule_once/interval, Window size/clearcolor. No canvas graphics
#   instructions, kv language, properties/animations, ScreenManager.
import tkinter as tk; import time as _time
def _hex(color):
    if color is None: return None
    if isinstance(color, str): return color
    if isinstance(color, (list, tuple)):
        if len(color) >= 3:
            return "#%02x%02x%02x" % (int(color[0]) & 255,
                                      int(color[1]) & 255,
                                      int(color[2]) & 255)
        return "#000000"
    return str(color)
def _font(value):
    if value is None: return None
    if isinstance(value, (list, tuple)): return tuple(value)
    font = getattr(value, "_tuple", None)
    if font is not None: return font
    return value
def _parent_tk(parent):
    if parent is None: return None
    widget = getattr(parent, "_w", None)
    if widget is not None: return widget
    return parent
def _filter(kw, names):
    out = {}
    for key in kw:
        if key in names: out[key] = kw[key]
    return out
_PACK = ("side", "fill", "expand", "padx", "pady", "anchor", "ipadx", "ipady", "before", "after")
_GRID = ("row", "column", "rowspan", "columnspan", "sticky", "padx", "pady", "ipadx", "ipady")
_PLACE = ("x", "y", "relx", "rely", "width", "height", "relwidth", "relheight", "anchor", "bordermode")
_TK_OPTS = ("text", "width", "height", "state", "show", "anchor", "justify", "wraplength", "relief", "bd", "padx",
    "pady", "command", "textvariable", "variable", "onvalue", "offvalue", "selectcolor", "image", "compound",
    "cursor", "from_", "to", "orient", "resolution", "length", "values", "highlightthickness", "activebackground",
    "activeforeground", "disabledforeground", "insertbackground")
def _opts(kw):
    """Translate common cross-library options to tkinter options."""; out = {}
    for key in kw:
        value = kw[key]
        if key in ("fg_color", "background_color", "bg_color", "bg"):
            if value != "transparent" and value is not None:
                out["bg"] = _hex(value)
        elif key in ("text_color", "fg"):
            if value is not None:
                out["fg"] = _hex(value)
        elif key == "font":
            out["font"] = _font(value)
        elif key == "border_width":
            out["bd"] = value
        elif key in _TK_OPTS:
            if key in ("selectcolor", "activebackground", "activeforeground", "disabledforeground",
                "insertbackground"):
                out[key] = _hex(value)
            else:
                out[key] = value
        # corner_radius/hover_color/border_color etc. are accepted by
        # the callers and stored, but tkinter cannot draw them.
    return out
class _Widget(object):
    def pack(self, **kw): self._w.pack(**_filter(kw, _PACK))
    def grid(self, **kw): self._w.grid(**_filter(kw, _GRID))
    def place(self, **kw): self._w.place(**_filter(kw, _PLACE))
    def pack_forget(self): self._w.pack_forget()
    def grid_forget(self): self._w.grid_forget()
    def place_forget(self): self._w.place_forget()
    def winfo_exists(self): return self._w.winfo_exists()
    def grid_columnconfigure(self, index, **kw):
        self._w.grid_columnconfigure(index, **_filter( kw, ("weight", "minsize", "pad", "uniform")))
    def grid_rowconfigure(self, index, **kw):
        self._w.grid_rowconfigure(index, **_filter( kw, ("weight", "minsize", "pad", "uniform")))
    def configure(self, **kw):
        self._kw.update(kw); opts = _opts(kw)
        if opts: self._w.configure(**opts)
    config = configure
    def cget(self, key):
        if key in self._kw: return self._kw[key]
        return self._w.cget(key)
    def bind(self, sequence, func=None, add=None):
        if func is None: return self._w.bind(sequence)
        return self._w.bind(sequence, func, add)
    def focus_set(self): self._w.focus_set()
    def destroy(self): self._w.destroy()
    def winfo_width(self): return self._w.winfo_width()
    def winfo_height(self): return self._w.winfo_height()
    def after(self, ms, func=None, *args): return self._w.after(ms, func, *args)
    def update(self): self._w.update()
    def update_idletasks(self): self._w.update_idletasks()
class _Root(_Widget):
    def title(self, text=None):
        if text is None: return self._w.title()
        self._w.title(str(text))
    def geometry(self, spec=None):
        if spec is None: return self._w.geometry()
        self._w.geometry(str(spec))
    def resizable(self, width=None, height=None): return self._w.resizable(width, height)
    def minsize(self, width=None, height=None): return self._w.minsize(width, height)
    def maxsize(self, width=None, height=None): return self._w.maxsize(width, height)
    def protocol(self, name, func=None): return self._w.protocol(name, func)
    def mainloop(self): self._w.mainloop()
    def quit(self): self._w.quit()
    def withdraw(self): self._w.withdraw()
    def deiconify(self): self._w.deiconify()
def _dialog(root, title, text, buttons):
    """Modal message dialog; returns the pressed button label."""; own = root is None
    if own:
        root = tk.Tk(); root.withdraw()
    win = tk.Toplevel(root); win.title(str(title)); result = {"value": buttons[0]}; done = {"flag": False}
    tk.Label(win, text=str(text), padx=16, pady=12, wraplength=420, justify="left").pack()
    def choose(label): result["value"] = label; done["flag"] = True
    row = tk.Frame(win); row.pack(pady=8)
    for label in buttons:
        tk.Button(row, text=label, width=10, command=lambda label=label: choose(label) ).pack(side="left", padx=4)
    win.protocol("WM_DELETE_WINDOW", lambda: choose(buttons[0]))
    try:
        win.grab_set()
    except Exception:
        pass
    win.focus_set()
    while not done["flag"]:
        if not win.winfo_exists(): break
        try:
            root.update()
        except Exception:
            break
        _time.sleep(0.01)
    try:
        win.destroy()
    except Exception:
        pass
    if own:
        try:
            root.destroy()
        except Exception:
            pass
    return result["value"]
# --- pygame ---
QUIT = 256; KEYDOWN = 768; KEYUP = 769; MOUSEMOTION = 1024; MOUSEBUTTONDOWN = 1025; MOUSEBUTTONUP = 1026
K_BACKSPACE = 8; K_TAB = 9; K_RETURN = 13; K_ESCAPE = 27; K_SPACE = 32; K_DELETE = 127
K_UP = 1073741906; K_DOWN = 1073741905; K_RIGHT = 1073741903; K_LEFT = 1073741904; K_LSHIFT = 1073742049
K_RSHIFT = 1073742053; K_LCTRL = 1073742048; K_RCTRL = 1073742052; K_LALT = 1073742050; K_RALT = 1073742054
_PG_KEYS = {}
for _i in range(26): _PG_KEYS["K_" + chr(97 + _i)] = 97 + _i
for _i in range(10): _PG_KEYS["K_" + str(_i)] = 48 + _i
for _i in range(1, 13): _PG_KEYS["K_F" + str(_i)] = 1073741881 + _i
_KEYSYMS = {"space": K_SPACE, "Return": K_RETURN, "Escape": K_ESCAPE, "BackSpace": K_BACKSPACE, "Tab": K_TAB,
    "Delete": K_DELETE, "Up": K_UP, "Down": K_DOWN, "Left": K_LEFT, "Right": K_RIGHT, "Shift_L": K_LSHIFT,
    "Shift_R": K_RSHIFT, "Control_L": K_LCTRL, "Control_R": K_RCTRL, "Alt_L": K_LALT, "Alt_R": K_RALT}
_pg = {"root": None, "canvas": None, "screen": None, "queue": [], "keys": {}, "mouse": (0, 0), "buttons": [0, 0, 0],
    "caption": "pygame", "size": (640, 480)}
class Rect(object):
    def __init__(self, *args):
        if len(args) == 1:
            args = tuple(args[0])
        elif len(args) == 2: args = (args[0][0], args[0][1], args[1][0], args[1][1])
        self.x = int(args[0]); self.y = int(args[1]); self.w = int(args[2]); self.h = int(args[3])
        self.width = self.w; self.height = self.h; self.left = self.x; self.top = self.y; self.right = self.x + self.w
        self.bottom = self.y + self.h; self.centerx = self.x + self.w // 2; self.centery = self.y + self.h // 2
        self.center = (self.centerx, self.centery); self.topleft = (self.x, self.y); self.size = (self.w, self.h)
    def copy(self): return Rect(self.x, self.y, self.w, self.h)
    def move(self, dx, dy): return Rect(self.x + dx, self.y + dy, self.w, self.h)
    def collidepoint(self, *args):
        if len(args) == 1:
            px, py = args[0][0], args[0][1]
        else:
            px, py = args[0], args[1]
        return self.x <= px < self.x + self.w and \
            self.y <= py < self.y + self.h
    def colliderect(self, other):
        o = _rect_tuple(other)
        return self.x < o[0] + o[2] and o[0] < self.x + self.w and \
            self.y < o[1] + o[3] and o[1] < self.y + self.h
    def __repr__(self): return "<rect(%d, %d, %d, %d)>" % (self.x, self.y, self.w, self.h)
def _rect_tuple(rect):
    if isinstance(rect, Rect): return (rect.x, rect.y, rect.w, rect.h)
    return (int(rect[0]), int(rect[1]), int(rect[2]), int(rect[3]))
class _PgEvent(object):
    def __init__(self, type_, **kw):
        self.type = type_; self.key = kw.get("key", 0); self.unicode = kw.get("unicode", "")
        self.pos = kw.get("pos", (0, 0)); self.button = kw.get("button", 0); self.rel = kw.get("rel", (0, 0))
        self.buttons = kw.get("buttons", (0, 0, 0)); self.mod = kw.get("mod", 0); self.dict = kw
    def __repr__(self): return "<Event(%d)>" % self.type
def _pg_render(op, dx, dy):
    canvas = _pg["canvas"]
    if canvas is None: return
    kind = op[0]
    if kind == "rect":
        x, y, w, h = op[2] + dx, op[3] + dy, op[4], op[5]
        if op[6]:
            canvas.create_rectangle(x, y, x + w, y + h, fill="", outline=_hex(op[1]), width=op[6])
        else:
            canvas.create_rectangle(x, y, x + w, y + h, fill=_hex(op[1]), outline=_hex(op[1]))
    elif kind == "oval":
        x, y, w, h = op[2] + dx, op[3] + dy, op[4], op[5]
        if op[6]:
            canvas.create_oval(x, y, x + w, y + h, fill="", outline=_hex(op[1]), width=op[6])
        else:
            canvas.create_oval(x, y, x + w, y + h, fill=_hex(op[1]), outline=_hex(op[1]))
    elif kind == "line":
        canvas.create_line(op[2] + dx, op[3] + dy, op[4] + dx, op[5] + dy, fill=_hex(op[1]), width=op[6])
    elif kind == "text":
        canvas.create_text(op[2] + dx, op[3] + dy, text=op[1], fill=_hex(op[4]), font=op[5], anchor="nw")
    elif kind == "blit":
        for sub in op[1]._ops: _pg_render(sub, dx + op[2], dy + op[3])
class Surface(object):
    def __init__(self, size, flags=0, depth=0, masks=None):
        self._w = int(size[0]); self._h = int(size[1]); self._ops = []; self._screen = False; self._alpha = 255
    def get_width(self): return self._w
    def get_height(self): return self._h
    def get_size(self): return (self._w, self._h)
    def get_rect(self, **kw):
        rect = Rect(0, 0, self._w, self._h)
        if "center" in kw:
            rect = Rect(kw["center"][0] - self._w // 2, kw["center"][1] - self._h // 2, self._w, self._h)
        elif "topleft" in kw:
            rect = Rect(kw["topleft"][0], kw["topleft"][1], self._w, self._h)
        elif "midbottom" in kw:
            rect = Rect(kw["midbottom"][0] - self._w // 2, kw["midbottom"][1] - self._h, self._w, self._h)
        return rect
    def fill(self, color, rect=None, special_flags=0):
        if rect is None:
            self._ops = [("rect", color, 0, 0, self._w, self._h, 0)]
            if self._screen and _pg["canvas"] is not None:
                _pg["canvas"].delete("all"); _pg["canvas"].configure(bg=_hex(color))
            return Rect(0, 0, self._w, self._h)
        r = _rect_tuple(rect); _pg_draw(self, ("rect", color, r[0], r[1], r[2], r[3], 0))
        return Rect(r)
    def blit(self, source, dest, area=None, special_flags=0):
        if isinstance(dest, Rect):
            dx, dy = dest.x, dest.y
        else:
            dx, dy = int(dest[0]), int(dest[1])
        _pg_draw(self, ("blit", source, dx, dy))
        return Rect(dx, dy, source.get_width(), source.get_height())
    def copy(self): surf = Surface((self._w, self._h)); surf._ops = list(self._ops); return surf
    def convert(self, *args): return self
    def convert_alpha(self, *args): return self
    def set_alpha(self, alpha, flags=0): self._alpha = alpha
    def get_alpha(self): return self._alpha
def _pg_draw(surface, op):
    surface._ops.append(op)
    if surface._screen: _pg_render(op, 0, 0)
    return op
def _pg_keycode(event):
    keysym = getattr(event, "keysym", "") or ""
    if keysym in _KEYSYMS: return _KEYSYMS[keysym]
    if len(keysym) == 1: return ord(keysym.lower())
    if keysym.startswith("F") and keysym[1:].isdigit(): return 1073741881 + int(keysym[1:])
    if keysym.startswith("KP_") and len(keysym) == 4: return ord(keysym[3])
    char = getattr(event, "char", "") or ""
    if len(char) == 1: return ord(char.lower())
    return 0
def _pg_pump():
    root = _pg["root"]
    if root is not None:
        try:
            root.update()
        except Exception:
            _pg["root"] = None; _pg["queue"].append(_PgEvent(QUIT))
def _pg_init(*args, **kw): return (5, 0)
def _pg_quit():
    root = _pg["root"]; _pg["root"] = None; _pg["canvas"] = None; _pg["screen"] = None; _pg["queue"] = []
    _pg["keys"] = {}
    if root is not None:
        try:
            root.destroy()
        except Exception:
            pass
def _pg_get_init(): return _pg["screen"] is not None
def _pg_set_mode(size=(0, 0), flags=0, depth=0, display=0, vsync=0):
    width = int(size[0]) or 640; height = int(size[1]) or 480; _pg["size"] = (width, height)
    if _pg["root"] is None:
        root = tk.Tk(); root.title(_pg["caption"]); root.resizable(False, False)
        canvas = tk.Canvas(root, width=width, height=height, bg="black", highlightthickness=0); canvas.pack()
        _pg["root"] = root; _pg["canvas"] = canvas
        def on_key(down):
            def handler(event):
                code = _pg_keycode(event); _pg["keys"][code] = down
                _pg["queue"].append(_PgEvent( KEYDOWN if down else KEYUP, key=code, unicode=getattr(event, "char",
                    "") or ""))
            return handler
        def on_button(down):
            def handler(event):
                num = getattr(event, "num", 1)
                if 1 <= num <= 3: _pg["buttons"][num - 1] = 1 if down else 0
                _pg["mouse"] = (event.x, event.y)
                _pg["queue"].append(_PgEvent( MOUSEBUTTONDOWN if down else MOUSEBUTTONUP, pos=(event.x, event.y),
                    button=num))
            return handler
        def on_motion(event):
            old = _pg["mouse"]; _pg["mouse"] = (event.x, event.y)
            _pg["queue"].append(_PgEvent( MOUSEMOTION, pos=(event.x, event.y), rel=(event.x - old[0],
                event.y - old[1]), buttons=tuple(_pg["buttons"])))
        root.bind("<KeyPress>", on_key(True)); root.bind("<KeyRelease>", on_key(False))
        canvas.bind("<Button-1>", on_button(True)); canvas.bind("<Button-2>", on_button(True))
        canvas.bind("<Button-3>", on_button(True)); canvas.bind("<ButtonRelease-1>", on_button(False))
        canvas.bind("<ButtonRelease-2>", on_button(False)); canvas.bind("<ButtonRelease-3>", on_button(False))
        canvas.bind("<Motion>", on_motion)
        root.protocol("WM_DELETE_WINDOW", lambda: _pg["queue"].append(_PgEvent(QUIT))); canvas.focus_set()
    else:
        _pg["canvas"].configure(width=width, height=height)
    screen = Surface((width, height)); screen._screen = True; _pg["screen"] = screen; _pg_pump()
    return screen
def _pg_set_caption(title, icontitle=None):
    _pg["caption"] = str(title)
    if _pg["root"] is not None: _pg["root"].title(str(title))
def _pg_flip(): _pg_pump()
def _pg_event_get(eventtype=None):
    _pg_pump(); events = _pg["queue"]; _pg["queue"] = []
    if eventtype is None: return events
    return [e for e in events if e.type == eventtype]
def _pg_event_poll():
    _pg_pump()
    if _pg["queue"]: return _pg["queue"].pop(0)
    return _PgEvent(0)
def _pg_event_post(event): _pg["queue"].append(event)
def _pg_event_clear(eventtype=None): _pg["queue"] = []
class _Pressed(object):
    def __getitem__(self, code): return 1 if _pg["keys"].get(code) else 0
    def __len__(self): return 512
def _pg_draw_rect(surface, color, rect, width=0, border_radius=0):
    r = _rect_tuple(rect); _pg_draw(surface, ("rect", color, r[0], r[1], r[2], r[3], width))
    return Rect(r)
def _pg_draw_circle(surface, color, center, radius, width=0):
    r = int(radius); _pg_draw(surface, ("oval", color, int(center[0]) - r, int(center[1]) - r, r * 2, r * 2, width))
    return Rect(int(center[0]) - r, int(center[1]) - r, r * 2, r * 2)
def _pg_draw_line(surface, color, start, end, width=1):
    _pg_draw(surface, ("line", color, int(start[0]), int(start[1]), int(end[0]), int(end[1]), width))
    return Rect(min(start[0], end[0]), min(start[1], end[1]), abs(end[0] - start[0]), abs(end[1] - start[1]))
class _PgFont(object):
    def __init__(self, name, size, bold=False, italic=False):
        self._name = name or "Helvetica"; self._size = int(size) if size else 16; style = []
        if bold: style.append("bold")
        if italic: style.append("italic")
        self._tuple = (self._name, self._size) + tuple(style)
    def render(self, text, antialias, color, background=None):
        text = str(text); width, height = self.size(text); surf = Surface((max(width, 1), max(height, 1)))
        if background is not None: surf._ops.append(("rect", background, 0, 0, surf._w, surf._h, 0))
        surf._ops.append(("text", text, 0, 0, color, self._tuple))
        return surf
    def size(self, text): return (int(len(str(text)) * self._size * 0.6), int(self._size * 1.25))
    def get_height(self): return int(self._size * 1.25)
class _Clock(object):
    def __init__(self): self._last = _time.time(); self._fps = 0.0
    def tick(self, framerate=0):
        if framerate:
            target = 1.0 / float(framerate)
            while True:
                remain = target - (_time.time() - self._last)
                if remain <= 0: break
                _pg_pump(); _time.sleep(min(remain, 0.005))
        now = _time.time(); elapsed = now - self._last; self._last = now
        self._fps = 1.0 / elapsed if elapsed > 0 else 0.0
        return int(elapsed * 1000)
    def get_fps(self): return self._fps
class _NS(object): pass
_pg_display = _NS(); _pg_display.set_mode = _pg_set_mode; _pg_display.set_caption = _pg_set_caption
_pg_display.get_caption = lambda: (_pg["caption"], _pg["caption"]); _pg_display.flip = _pg_flip
_pg_display.update = lambda rect=None: _pg_flip(); _pg_display.get_surface = lambda: _pg["screen"]
_pg_display.Info = lambda: _NS(); _pg_event = _NS(); _pg_event.get = _pg_event_get; _pg_event.poll = _pg_event_poll
_pg_event.post = _pg_event_post; _pg_event.clear = _pg_event_clear; _pg_event.Event = _PgEvent; _pg_draw_ns = _NS()
_pg_draw_ns.rect = _pg_draw_rect; _pg_draw_ns.circle = _pg_draw_circle; _pg_draw_ns.line = _pg_draw_line
_pg_font_ns = _NS(); _pg_font_ns.SysFont = _PgFont; _pg_font_ns.Font = _PgFont; _pg_font_ns.init = lambda: None
_pg_font_ns.get_init = lambda: True; _pg_time_ns = _NS(); _pg_time_ns.Clock = _Clock
_pg_time_ns.wait = lambda ms: _time.sleep(ms / 1000.0); _pg_time_ns.delay = _pg_time_ns.wait
_pg_time_ns.get_ticks = lambda: int(_time.time() * 1000); _pg_key_ns = _NS()
_pg_key_ns.get_pressed = lambda: _Pressed(); _pg_key_ns.name = lambda code: chr(code) if 32 <= code < 127 else ""
_pg_mouse_ns = _NS(); _pg_mouse_ns.get_pos = lambda: _pg["mouse"]
_pg_mouse_ns.get_pressed = lambda: tuple(_pg["buttons"]); _pg_mouse_ns.set_visible = lambda visible: visible
# --- customtkinter ---
_ctk = {"mode": "dark", "theme": "blue"}
_CTK_PALETTES = {
    "dark": {"bg": "#242424", "frame": "#2b2b2b", "text": "#ffffff",
             "button": "#1f6aa5", "entry": "#343638",
             "placeholder": "#9e9e9e"},
    "light": {"bg": "#ebebeb", "frame": "#dbdbdb", "text": "#1a1a1a",
              "button": "#3b8ed0", "entry": "#f9f9fa",
              "placeholder": "#6e6e6e"}}
def _ctk_palette(): return _CTK_PALETTES.get(_ctk["mode"], _CTK_PALETTES["dark"])
def set_appearance_mode(mode):
    mode = str(mode).lower(); _ctk["mode"] = mode if mode in _CTK_PALETTES else "dark"
def get_appearance_mode(): return _ctk["mode"].capitalize()
def set_default_color_theme(theme): _ctk["theme"] = str(theme)
class CTkFont(object):
    def __init__(self, family=None, size=None, weight="normal", slant="roman", underline=False, overstrike=False):
        parts = [family or "Helvetica", int(size) if size else 13]
        if weight == "bold": parts.append("bold")
        if slant == "italic": parts.append("italic")
        self._tuple = tuple(parts)
    def configure(self, **kw):
        self.__init__(kw.get("family", self._tuple[0]), kw.get("size", self._tuple[1]), kw.get("weight", "normal"),
            kw.get("slant", "roman"))
class CTk(_Root):
    def __init__(self, fg_color=None, **kw):
        self._kw = dict(kw); self._w = tk.Tk(); self._w.configure(bg=_hex(fg_color) or _ctk_palette()["bg"])
        self._w.title("CTk")
        if "geometry" in kw: self._w.geometry(kw["geometry"])
class _CTkBase(_Widget):
    def _init(self, master, kw, defaults):
        self._kw = dict(kw); merged = dict(defaults); merged.update(_opts(kw))
        return merged
    def _master(self, master):
        parent = _parent_tk(master)
        if parent is None: raise RuntimeError("customtkinter widget needs a master")
        return parent
class CTkFrame(_CTkBase):
    def __init__(self, master=None, width=200, height=200, **kw):
        opts = self._init(master, kw, {"bg": _ctk_palette()["frame"], "width": width, "height": height})
        self._w = tk.Frame(self._master(master), **opts)
class CTkLabel(_CTkBase):
    def __init__(self, master=None, text="CTkLabel", **kw):
        opts = self._init(master, kw, {"bg": _ctk_palette()["bg"], "fg": _ctk_palette()["text"], "text": text})
        self._w = tk.Label(self._master(master), **opts)
class CTkButton(_CTkBase):
    def __init__(self, master=None, text="CTkButton", command=None, **kw):
        opts = self._init(master, kw, {
            "bg": _ctk_palette()["button"], "fg": "#ffffff",
            "text": text, "command": command, "relief": "flat",
            "activebackground": _ctk_palette()["button"],
            "activeforeground": "#ffffff", "bd": 0,
            "padx": 10, "pady": 5})
        self._w = tk.Button(self._master(master), **opts)
class CTkEntry(_CTkBase):
    def __init__(self, master=None, placeholder_text=None, **kw):
        self._placeholder = placeholder_text
        opts = self._init(master, kw, {"bg": _ctk_palette()["entry"], "fg": _ctk_palette()["text"],
            "insertbackground": _ctk_palette()["text"], "relief": "flat", "bd": 4})
        self._w = tk.Entry(self._master(master), **opts); self._showing_placeholder = False
        if placeholder_text:
            self._show_placeholder(); self._w.bind("<FocusIn>", self._on_focus_in)
            self._w.bind("<FocusOut>", self._on_focus_out)
    def _show_placeholder(self):
        self._w.delete(0, "end"); self._w.insert(0, self._placeholder)
        self._w.configure(fg=_ctk_palette()["placeholder"]); self._showing_placeholder = True
    def _on_focus_in(self, event=None):
        if self._showing_placeholder:
            self._w.delete(0, "end"); self._w.configure(fg=_ctk_palette()["text"]); self._showing_placeholder = False
    def _on_focus_out(self, event=None):
        if not self._w.get() and self._placeholder: self._show_placeholder()
    def get(self):
        if self._showing_placeholder: return ""
        return self._w.get()
    def insert(self, index, text): self._on_focus_in(); self._w.insert(index, text)
    def delete(self, first, last=None): self._w.delete(first, last)
    def configure(self, **kw):
        if "placeholder_text" in kw: self._placeholder = kw.pop("placeholder_text")
        _Widget.configure(self, **kw)
class CTkCheckBox(_CTkBase):
    def __init__(self, master=None, text="CTkCheckBox", command=None, variable=None, onvalue=1, offvalue=0, **kw):
        self._var = variable if variable is not None else tk.IntVar()
        opts = self._init(master, kw, { "bg": _ctk_palette()["bg"], "fg": _ctk_palette()["text"], "text": text,
            "command": command, "variable": self._var, "onvalue": onvalue, "offvalue": offvalue,
            "selectcolor": _ctk_palette()["button"], "activebackground": _ctk_palette()["bg"],
            "activeforeground": _ctk_palette()["text"]})
        self._w = tk.Checkbutton(self._master(master), **opts); self._onvalue = onvalue; self._offvalue = offvalue
    def get(self): return self._var.get()
    def select(self): self._var.set(self._onvalue)
    def deselect(self): self._var.set(self._offvalue)
    def toggle(self):
        if self._var.get() == self._onvalue:
            self.deselect()
        else:
            self.select()
# --- wx (wxPython) ---
ID_ANY = -1; VERTICAL = 8; HORIZONTAL = 4; EXPAND = 8192; ALL = 240; LEFT = 16
RIGHT = 32; TOP = 64; BOTTOM = 128; ALIGN_CENTER = 0; TE_PASSWORD = 2048; TE_MULTILINE = 32
TE_READONLY = 16; TE_PROCESS_ENTER = 1024; CB_READONLY = 16; DEFAULT_FRAME_STYLE = 541072960; OK = 4; CANCEL = 16
YES = 2; NO = 8; YES_NO = 10; ICON_INFORMATION = 2048; ICON_ERROR = 512
_wx = {"app": None, "root": None, "frames": []}
class _WxEventType(object):
    def __init__(self, name): self._name = name
    def __repr__(self): return "wx." + self._name
EVT_BUTTON = _WxEventType("EVT_BUTTON"); EVT_TEXT = _WxEventType("EVT_TEXT")
EVT_TEXT_ENTER = _WxEventType("EVT_TEXT_ENTER"); EVT_CHECKBOX = _WxEventType("EVT_CHECKBOX")
EVT_RADIOBUTTON = _WxEventType("EVT_RADIOBUTTON"); EVT_COMBOBOX = _WxEventType("EVT_COMBOBOX")
EVT_CLOSE = _WxEventType("EVT_CLOSE"); EVT_MENU = _WxEventType("EVT_MENU")
class WxEvent(object):
    def __init__(self, source=None, string=""):
        self._source = source; self._string = string; self._skipped = False
    def GetEventObject(self): return self._source
    def GetId(self): return getattr(self._source, "_id", ID_ANY)
    def GetString(self): return self._string
    def Skip(self, skip=True): self._skipped = skip
    def GetSkipped(self): return self._skipped
CommandEvent = WxEvent; CloseEvent = WxEvent
class Colour(object):
    def __init__(self, r=0, g=0, b=0, a=255):
        if isinstance(r, str):
            self._hex = r
        else:
            self._hex = _hex((r, g, b))
    def GetAsString(self): return self._hex
class Size(object):
    def __init__(self, width=0, height=0): self.width = width; self.height = height
    def __iter__(self): return iter([self.width, self.height])
class Point(object):
    def __init__(self, x=0, y=0): self.x = x; self.y = y
    def __iter__(self): return iter([self.x, self.y])
class _WxWindow(_Widget):
    def _setup(self, id_): self._id = id_; self._handlers = {}; self._sizer = None; self._label = ""
    def Bind(self, event_type, handler, source=None, id=None):
        target = source if source is not None else self; target._handlers[event_type] = handler
        target._wire(event_type)
        return True
    def Unbind(self, event_type, source=None):
        target = source if source is not None else self; target._handlers.pop(event_type, None)
    def _wire(self, event_type): pass
    def _fire(self, event_type, string=""):
        handler = self._handlers.get(event_type)
        if handler is not None: handler(WxEvent(self, string))
    def Show(self, show=True):
        if show:
            self._w.pack(fill="both", expand=True)
            try:
                self._w.deiconify()
            except Exception:
                pass
        else:
            try:
                self._w.withdraw()
            except Exception:
                self._w.pack_forget()
        return True
    def Hide(self): return self.Show(False)
    def SetLabel(self, label):
        self._label = str(label)
        try:
            self._w.configure(text=str(label))
        except Exception:
            pass
    def GetLabel(self): return self._label
    def SetTitle(self, title): self._label = str(title); self._w.title(str(title))
    def GetTitle(self): return self._w.title()
    def SetSize(self, *args):
        size = args[0] if len(args) == 1 else args
        try:
            self._w.geometry("%dx%d" % (int(size[0]), int(size[1])))
        except Exception:
            self._w.configure(width=int(size[0]), height=int(size[1]))
    def GetSize(self): return Size(self._w.winfo_width(), self._w.winfo_height())
    def SetPosition(self, pos): self._w.geometry("+%d+%d" % (int(pos[0]), int(pos[1])))
    def Centre(self, direction=None):
        try:
            self._w.update_idletasks(); x = (self._w.winfo_screenwidth() - self._w.winfo_width()) // 2
            y = (self._w.winfo_screenheight() - self._w.winfo_height()) // 2
            self._w.geometry("+%d+%d" % (max(x, 0), max(y, 0)))
        except Exception:
            pass
    Center = Centre
    def Enable(self, enable=True):
        try:
            self._w.configure(state="normal" if enable else "disabled")
        except Exception:
            pass
    def Disable(self): self.Enable(False)
    def SetFocus(self): self._w.focus_set()
    def SetBackgroundColour(self, colour): self._w.configure(bg=_hex(getattr(colour, "_hex", colour)))
    SetBackgroundColor = SetBackgroundColour
    def Refresh(self): self._w.update_idletasks()
    def Update(self): self._w.update_idletasks()
    def Destroy(self): self._w.destroy(); return True
    def Close(self, force=False):
        event = WxEvent(self); handler = self._handlers.get(EVT_CLOSE)
        if handler is not None and not force:
            handler(event)
            if not event.GetSkipped(): return False
        self.Destroy()
        if self in _wx["frames"]: _wx["frames"].remove(self)
        if not _wx["frames"] and _wx["app"] is not None: _wx["app"].ExitMainLoop()
        return True
    def SetSizer(self, sizer, delete_old=True): self._sizer = sizer; sizer._apply(self)
    def Layout(self):
        if self._sizer is not None: self._sizer._apply(self)
class BoxSizer(object):
    def __init__(self, orient=HORIZONTAL): self._orient = orient; self._items = []
    def Add(self, item, proportion=0, flag=0, border=0, user_data=None):
        self._items.append((item, proportion, flag, border))
        return item
    def AddSpacer(self, size): self._items.append((int(size), 0, 0, 0))
    def AddStretchSpacer(self, proportion=1): self._items.append((0, proportion, EXPAND, 0))
    def _apply(self, parent):
        side = "top" if self._orient == VERTICAL else "left"
        for item, proportion, flag, border in self._items:
            if isinstance(item, BoxSizer):
                item._apply(parent)  # nested sizers flatten (see header)
                continue
            if isinstance(item, int):
                spacer = tk.Frame(_parent_tk(parent), width=item, height=item); spacer.pack(side=side)
                continue
            fill = "both" if (flag & EXPAND or proportion) else "x" \
                if self._orient == VERTICAL else "y"
            item._w.pack(side=side, fill=fill, expand=bool(proportion),
                padx=border if flag & (LEFT | RIGHT | ALL) else 0, pady=border if flag & (TOP | BOTTOM | ALL) else 0)
class WxApp(object):
    def __init__(self, redirect=False, filename=None, **kw):
        self._kw = {}
        if _wx["root"] is None:
            root = tk.Tk(); root.withdraw(); _wx["root"] = root
        self._w = _wx["root"]; _wx["app"] = self; self._oninit_done = False
    def OnInit(self): return True
    def MainLoop(self):
        if not self._oninit_done:
            self._oninit_done = True
            if self.OnInit() is False: return 0
        _wx["root"].mainloop()
        return 0
    def ExitMainLoop(self):
        if _wx["root"] is not None: _wx["root"].quit()
    def SetTopWindow(self, frame): self._top = frame
    def GetTopWindow(self): return getattr(self, "_top", None)
def _wx_parent(parent):
    if parent is not None: return _parent_tk(parent)
    if _wx["root"] is None: WxApp()
    return _wx["root"]
class WxFrame(_WxWindow):
    def __init__(self, parent=None, id=ID_ANY, title="", pos=None, size=None, style=DEFAULT_FRAME_STYLE,
        name="frame"):
        self._kw = {}; self._setup(id); self._label = str(title)
        if parent is None and _wx["root"] is None:
            self._w = tk.Tk(); _wx["root"] = self._w; self._own_root = True
        else:
            self._w = tk.Toplevel(_wx_parent(parent)); self._own_root = False
        self._w.title(str(title))
        if size is not None and size[0] > 0: self._w.geometry("%dx%d" % (int(size[0]), int(size[1])))
        if pos is not None and pos[0] >= 0: self._w.geometry("+%d+%d" % (int(pos[0]), int(pos[1])))
        self._status = None; _wx["frames"].append(self); self._w.protocol("WM_DELETE_WINDOW", self._on_close)
    def _on_close(self): self.Close()
    def Show(self, show=True):
        if show:
            self._w.deiconify(); self._w.lift()
        else:
            self._w.withdraw()
        return True
    def CreateStatusBar(self, number=1, style=0, id=ID_ANY, name="statusbar"):
        self._status = tk.Label(self._w, text="", anchor="w", relief="sunken", bd=1)
        self._status.pack(side="bottom", fill="x")
        return self._status
    def SetStatusText(self, text, number=0):
        if self._status is None: self.CreateStatusBar()
        self._status.configure(text=str(text))
class WxPanel(_WxWindow):
    def __init__(self, parent=None, id=ID_ANY, pos=None, size=None, style=0, name="panel"):
        self._kw = {}; self._setup(id); opts = {}
        if size is not None and size[0] > 0: opts = {"width": int(size[0]), "height": int(size[1])}
        self._w = tk.Frame(_wx_parent(parent), **opts)
        if pos is not None: self._w.place(x=int(pos[0]), y=int(pos[1]))
class WxButton(_WxWindow):
    def __init__(self, parent=None, id=ID_ANY, label="", pos=None, size=None, style=0, name="button"):
        self._kw = {}; self._setup(id); self._label = str(label)
        self._w = tk.Button(_wx_parent(parent), text=str(label), command=lambda: self._fire(EVT_BUTTON))
        if pos is not None: self._w.place(x=int(pos[0]), y=int(pos[1]))
class WxStaticText(_WxWindow):
    def __init__(self, parent=None, id=ID_ANY, label="", pos=None, size=None, style=0, name="staticText"):
        self._kw = {}; self._setup(id); self._label = str(label)
        self._w = tk.Label(_wx_parent(parent), text=str(label), anchor="w", justify="left")
        if pos is not None: self._w.place(x=int(pos[0]), y=int(pos[1]))
    def SetLabel(self, label): self._label = str(label); self._w.configure(text=str(label))
class WxTextCtrl(_WxWindow):
    def __init__(self, parent=None, id=ID_ANY, value="", pos=None, size=None, style=0, name="text"):
        self._kw = {}; self._setup(id); self._multiline = bool(style & TE_MULTILINE)
        if self._multiline:
            self._w = tk.Text(_wx_parent(parent), width=40, height=6)
            if value: self._w.insert("1.0", str(value))
            self._w.bind("<KeyRelease>", lambda e: self._fire(EVT_TEXT, self.GetValue()))
        else:
            self._var = tk.StringVar(value=str(value))
            self._w = tk.Entry(_wx_parent(parent), textvariable=self._var, show="*" if style & TE_PASSWORD else "",
                state="readonly" if style & TE_READONLY else "normal")
            self._w.bind("<KeyRelease>", lambda e: self._fire(EVT_TEXT, self.GetValue()))
            self._w.bind("<Return>", lambda e: self._fire(EVT_TEXT_ENTER, self.GetValue()))
        if pos is not None: self._w.place(x=int(pos[0]), y=int(pos[1]))
    def GetValue(self):
        if self._multiline: return self._w.get("1.0", "end").rstrip("\n")
        return self._var.get()
    def SetValue(self, value):
        if self._multiline:
            self._w.delete("1.0", "end"); self._w.insert("1.0", str(value))
        else:
            self._var.set(str(value))
    def AppendText(self, text): self.SetValue(self.GetValue() + str(text))
    def Clear(self): self.SetValue("")
    def IsEmpty(self): return self.GetValue() == ""
class WxCheckBox(_WxWindow):
    def __init__(self, parent=None, id=ID_ANY, label="", pos=None, size=None, style=0, name="check"):
        self._kw = {}; self._setup(id); self._label = str(label); self._var = tk.IntVar()
        self._w = tk.Checkbutton( _wx_parent(parent), text=str(label), variable=self._var,
            command=lambda: self._fire(EVT_CHECKBOX))
    def GetValue(self): return bool(self._var.get())
    def SetValue(self, value): self._var.set(1 if value else 0)
    IsChecked = GetValue
def MessageBox(message, caption="Message", style=OK, parent=None, x=-1, y=-1):
    root = _parent_tk(parent) if parent is not None else _wx["root"]
    if style & YES_NO:
        answer = _dialog(root, caption, message, ["Yes", "No"])
        return YES if answer == "Yes" else NO
    if style & CANCEL:
        answer = _dialog(root, caption, message, ["OK", "Cancel"])
        return OK if answer == "OK" else CANCEL
    _dialog(root, caption, message, ["OK"])
    return OK
def CallAfter(callable_, *args, **kw):
    if _wx["root"] is not None: _wx["root"].after(1, lambda: callable_(*args, **kw))
def GetApp(): return _wx["app"]
# --- PySimpleGUI ---
WIN_CLOSED = None; WINDOW_CLOSED = None; TIMEOUT_KEY = "__TIMEOUT__"; _sg = {"theme": None, "root": None}
def theme(name=None):
    if name is not None: _sg["theme"] = str(name)
    return _sg["theme"]
def set_options(**kw): _sg.update(kw)
class _SgElement(object):
    _kind = "element"
    def __init__(self, key=None, size=(None, None), font=None, text_color=None, background_color=None, visible=True,
        disabled=False, **kw):
        self.key = key; self._size = size; self._font = font; self._text_color = text_color
        self._bg = background_color; self._visible = visible; self._disabled = disabled; self._kw = kw; self._w = None
        self._window = None; self._var = None
    def _common(self):
        opts = {}
        if self._font: opts["font"] = _font(self._font)
        if self._text_color: opts["fg"] = _hex(self._text_color)
        if self._bg: opts["bg"] = _hex(self._bg)
        if self._size and self._size[0]: opts["width"] = int(self._size[0])
        if self._disabled: opts["state"] = "disabled"
        return opts
    def _build(self, parent, window): raise NotImplementedError(self._kind)
    def _finish(self, window):
        self._window = window
        if not self._visible: self._w.pack_forget()
        return self._w
    def update(self, value=None, text=None, visible=None, disabled=None, **kw):
        if visible is not None:
            self._visible = visible
            if self._w is not None:
                if visible:
                    self._w.pack(side="left", padx=3, pady=3)
                else:
                    self._w.pack_forget()
        if disabled is not None and self._w is not None:
            try:
                self._w.configure( state="disabled" if disabled else "normal")
            except Exception:
                pass
        shown = text if text is not None else value
        if shown is not None: self._set(shown)
    def _set(self, value):
        if self._var is not None:
            self._var.set(value)
        elif self._w is not None:
            try:
                self._w.configure(text=str(value))
            except Exception:
                pass
    def get(self):
        if self._var is not None: return self._var.get()
        return None
    def bind(self, bind_string, key_modifier=None):
        if self._w is not None and self._window is not None:
            event_key = self.key; self._w.bind(bind_string, lambda e: self._window._post(event_key))
class SgText(_SgElement):
    _kind = "text"
    def __init__(self, text="", key=None, **kw):
        _SgElement.__init__(self, key=key, **kw); self._text = str(text)
    def _build(self, parent, window):
        opts = self._common(); opts["text"] = self._text; opts["anchor"] = "w"; self._w = tk.Label(parent, **opts)
        return self._finish(window)
    def _set(self, value):
        self._text = str(value)
        if self._w is not None: self._w.configure(text=self._text)
Txt = SgText
class SgButton(_SgElement):
    _kind = "button"
    def __init__(self, button_text="", key=None, button_color=None, bind_return_key=False, **kw):
        _SgElement.__init__(self, key=key, **kw); self._text = str(button_text); self._button_color = button_color
        self._bind_return = bind_return_key
    def _build(self, parent, window):
        opts = self._common(); opts["text"] = self._text
        if self._button_color:
            if isinstance(self._button_color, (list, tuple)):
                opts["fg"] = _hex(self._button_color[0])
                if len(self._button_color) > 1:
                    opts["bg"] = _hex(self._button_color[1])
            else:
                opts["bg"] = _hex(self._button_color)
        event_key = self.key if self.key is not None else self._text
        opts["command"] = lambda: window._post(event_key); self._w = tk.Button(parent, **opts)
        if self._bind_return: window._root.bind("<Return>", lambda e: window._post(event_key))
        return self._finish(window)
Btn = SgButton
class SgInput(_SgElement):
    _kind = "input"
    def __init__(self, default_text="", key=None, password_char="", enable_events=False, **kw):
        _SgElement.__init__(self, key=key, **kw); self._default = str(default_text); self._password = password_char
        self._enable_events = enable_events
    def _build(self, parent, window):
        self._var = tk.StringVar(value=self._default); opts = self._common(); opts["textvariable"] = self._var
        opts["show"] = self._password
        if "width" not in opts: opts["width"] = 25
        self._w = tk.Entry(parent, **opts)
        if self._enable_events:
            event_key = self.key; self._w.bind("<Return>", lambda e: window._post(event_key))
            self._w.bind("<KeyRelease>", lambda e: window._post(event_key))
        return self._finish(window)
InputText = SgInput; In = SgInput
class SgCheckbox(_SgElement):
    _kind = "checkbox"
    def __init__(self, text="", default=False, key=None, enable_events=False, **kw):
        _SgElement.__init__(self, key=key, **kw); self._text = str(text); self._default = default
        self._enable_events = enable_events
    def _build(self, parent, window):
        self._var = tk.BooleanVar(value=bool(self._default)); opts = self._common(); opts["text"] = self._text
        opts["variable"] = self._var
        if self._enable_events:
            event_key = self.key; opts["command"] = lambda: window._post(event_key)
        self._w = tk.Checkbutton(parent, **opts)
        return self._finish(window)
class Window(object):
    def __init__(self, title="", layout=None, finalize=False, size=(None, None), location=(None, None),
        resizable=False, modal=False, **kw):
        self._title = str(title); self._layout = layout or []; self._size = size; self._location = location
        self._resizable = resizable; self._root = None; self._queue = []; self._elements = {}
        self._value_elements = []; self._closed = False; self._built = False
        if finalize: self.finalize()
    def finalize(self):
        if self._built: return self
        self._root = tk.Tk(); _sg["root"] = self._root; self._root.title(self._title)
        if self._size and self._size[0]:
            self._root.geometry("%dx%d" % (int(self._size[0]), int(self._size[1] or 200)))
        if self._location and self._location[0] is not None:
            self._root.geometry("+%d+%d" % (int(self._location[0]), int(self._location[1])))
        self._root.resizable(bool(self._resizable), bool(self._resizable))
        self._root.protocol("WM_DELETE_WINDOW", lambda: self._post(WIN_CLOSED))
        self._build_layout(self._layout, self._root); self._built = True; self._root.update_idletasks()
        return self
    def _build_layout(self, layout, parent):
        for row in layout:
            if isinstance(row, _SgElement): row = [row]
            row_frame = tk.Frame(parent); row_frame.pack(side="top", fill="x", anchor="w")
            for element in row:
                if not isinstance(element, _SgElement): element = SgText(str(element))
                widget = element._build(row_frame, self)
                if element._visible: widget.pack(side="left", padx=3, pady=3)
                if element.key is not None: self._elements[element.key] = element
                if element._kind in ("input", "checkbox", "radio", "multiline", "combo", "slider"):
                    self._value_elements.append(element)
    def _post(self, event): self._queue.append(event)
    def _values(self):
        values = {}; auto = 0
        for element in self._value_elements:
            key = element.key
            if key is None:
                key = auto; auto += 1
            values[key] = element.get()
        return values
    def read(self, timeout=None, timeout_key=TIMEOUT_KEY):
        self.finalize()
        if timeout is not None and timeout <= 0:
            self._root.update()
            if self._queue: return (self._queue.pop(0), self._values())
            return (timeout_key, self._values())
        deadline = None
        if timeout is not None: deadline = _time.time() + timeout / 1000.0
        while not self._queue:
            if deadline is not None and _time.time() >= deadline: return (timeout_key, self._values())
            try:
                self._root.update()
            except Exception:
                return (WIN_CLOSED, self._values())
            _time.sleep(0.01)
        return (self._queue.pop(0), self._values())
    def close(self):
        self._closed = True
        if self._root is not None:
            try:
                self._root.destroy()
            except Exception:
                pass
            self._root = None
    def refresh(self): self.finalize(); self._root.update()
    def __getitem__(self, key): self.finalize(); return self._elements[key]
def popup(*args, **kw):
    text = "\n".join([str(a) for a in args]); _dialog(_sg["root"], kw.get("title", "Popup"), text, ["OK"])
def popup_ok(*args, **kw): popup(*args, **kw)
# --- Dear PyGui (dearpygui.dearpygui) ---
_dpg = {"root": None, "viewport": None, "items": {}, "counter": 0, "current": None, "running": False,
    "title": "Dear PyGui", "width": 800, "height": 600}
def _dpg_tag(tag, label):
    if tag is not None: return tag
    _dpg["counter"] += 1
    return "item_%d" % _dpg["counter"]
def _dpg_parent():
    if _dpg["current"] is not None: return _dpg["current"]
    if _dpg["root"] is None:
        create_viewport(); show_viewport()
    return _dpg["root"]
def create_context(): _dpg["items"] = {}; _dpg["counter"] = 0
def create_viewport(title="Dear PyGui", width=800, height=600, **kw):
    _dpg["title"] = str(title); _dpg["width"] = int(width); _dpg["height"] = int(height)
def setup_dearpygui(): pass
def show_viewport():
    if _dpg["root"] is None:
        root = tk.Tk(); root.title(_dpg["title"]); root.geometry("%dx%d" % (_dpg["width"], _dpg["height"]))
        _dpg["root"] = root; _dpg["running"] = True; root.protocol("WM_DELETE_WINDOW", _dpg_on_close)
        root.update_idletasks()
def _dpg_on_close(): _dpg["running"] = False; destroy_context()
def start_dearpygui(): show_viewport(); _dpg["running"] = True; _dpg["root"].mainloop(); _dpg["running"] = False
def destroy_context():
    root = _dpg["root"]; _dpg["root"] = None; _dpg["current"] = None; _dpg["items"] = {}; _dpg["running"] = False
    if root is not None:
        try:
            root.destroy()
        except Exception:
            pass
def is_dearpygui_running(): return bool(_dpg["running"] and _dpg["root"] is not None)
def render_dearpygui_frame():
    if _dpg["root"] is not None:
        try:
            _dpg["root"].update()
        except Exception:
            _dpg["running"] = False
def set_primary_window(window, value=True): pass
class _DpgWindow(object):
    def __init__(self, label="", tag=None, width=0, height=0, **kw):
        self._label = str(label); self._tag = _dpg_tag(tag, label); self._width = width; self._height = height
        self._frame = None; self._previous = None
    def _build(self):
        show_viewport(); frame = tk.LabelFrame(_dpg["root"], text=self._label)
        frame.pack(side="top", fill="both", expand=True, padx=4, pady=4); self._frame = frame
        _dpg["items"][self._tag] = {"widget": frame, "var": None, "kind": "window"}
        return self._tag
    def __enter__(self):
        self._build(); self._previous = _dpg["current"]; _dpg["current"] = self._frame
        return self._tag
    def __exit__(self, exc_type, exc, tb): _dpg["current"] = self._previous; return False
def window(label="", tag=None, **kw): return _DpgWindow(label=label, tag=tag, **kw)
def add_window(label="", tag=None, **kw):
    win = _DpgWindow(label=label, tag=tag, **kw); win._build(); _dpg["current"] = win._frame
    return win._tag
def _dpg_add(kind, widget, var, tag):
    _dpg["items"][tag] = {"widget": widget, "var": var, "kind": kind}
    return tag
def add_text(default_value="", label="", tag=None, **kw):
    tag = _dpg_tag(tag, label); text = str(default_value)
    if label: text = str(label) + (": " + text if text else "")
    widget = tk.Label(_dpg_parent(), text=text, anchor="w"); widget.pack(side="top", fill="x", padx=6, pady=2)
    return _dpg_add("text", widget, None, tag)
def add_button(label="", callback=None, tag=None, user_data=None, **kw):
    tag = _dpg_tag(tag, label)
    def on_click():
        if callback is not None:
            try:
                callback(tag, None, user_data)
            except TypeError:
                callback()
    widget = tk.Button(_dpg_parent(), text=str(label), command=on_click)
    widget.pack(side="top", anchor="w", padx=6, pady=2)
    return _dpg_add("button", widget, None, tag)
def add_input_text(label="", default_value="", tag=None, callback=None, password=False, multiline=False, **kw):
    tag = _dpg_tag(tag, label); parent = _dpg_parent()
    if label: tk.Label(parent, text=str(label), anchor="w").pack( side="top", fill="x", padx=6)
    var = tk.StringVar(value=str(default_value))
    widget = tk.Entry(parent, textvariable=var, show="*" if password else "")
    widget.pack(side="top", fill="x", padx=6, pady=2)
    if callback is not None: widget.bind("<Return>", lambda e: callback(tag, var.get(), None))
    return _dpg_add("input", widget, var, tag)
def add_checkbox(label="", default_value=False, tag=None, callback=None, **kw):
    tag = _dpg_tag(tag, label); var = tk.BooleanVar(value=bool(default_value))
    def on_toggle():
        if callback is not None: callback(tag, var.get(), None)
    widget = tk.Checkbutton(_dpg_parent(), text=str(label), variable=var, command=on_toggle)
    widget.pack(side="top", anchor="w", padx=6, pady=2)
    return _dpg_add("checkbox", widget, var, tag)
def _dpg_slider(label, default_value, min_value, max_value, tag, callback, is_int):
    tag = _dpg_tag(tag, label); parent = _dpg_parent()
    if label: tk.Label(parent, text=str(label), anchor="w").pack( side="top", fill="x", padx=6)
    var = tk.DoubleVar(value=float(default_value))
    widget = tk.Scale(parent, from_=min_value, to=max_value, orient="horizontal", variable=var,
        resolution=1 if is_int else 0.01)
    widget.pack(side="top", fill="x", padx=6, pady=2)
    if callback is not None:
        widget.configure(command=lambda v: callback( tag, int(float(v)) if is_int else float(v), None))
    return _dpg_add("slider_int" if is_int else "slider_float", widget, var, tag)
def add_slider_int(label="", default_value=0, min_value=0, max_value=100, tag=None, callback=None, **kw):
    return _dpg_slider(label, default_value, min_value, max_value, tag, callback, True)
def get_value(tag):
    item = _dpg["items"].get(tag)
    if item is None: raise KeyError("no such item: " + str(tag))
    if item["var"] is not None:
        value = item["var"].get()
        if item["kind"] == "slider_int": return int(value)
        return value
    try:
        return item["widget"].cget("text")
    except Exception:
        return None
def set_value(tag, value):
    item = _dpg["items"].get(tag)
    if item is None: raise KeyError("no such item: " + str(tag))
    if item["var"] is not None:
        item["var"].set(value)
    else:
        item["widget"].configure(text=str(value))
def does_item_exist(tag): return tag in _dpg["items"]
def delete_item(tag):
    item = _dpg["items"].pop(tag, None)
    if item is not None: item["widget"].destroy()
# --- Kivy ---
_kv = {"root": None, "app": None, "pending": [], "title": None, "size": (800, 600), "clearcolor": None}
class _KvWidget(object):
    def __init__(self, **kw):
        self._kw = dict(kw); self._w = None; self._parent = None; self._callbacks = {}
        self.size_hint = kw.get("size_hint", (1, 1)); self.width = kw.get("width", 100)
        self.height = kw.get("height", 100); self.pos = kw.get("pos", (0, 0)); self.opacity = kw.get("opacity", 1)
    def bind(self, **kw):
        for name in kw: self._callbacks.setdefault(name, []).append(kw[name])
    def _fire(self, name, *args):
        for callback in list(self._callbacks.get(name, [])): callback(self, *args)
    def _build(self, parent): raise NotImplementedError("widget")
    def _pack_into(self, parent, layout):
        expand = False; fill = None; hint = self.size_hint
        if layout == "vertical":
            if hint and hint[1]:
                expand = True; fill = "both"
            else:
                fill = "x"
        elif layout == "horizontal":
            if hint and hint[0]:
                expand = True; fill = "both"
            else:
                fill = "y"
        side = "top" if layout == "vertical" else "left"
        self._w.pack(side=side, fill=fill, expand=expand, padx=2, pady=2)
class KvLabel(_KvWidget):
    def __init__(self, text="", **kw):
        _KvWidget.__init__(self, **kw); self._text = str(text); self.font_size = kw.get("font_size", 14)
        self.color = kw.get("color")
    @property
    def text(self): return self._text
    @text.setter
    def text(self, value):
        self._text = str(value)
        if self._w is not None: self._w.configure(text=self._text)
    def _build(self, parent):
        opts = {"text": self._text, "font": ("Helvetica", int(self.font_size))}
        if self.color: opts["fg"] = _hex(self.color)
        self._w = tk.Label(parent, **opts)
        return self._w
class KvButton(_KvWidget):
    def __init__(self, text="", **kw):
        _KvWidget.__init__(self, **kw); self._text = str(text); self.font_size = kw.get("font_size", 14)
        self.background_color = kw.get("background_color"); self.color = kw.get("color")
        if "on_press" in kw: self.bind(on_press=kw["on_press"])
        if "on_release" in kw: self.bind(on_release=kw["on_release"])
    @property
    def text(self): return self._text
    @text.setter
    def text(self, value):
        self._text = str(value)
        if self._w is not None: self._w.configure(text=self._text)
    def _build(self, parent):
        opts = {"text": self._text, "font": ("Helvetica", int(self.font_size)), "command": self._on_click}
        if self.background_color: opts["bg"] = _hex(self.background_color)
        if self.color: opts["fg"] = _hex(self.color)
        self._w = tk.Button(parent, **opts)
        return self._w
    def _on_click(self): self._fire("on_press"); self._fire("on_release")
class KvTextInput(_KvWidget):
    def __init__(self, text="", hint_text="", multiline=True, password=False, **kw):
        _KvWidget.__init__(self, **kw); self._text = str(text); self.hint_text = str(hint_text)
        self.multiline = multiline; self.password = password
    @property
    def text(self):
        if self._w is not None:
            if self.multiline: return self._w.get("1.0", "end").rstrip("\n")
            return self._var.get()
        return self._text
    @text.setter
    def text(self, value):
        self._text = str(value)
        if self._w is not None:
            if self.multiline:
                self._w.delete("1.0", "end"); self._w.insert("1.0", self._text)
            else:
                self._var.set(self._text)
    def _build(self, parent):
        if self.multiline:
            self._w = tk.Text(parent, width=30, height=5)
            if self._text:
                self._w.insert("1.0", self._text)
        else:
            self._var = tk.StringVar(value=self._text)
            self._w = tk.Entry(parent, textvariable=self._var, show="*" if self.password else "")
            self._w.bind("<Return>", lambda e: self._fire("on_text_validate"))
        return self._w
class _KvLayout(_KvWidget):
    def __init__(self, **kw):
        _KvWidget.__init__(self, **kw); self.children = []; self.padding = kw.get("padding", 0)
        self.spacing = kw.get("spacing", 0)
    def add_widget(self, widget, index=0):
        widget._parent = self
        if index:
            self.children.insert(index, widget)
        else:
            self.children.append(widget)
        if self._w is not None:
            widget._build(self._w); self._place_child(widget)
    def remove_widget(self, widget):
        if widget in self.children: self.children.remove(widget)
        if widget._w is not None:
            widget._w.destroy(); widget._w = None
    def clear_widgets(self, children=None):
        for widget in list(self.children): self.remove_widget(widget)
    def _place_child(self, widget): widget._pack_into(self._w, "vertical")
    def _build(self, parent):
        self._w = tk.Frame(parent)
        for widget in self.children:
            widget._build(self._w); self._place_child(widget)
        return self._w
class BoxLayout(_KvLayout):
    def __init__(self, orientation="horizontal", **kw):
        _KvLayout.__init__(self, **kw); self.orientation = orientation
    def _place_child(self, widget):
        layout = "vertical" if self.orientation == "vertical" \
            else "horizontal"
        widget._pack_into(self._w, layout)
class _KvClock(object):
    def schedule_once(self, callback, timeout=0): return self._schedule(callback, timeout, False)
    def schedule_interval(self, callback, timeout): return self._schedule(callback, timeout, True)
    def _schedule(self, callback, timeout, repeat):
        entry = {"callback": callback, "timeout": timeout, "repeat": repeat, "cancelled": False}
        if _kv["root"] is None:
            _kv["pending"].append(entry)
        else:
            self._arm(entry)
        return entry
    def _arm(self, entry):
        def fire():
            if entry["cancelled"]: return
            entry["callback"](entry["timeout"])
            if entry["repeat"] and _kv["root"] is not None: self._arm(entry)
        _kv["root"].after(int(entry["timeout"] * 1000), fire)
    def unschedule(self, callback):
        for entry in _kv["pending"]:
            if entry["callback"] is callback: entry["cancelled"] = True
KvClock = _KvClock()
class _KvWindow(object):
    @property
    def size(self): return _kv["size"]
    @size.setter
    def size(self, value):
        _kv["size"] = (int(value[0]), int(value[1]))
        if _kv["root"] is not None: _kv["root"].geometry("%dx%d" % _kv["size"])
    @property
    def clearcolor(self): return _kv["clearcolor"]
    @clearcolor.setter
    def clearcolor(self, value):
        _kv["clearcolor"] = value
        if _kv["root"] is not None and value is not None: _kv["root"].configure(bg=_hex(value))
KvWindow = _KvWindow()
class KvApp(object):
    title = None
    def __init__(self, **kw):
        self._kw = dict(kw)
        if "title" in kw: self.title = kw["title"]
        self.root = None; _kv["app"] = self
    def build(self): return KvLabel(text="Hello world")
    def on_start(self): pass
    def on_stop(self): pass
    def run(self):
        root = tk.Tk(); _kv["root"] = root; root.title(self.title or type(self).__name__)
        root.geometry("%dx%d" % _kv["size"])
        if _kv["clearcolor"] is not None: root.configure(bg=_hex(_kv["clearcolor"]))
        self.root = self.build()
        if self.root is not None:
            self.root._build(root); self.root._w.pack(fill="both", expand=True)
        pending = _kv["pending"]; _kv["pending"] = []
        for entry in pending: KvClock._arm(entry)
        self.on_start(); root.mainloop(); _kv["root"] = None
    def stop(self):
        self.on_stop()
        if _kv["root"] is not None:
            _kv["root"].quit(); _kv["root"].destroy(); _kv["root"] = None
def _kv_run_touch_app(widget=None, **kw): app = KvApp(); app.build = lambda: widget; app.run()
def _kv_get_running_app(): return _kv["app"]
# --- Module tables: keys are importable names, values map attributes ---
_pygame_module = { "init": _pg_init, "quit": _pg_quit, "get_init": _pg_get_init, "display": _pg_display,
    "event": _pg_event, "draw": _pg_draw_ns, "font": _pg_font_ns, "time": _pg_time_ns, "key": _pg_key_ns,
    "mouse": _pg_mouse_ns, "Surface": Surface, "Rect": Rect, "QUIT": QUIT, "KEYDOWN": KEYDOWN, "KEYUP": KEYUP,
    "MOUSEMOTION": MOUSEMOTION, "MOUSEBUTTONDOWN": MOUSEBUTTONDOWN, "MOUSEBUTTONUP": MOUSEBUTTONUP,
    "K_BACKSPACE": K_BACKSPACE, "K_TAB": K_TAB, "K_RETURN": K_RETURN, "K_ESCAPE": K_ESCAPE, "K_SPACE": K_SPACE,
    "K_DELETE": K_DELETE, "K_UP": K_UP, "K_DOWN": K_DOWN, "K_LEFT": K_LEFT, "K_RIGHT": K_RIGHT, "K_LSHIFT": K_LSHIFT,
    "K_RSHIFT": K_RSHIFT, "K_LCTRL": K_LCTRL, "K_RCTRL": K_RCTRL, "K_LALT": K_LALT, "K_RALT": K_RALT,
    "version": _NS()}
_pygame_module["version"].ver = "2.5.0 (SagamiOS shim)"; _pygame_module.update(_PG_KEYS)
_pygame_locals = dict(_pygame_module)
_customtkinter_module = { "CTk": CTk, "CTkLabel": CTkLabel, "CTkButton": CTkButton,
    "CTkEntry": CTkEntry, "CTkCheckBox": CTkCheckBox, "CTkFrame": CTkFrame, "CTkFont": CTkFont, "set_appearance_mode": set_appearance_mode,
    "get_appearance_mode": get_appearance_mode, "set_default_color_theme": set_default_color_theme,
    "StringVar": tk.StringVar, "IntVar": tk.IntVar, "DoubleVar": tk.DoubleVar, "BooleanVar": tk.BooleanVar,
    "END": "end"}
_wx_module = { "App": WxApp, "Frame": WxFrame, "Panel": WxPanel, "Button": WxButton, "StaticText": WxStaticText,
    "TextCtrl": WxTextCtrl, "CheckBox": WxCheckBox, "BoxSizer": BoxSizer, "MessageBox": MessageBox,
    "CallAfter": CallAfter, "GetApp": GetApp, "Colour": Colour, "Color": Colour, "Size": Size, "Point": Point,
    "Event": WxEvent, "CommandEvent": CommandEvent, "CloseEvent": CloseEvent, "ID_ANY": ID_ANY, "VERTICAL": VERTICAL,
    "HORIZONTAL": HORIZONTAL, "EXPAND": EXPAND, "ALL": ALL, "LEFT": LEFT, "RIGHT": RIGHT, "TOP": TOP,
    "BOTTOM": BOTTOM, "ALIGN_CENTER": ALIGN_CENTER, "TE_PASSWORD": TE_PASSWORD, "TE_MULTILINE": TE_MULTILINE,
    "TE_READONLY": TE_READONLY, "TE_PROCESS_ENTER": TE_PROCESS_ENTER, "CB_READONLY": CB_READONLY,
    "DEFAULT_FRAME_STYLE": DEFAULT_FRAME_STYLE, "OK": OK, "CANCEL": CANCEL, "YES": YES, "NO": NO, "YES_NO": YES_NO,
    "ICON_INFORMATION": ICON_INFORMATION, "ICON_ERROR": ICON_ERROR, "EVT_BUTTON": EVT_BUTTON, "EVT_TEXT": EVT_TEXT,
    "EVT_TEXT_ENTER": EVT_TEXT_ENTER, "EVT_CHECKBOX": EVT_CHECKBOX, "EVT_RADIOBUTTON": EVT_RADIOBUTTON,
    "EVT_COMBOBOX": EVT_COMBOBOX, "EVT_CLOSE": EVT_CLOSE, "EVT_MENU": EVT_MENU}
_pysimplegui_module = { "Window": Window, "Text": SgText, "Txt": Txt, "Button": SgButton, "Btn": Btn,
    "Input": SgInput, "InputText": InputText, "In": In, "Checkbox": SgCheckbox, 
    "popup": popup, "popup_ok": popup_ok, "theme": theme,
    "set_options": set_options, "WIN_CLOSED": WIN_CLOSED, "WINDOW_CLOSED": WINDOW_CLOSED, "TIMEOUT_KEY": TIMEOUT_KEY}
_dearpygui_module = { "create_context": create_context, "create_viewport": create_viewport,
    "setup_dearpygui": setup_dearpygui, "show_viewport": show_viewport, "start_dearpygui": start_dearpygui,
    "destroy_context": destroy_context, "is_dearpygui_running": is_dearpygui_running,
    "render_dearpygui_frame": render_dearpygui_frame, "set_primary_window": set_primary_window, "window": window,
    "add_window": add_window, "add_text": add_text, "add_button": add_button, "add_input_text": add_input_text,
    "add_checkbox": add_checkbox, "add_slider_int": add_slider_int, 
    "get_value": get_value, "set_value": set_value, "does_item_exist": does_item_exist, "delete_item": delete_item, }
_kivy_app_module = {"App": KvApp, "runTouchApp": _kv_run_touch_app}
_kivy_module = {"app": _NS(), "uix": _NS(), "clock": _NS(), "core": _NS(), "__version__": "2.3.0 (SagamiOS shim)"}
_kivy_module["app"].App = KvApp; _kivy_module["clock"].Clock = KvClock; _kivy_module["core"].window = _NS()
_kivy_module["core"].window.Window = KvWindow
_GUI_MODULES = { "pygame": _pygame_module, "pygame.display": {"set_mode": _pg_set_mode,
    "set_caption": _pg_set_caption, "flip": _pg_flip, "update": _pg_flip, "get_surface": lambda: _pg["screen"]},
    "pygame.event": {"get": _pg_event_get, "poll": _pg_event_poll, "post": _pg_event_post, "clear": _pg_event_clear,
    "Event": _PgEvent}, "pygame.draw": {"rect": _pg_draw_rect, "circle": _pg_draw_circle, "line": _pg_draw_line,
    }, "pygame.font": {"SysFont": _PgFont, "Font": _PgFont},
    "pygame.time": {"Clock": _Clock, "get_ticks": _pg_time_ns.get_ticks, "wait": _pg_time_ns.wait},
    "pygame.key": {"get_pressed": _pg_key_ns.get_pressed}, "pygame.mouse": {"get_pos": _pg_mouse_ns.get_pos,
    "get_pressed": _pg_mouse_ns.get_pressed}, "pygame.locals": _pygame_locals, "customtkinter": _customtkinter_module,
    "wx": _wx_module, "PySimpleGUI": _pysimplegui_module, "dearpygui": _dearpygui_module,
    "dearpygui.dearpygui": _dearpygui_module, "kivy": _kivy_module, "kivy.app": _kivy_app_module,
    "kivy.uix.widget": {"Widget": _KvWidget}, "kivy.uix.label": {"Label": KvLabel},
    "kivy.uix.button": {"Button": KvButton}, "kivy.uix.textinput": {"TextInput": KvTextInput},
    "kivy.uix.boxlayout": {"BoxLayout": BoxLayout},
    "kivy.clock": {"Clock": KvClock}, "kivy.core.window": {"Window": KvWindow}, }
