# PyQt-compatible widgets and layouts (see pyqt_core.py header).
# Concatenated after pyqt_core.py into one module namespace.


def _align_anchor(alignment):
    value = int(alignment) if alignment is not None else 0
    if value & 0x0001:
        horizontal = "w"
    elif value & 0x0002:
        horizontal = "e"
    else:
        horizontal = ""
    if value & 0x0020:
        vertical = "n"
    elif value & 0x0040:
        vertical = "s"
    else:
        vertical = ""
    anchor = vertical + horizontal
    return anchor if anchor else "center"


# ------------------------------------------------------------------
# Style sheets: a Qt CSS subset.
#
# Selectors: bare declarations ("color: red"), ClassName (matches
# the class and its subclasses, as in Qt), .ClassName (exact class
# only), *, #objectName, combinations such as QPushButton#ok:hover,
# descendant ("QMainWindow QLabel") and child ("QWidget > QLabel")
# combinators, and comma-separated selector lists. Pseudo-states:
# :hover :pressed :disabled :enabled :checked :unchecked :focus
# :default :flat :read-only, plus Qt's :!name negation. Sub-controls
# (::indicator), attribute selectors ([flat="true"]) and sibling
# combinators are parsed and ignored, never misapplied to the widget
# itself. Unknown pseudo-states never match.
#
# Cascade: application rules, then ancestor widgets' rules from the
# outermost in, then the widget's own rules; within that, higher
# specificity wins (#id > class/pseudo-state > *). A bare declaration
# block applies only to the widget it was set on (to every widget
# when set on the application). Class rules set on a parent do
# cascade to matching children, as in Qt.
#
# Properties are all kept in widget._style_props after shorthand
# expansion. What reaches the screen is decided in
# QWidget._apply_stylesheet; see README.md for the honest split
# between drawn and merely stored properties.
# ------------------------------------------------------------------
_qt_app_style_rules = []

_CSS_PSEUDOS = ("hover", "pressed", "disabled", "enabled", "checked",
                "unchecked", "focus", "default", "flat", "read-only",
                "indeterminate", "selected", "active", "window",
                "horizontal", "vertical", "first", "last", "only-one")


def _css_strip_comments(text):
    out = ""
    rest = text
    while True:
        start = rest.find("/*")
        if start < 0:
            return out + rest
        end = rest.find("*/", start + 2)
        out += rest[:start]
        if end < 0:
            return out
        rest = rest[end + 2:]


def _css_split_top(text, separator):
    # Split on separator characters that are not inside (), [] or
    # quotes, so rgb(1, 2, 3) and [a="b,c"] stay in one piece.
    parts = []
    depth = 0
    quote = ""
    current = ""
    for char in text:
        if quote:
            current += char
            if char == quote:
                quote = ""
            continue
        if char in ("\"", "'"):
            quote = char
            current += char
        elif char in ("(", "["):
            depth += 1
            current += char
        elif char in (")", "]"):
            if depth > 0:
                depth -= 1
            current += char
        elif char == separator and depth == 0:
            parts.append(current)
            current = ""
        else:
            current += char
    parts.append(current)
    return parts


def _css_declarations(body):
    declarations = []
    for part in _css_split_top(body, ";"):
        if ":" not in part:
            continue
        name, value = part.split(":", 1)
        name = name.strip().lower()
        value = value.strip()
        if value.lower().endswith("!important"):
            value = value[:-10].strip()
        if name and value:
            declarations.append((name, value))
    return declarations


def _css_name_char(char):
    return char.isalnum() or char in ("-", "_")


def _css_parse_simple(token):
    # One compound selector such as QPushButton#ok:hover. Returns a
    # dict, or None for a form this layer does not apply (sub-control,
    # attribute selector, :not(...) and friends).
    simple = {"tag": None, "exact": False, "id": None, "pseudos": [],
              "bare": False}
    index = 0
    length = len(token)
    if index < length and token[index] == "*":
        simple["tag"] = "*"
        index += 1
    elif index < length and (token[index].isalpha()
                             or token[index] == "_"):
        start = index
        while index < length and _css_name_char(token[index]):
            index += 1
        simple["tag"] = token[start:index]
    while index < length:
        char = token[index]
        if char == "#" or char == ".":
            index += 1
            start = index
            while index < length and _css_name_char(token[index]):
                index += 1
            if start == index:
                return None
            if char == "#":
                simple["id"] = token[start:index]
            else:
                if simple["tag"] is not None:
                    return None
                simple["tag"] = token[start:index]
                simple["exact"] = True
        elif char == ":":
            index += 1
            if index < length and token[index] == ":":
                return None  # sub-control: not the widget itself
            negated = False
            if index < length and token[index] == "!":
                negated = True
                index += 1
            start = index
            while index < length and _css_name_char(token[index]):
                index += 1
            if start == index:
                return None
            name = token[start:index].lower()
            if index < length and token[index] == "(":
                return None
            simple["pseudos"].append(("!" if negated else "") + name)
        else:
            return None
    if simple["tag"] is None and simple["id"] is None \
            and not simple["pseudos"]:
        return None
    return simple


def _css_parse_selector(text):
    # A full selector: compound parts joined by descendant (space)
    # or child (>) combinators. Returns None when unsupported.
    tokens = text.replace(">", " > ").split()
    if not tokens:
        return None
    parts = []
    combinator = None
    specificity = 0
    pseudos = []
    for token in tokens:
        if token == ">":
            if not parts or combinator is not None:
                return None
            combinator = ">"
            continue
        if token in ("+", "~"):
            return None
        simple = _css_parse_simple(token)
        if simple is None:
            return None
        if parts and combinator is None:
            combinator = " "
        parts.append((combinator, simple))
        combinator = None
        if simple["id"] is not None:
            specificity += 100
        if simple["tag"] not in (None, "*"):
            specificity += 10
        specificity += 10 * len(simple["pseudos"])
        pseudos.extend(simple["pseudos"])
    if combinator is not None:
        return None
    return {"parts": parts, "specificity": specificity,
            "pseudos": pseudos, "bare": False}


def _parse_stylesheet(sheet):
    # Returns a list of rules: {"selectors": [...], "props": [...]}.
    # Bare declarations become one rule with a bare selector.
    text = _css_strip_comments(str(sheet))
    rules = []
    rest = text
    while rest.strip():
        brace = rest.find("{")
        if brace < 0:
            declarations = _css_declarations(rest)
            if declarations:
                rules.append({
                    "selectors": [{"parts": [(None, {
                        "tag": "*", "exact": False, "id": None,
                        "pseudos": [], "bare": True})],
                        "specificity": 0, "pseudos": [],
                        "bare": True}],
                    "props": declarations})
            break
        head = rest[:brace]
        close = rest.find("}", brace + 1)
        if close < 0:
            body = rest[brace + 1:]
            rest = ""
        else:
            body = rest[brace + 1:close]
            rest = rest[close + 1:]
        # Tolerate "color: red; QPushButton { ... }": leading bare
        # declarations before the selector proper.
        if ";" in head:
            segments = head.split(";")
            declarations = _css_declarations(";".join(segments[:-1]))
            if declarations:
                rules.append({
                    "selectors": [{"parts": [(None, {
                        "tag": "*", "exact": False, "id": None,
                        "pseudos": [], "bare": True})],
                        "specificity": 0, "pseudos": [],
                        "bare": True}],
                    "props": declarations})
            head = segments[-1]
        selectors = []
        for chunk in _css_split_top(head, ","):
            selector = _css_parse_selector(chunk.strip())
            if selector is not None:
                selectors.append(selector)
        declarations = _css_declarations(body)
        if selectors and declarations:
            rules.append({"selectors": selectors,
                          "props": declarations})
    return rules


def _stylesheet_colors(sheet):
    # Kept for compatibility: the first color/background-color/
    # background values found anywhere in the sheet.
    colors = {}
    for rule in _parse_stylesheet(sheet):
        for name, value in rule["props"]:
            if name in ("color", "background-color", "background") \
                    and name not in colors:
                colors[name] = value
    return colors


def _css_color(value):
    # Normalise a Qt colour to a tk colour string. Returns "" for
    # transparent (clear), None when no colour can be drawn.
    text = str(value).strip().lower()
    if not text or text in ("none", "transparent"):
        return ""
    if text.startswith("qlineargradient") \
            or text.startswith("qradialgradient") \
            or text.startswith("qconicalgradient"):
        # No gradient fill in this layer: use the first stop colour
        # as a flat approximation.
        marker = text.find("stop:")
        search = text[marker:] if marker >= 0 else text
        for token in search.replace(",", " ").replace(")", " ").split():
            color = _css_color(token)
            if color:
                return color
        return None
    if text.startswith("rgb(") or text.startswith("rgba("):
        inner = text[text.find("(") + 1:text.rfind(")")]
        channels = []
        for part in inner.split(",")[:3]:
            part = part.strip()
            try:
                if part.endswith("%"):
                    channels.append(int(float(part[:-1]) * 255 / 100))
                else:
                    channels.append(int(float(part)))
            except Exception:
                return None
        if len(channels) != 3:
            return None
        return "#%02x%02x%02x" % (max(0, min(255, channels[0])),
                                  max(0, min(255, channels[1])),
                                  max(0, min(255, channels[2])))
    if text.startswith("#"):
        digits = text[1:]
        for char in digits:
            if char not in "0123456789abcdef":
                return None
        if len(digits) in (3, 6):
            return text
        if len(digits) == 4:
            return "#" + digits[1:]  # Qt #ARGB: alpha dropped
        if len(digits) == 8:
            return "#" + digits[2:]  # Qt #AARRGGBB: alpha dropped
        return None
    if text.startswith("palette(") or text.startswith("url("):
        return None
    # A named colour; tk knows the common names, unknown ones are
    # rejected by config() and ignored there.
    for char in text:
        if not (char.isalpha() or char == " "):
            return None
    return text


def _css_background_color(value):
    # The background shorthand may carry repeat/position/url parts;
    # the colour token (or gradient) is what can be drawn.
    text = str(value).strip()
    lowered = text.lower()
    if lowered in ("none", "transparent"):
        return ""
    if "gradient(" in lowered:
        return _css_color(text)
    for token in _css_split_top(text.replace("/", " "), " "):
        color = _css_color(token)
        if color:
            return color
    return None


def _css_length(value):
    # A Qt length in pixels, or None. pt is converted at 96dpi and
    # em against a nominal 13px font; the fixed bitmap font does not
    # scale, so these only feed sizes and padding.
    text = str(value).strip().lower()
    factor = 1.0
    if text.endswith("px"):
        text = text[:-2]
    elif text.endswith("pt"):
        text = text[:-2]
        factor = 96.0 / 72.0
    elif text.endswith("em"):
        text = text[:-2]
        factor = 13.0
    try:
        return int(round(float(text) * factor))
    except Exception:
        return None


def _css_box(value):
    # padding/margin shorthand: 1 to 4 lengths, CSS order.
    lengths = []
    for token in str(value).split():
        length = _css_length(token)
        if length is None:
            return None
        lengths.append(length)
    if len(lengths) == 1:
        return (lengths[0], lengths[0], lengths[0], lengths[0])
    if len(lengths) == 2:
        return (lengths[0], lengths[1], lengths[0], lengths[1])
    if len(lengths) == 3:
        return (lengths[0], lengths[1], lengths[2], lengths[1])
    if len(lengths) == 4:
        return (lengths[0], lengths[1], lengths[2], lengths[3])
    return None


_CSS_BORDER_STYLES = ("none", "hidden", "solid", "dashed", "dotted",
                      "double", "groove", "ridge", "inset", "outset")


def _css_expand(computed, name, value):
    # Fold one declaration into the computed property dict, expanding
    # shorthands so later declarations override earlier parts.
    if name == "background":
        color = _css_background_color(value)
        if color is not None:
            computed["background-color"] = color
        computed["background"] = value
    elif name in ("background-color", "color", "selection-color",
                  "selection-background-color", "border-color",
                  "border-top-color", "border-right-color",
                  "border-bottom-color", "border-left-color",
                  "outline-color"):
        color = _css_color(value)
        computed[name] = color if color is not None else value
    elif name == "border":
        computed["border"] = value
        for token in _css_split_top(value, " "):
            lowered = token.strip().lower()
            if not lowered:
                continue
            if lowered in _CSS_BORDER_STYLES:
                computed["border-style"] = lowered
                if lowered in ("none", "hidden"):
                    computed["border-width"] = "0"
            elif _css_length(lowered) is not None:
                computed["border-width"] = lowered
            else:
                color = _css_color(token)
                if color:
                    computed["border-color"] = color
    elif name in ("padding", "margin"):
        box = _css_box(value)
        computed[name] = value
        if box is not None:
            computed[name + "-top"] = str(box[0])
            computed[name + "-right"] = str(box[1])
            computed[name + "-bottom"] = str(box[2])
            computed[name + "-left"] = str(box[3])
    elif name == "font":
        computed["font"] = value
        family = []
        for token in value.replace(",", " ").split():
            lowered = token.lower()
            if lowered in ("bold", "bolder", "normal", "lighter",
                           "100", "200", "300", "400", "500", "600",
                           "700", "800", "900"):
                computed["font-weight"] = lowered
            elif lowered in ("italic", "oblique"):
                computed["font-style"] = lowered
            elif _css_length(lowered) is not None and (
                    lowered.endswith("px") or lowered.endswith("pt")):
                computed["font-size"] = lowered
            else:
                family.append(token.strip("\"'"))
        if family:
            computed["font-family"] = " ".join(family)
    else:
        computed[name] = value


def _widget_class_names(widget):
    names = getattr(widget, "_style_class_names", None)
    if names is None:
        names = []
        try:
            for cls in type(widget).__mro__:
                names.append(cls.__name__)
        except Exception:
            names = [type(widget).__name__]
        widget._style_class_names = names
    return names


def _css_pseudo_matches(widget, name):
    negated = name.startswith("!")
    if negated:
        name = name[1:]
    enabled = getattr(widget, "_enabled", True)
    if name == "hover":
        result = bool(getattr(widget, "_style_hover", False)) \
            and enabled
    elif name == "pressed":
        result = (bool(getattr(widget, "_style_pressed", False))
                  or bool(getattr(widget, "_down", False))) and enabled
    elif name == "disabled":
        result = not enabled
    elif name == "enabled":
        result = bool(enabled)
    elif name == "checked":
        result = bool(getattr(widget, "_checked", False))
    elif name == "unchecked":
        result = not getattr(widget, "_checked", False)
    elif name == "focus":
        result = bool(getattr(widget, "_style_focus", False)) \
            and enabled
    elif name == "default":
        result = bool(getattr(widget, "_default", False))
    elif name == "flat":
        result = bool(getattr(widget, "_flat", False))
    elif name == "read-only":
        result = bool(getattr(widget, "_read_only", False))
    elif name == "window":
        result = bool(getattr(widget, "_is_window", False))
    else:
        result = False
    return (not result) if negated else result


def _css_simple_matches(widget, simple):
    tag = simple["tag"]
    if tag not in (None, "*"):
        names = _widget_class_names(widget)
        if simple["exact"]:
            if not names or names[0] != tag:
                return False
        elif tag not in names:
            return False
    if simple["id"] is not None \
            and getattr(widget, "_object_name", "") != simple["id"]:
        return False
    for pseudo in simple["pseudos"]:
        if not _css_pseudo_matches(widget, pseudo):
            return False
    return True


def _css_selector_matches(widget, selector):
    parts = selector["parts"]
    index = len(parts) - 1
    if not _css_simple_matches(widget, parts[index][1]):
        return False
    current = widget
    while index > 0:
        combinator = parts[index][0]
        index -= 1
        simple = parts[index][1]
        if combinator == ">":
            current = getattr(current, "_parent_qt", None)
            if current is None \
                    or not _css_simple_matches(current, simple):
                return False
        else:
            ancestor = getattr(current, "_parent_qt", None)
            current = None
            while ancestor is not None:
                if _css_simple_matches(ancestor, simple):
                    current = ancestor
                    break
                ancestor = getattr(ancestor, "_parent_qt", None)
            if current is None:
                return False
    return True


def _stylesheet_sources(widget):
    # (rules, owner) pairs in cascade order. Owner is None for the
    # application sheet; bare rules only apply for owner None or the
    # widget itself.
    sources = [(_qt_app_style_rules, None)]
    ancestors = []
    parent = getattr(widget, "_parent_qt", None)
    while parent is not None:
        ancestors.append(parent)
        parent = getattr(parent, "_parent_qt", None)
    ancestors.reverse()
    for ancestor in ancestors:
        rules = getattr(ancestor, "_style_rules", None)
        if rules:
            sources.append((rules, ancestor))
    own = getattr(widget, "_style_rules", None)
    if own:
        sources.append((own, widget))
    return sources


def _stylesheet_computed(widget):
    # Matching declarations folded by specificity, then source order.
    matched = []  # (specificity, sequence, props)
    sequence = 0
    for rules, owner in _stylesheet_sources(widget):
        for rule in rules:
            best = None
            for selector in rule["selectors"]:
                if selector["bare"] and owner is not None \
                        and owner is not widget:
                    continue
                if _css_selector_matches(widget, selector):
                    if best is None \
                            or selector["specificity"] > best:
                        best = selector["specificity"]
            if best is not None:
                # Bare declarations on the widget itself act like a
                # type selector for specificity purposes.
                if best == 0 and owner is widget:
                    best = 10
                matched.append((best, sequence, rule["props"]))
            sequence += 1
    computed = {}
    specificities = []
    for item in matched:
        if item[0] not in specificities:
            specificities.append(item[0])
    for specificity in sorted(specificities):
        for item in matched:
            if item[0] == specificity:
                for name, value in item[2]:
                    _css_expand(computed, name, value)
    return computed


def _stylesheet_needs_events(widget):
    for rules, owner in _stylesheet_sources(widget):
        for rule in rules:
            for selector in rule["selectors"]:
                for pseudo in selector["pseudos"]:
                    if pseudo.lstrip("!") in ("hover", "pressed",
                                              "focus"):
                        return True
    return False


def _stylesheet_refresh_all():
    alive = []
    for widget in list(_qt_widgets):
        try:
            if widget._w.winfo_exists():
                alive.append(widget)
                widget._apply_stylesheet()
        except Exception:
            pass
    while _qt_widgets:
        _qt_widgets.pop()
    _qt_widgets.extend(alive)


def _stylesheet_apply_app(sheet):
    global _qt_app_style_rules
    _qt_app_style_rules = _parse_stylesheet(sheet)
    # The root window takes its background from a bare, universal or
    # QWidget/QMainWindow rule, as a top-level widget would.
    if _qt_root is not None:
        background = None
        for rule in _qt_app_style_rules:
            for selector in rule["selectors"]:
                parts = selector["parts"]
                if len(parts) != 1 or parts[0][1]["pseudos"]:
                    continue
                tag = parts[0][1]["tag"]
                if selector["bare"] or tag in ("*", "QWidget",
                                               "QMainWindow"):
                    for name, value in rule["props"]:
                        if name == "background-color":
                            background = _css_color(value)
                        elif name == "background":
                            background = _css_background_color(value)
        if background:
            try:
                _qt_root.config(bg=background)
            except Exception:
                pass
    _stylesheet_refresh_all()


class QSizePolicy(object):
    Fixed = _enum("QSizePolicy.Fixed", 0)
    Minimum = _enum("QSizePolicy.Minimum", 1)
    Maximum = _enum("QSizePolicy.Maximum", 4)
    Preferred = _enum("QSizePolicy.Preferred", 5)
    Expanding = _enum("QSizePolicy.Expanding", 7)
    MinimumExpanding = _enum("QSizePolicy.MinimumExpanding", 3)
    Ignored = _enum("QSizePolicy.Ignored", 13)

    class Policy(object):
        Fixed = _enum("QSizePolicy.Fixed", 0)
        Minimum = _enum("QSizePolicy.Minimum", 1)
        Maximum = _enum("QSizePolicy.Maximum", 4)
        Preferred = _enum("QSizePolicy.Preferred", 5)
        Expanding = _enum("QSizePolicy.Expanding", 7)
        MinimumExpanding = _enum("QSizePolicy.MinimumExpanding", 3)
        Ignored = _enum("QSizePolicy.Ignored", 13)

    def __init__(self, horizontal=None, vertical=None):
        self._h = horizontal
        self._v = vertical

    def horizontalPolicy(self):
        return self._h

    def verticalPolicy(self):
        return self._v

    def setHorizontalStretch(self, stretch):
        self._h_stretch = int(stretch)

    def setVerticalStretch(self, stretch):
        self._v_stretch = int(stretch)


class QLayout(QObject):
    def __init__(self, parent=None):
        QObject.__init__(self, parent if isinstance(parent, QObject)
                         else None)
        self._container = None
        self._items = []
        self._margins = (8, 8, 8, 8)
        self._spacing = 6
        if parent is not None and hasattr(parent, "setLayout"):
            parent.setLayout(self)

    def setContentsMargins(self, left, top=None, right=None, bottom=None):
        if top is None:
            self._margins = (int(left), int(left), int(left), int(left))
        else:
            self._margins = (int(left), int(top), int(right), int(bottom))

    def contentsMargins(self):
        return self._margins

    def setSpacing(self, spacing):
        self._spacing = int(spacing)

    def spacing(self):
        return self._spacing

    def setAlignment(self, alignment):
        self._alignment = alignment

    def _set_container(self, container):
        self._container = container
        pending = self._items
        self._items = []
        for item in pending:
            self._apply(item)

    def _apply(self, item):
        raise NotImplementedError("QLayout._apply")

    def addWidget(self, widget, *args, **kwargs):
        item = ("widget", widget, args, kwargs)
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)
        return widget

    def addLayout(self, layout, *args, **kwargs):
        item = ("layout", layout, args, kwargs)
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)
        return layout

    def addItem(self, item):
        pass

    def addStretch(self, stretch=0):
        item = ("stretch", stretch, (), {})
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)

    def addSpacing(self, size):
        item = ("spacing", int(size), (), {})
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)

    def count(self):
        return len(self._items)

    def _pack_options(self, widget, stretch):
        expand = stretch > 0 or getattr(widget, "_expanding", False)
        return expand

    def _subframe(self):
        frame = tk.Frame(self._container)
        return frame


class QBoxLayout(QLayout):
    LeftToRight = _enum("QBoxLayout.LeftToRight", 0)
    RightToLeft = _enum("QBoxLayout.RightToLeft", 1)
    TopToBottom = _enum("QBoxLayout.TopToBottom", 2)
    BottomToTop = _enum("QBoxLayout.BottomToTop", 3)

    class Direction(object):
        LeftToRight = _enum("QBoxLayout.LeftToRight", 0)
        RightToLeft = _enum("QBoxLayout.RightToLeft", 1)
        TopToBottom = _enum("QBoxLayout.TopToBottom", 2)
        BottomToTop = _enum("QBoxLayout.BottomToTop", 3)

    def __init__(self, direction=None, parent=None):
        self._direction = direction
        QLayout.__init__(self, parent)

    def _vertical(self):
        return int(self._direction) in (2, 3) \
            if self._direction is not None else True

    def _apply(self, item):
        kind, value, args, kwargs = item
        left, top, right, bottom = self._margins
        vertical = self._vertical()
        if kind == "stretch":
            spacer = tk.Frame(self._container)
            if vertical:
                spacer.pack(side="top", fill="both", expand=True)
            else:
                spacer.pack(side="left", fill="both", expand=True)
            return
        if kind == "spacing":
            spacer = tk.Frame(self._container,
                              width=1 if vertical else value,
                              height=value if vertical else 1)
            spacer.pack(side="top" if vertical else "left")
            return
        stretch = int(args[0]) if args else int(kwargs.get("stretch", 0))
        if kind == "layout":
            frame = self._subframe()
            # A nested box only grows along the parent's direction:
            # an HBox row of buttons in a VBox keeps its hint height
            # (25px in real Qt) instead of soaking up spare height.
            frame.pack(side="top" if vertical else "left",
                       fill="x" if vertical else "y",
                       expand=not vertical and stretch > 0,
                       padx=(left, right) if vertical else (0, 0),
                       pady=(self._spacing // 2, self._spacing // 2)
                       if vertical else (top, bottom))
            value._set_container(frame)
            return
        widget = value
        expanding = getattr(widget, "_expanding", False)
        if vertical:
            # Stretch/expanding grows height only for expanding
            # widgets (lists, text); fixed-height widgets such as
            # buttons keep their hint height and just fill the width.
            expand = expanding or (stretch > 0 and
                                   not getattr(widget, "_v_fixed", False))
            widget._w.pack(in_=self._container, side="top",
                           fill="both" if expand else "x",
                           expand=expand, padx=(left, right),
                           pady=(self._spacing // 2, self._spacing // 2))
        else:
            # Stretch grows width only; height stays at the hint.
            grow = stretch > 0 or expanding
            widget._w.pack(in_=self._container, side="left",
                           fill="x" if grow else "",
                           expand=grow, pady=(0, 0),
                           padx=(self._spacing // 2, self._spacing // 2))
        widget._managed = True
        widget._visible = True


class QVBoxLayout(QBoxLayout):
    def __init__(self, parent=None):
        QBoxLayout.__init__(self, QBoxLayout.TopToBottom, parent)


class QHBoxLayout(QBoxLayout):
    def __init__(self, parent=None):
        QBoxLayout.__init__(self, QBoxLayout.LeftToRight, parent)


class QGridLayout(QLayout):
    def __init__(self, parent=None):
        QLayout.__init__(self, parent)
        self._row_stretch = {}
        self._col_stretch = {}

    def setRowStretch(self, row, stretch):
        self._row_stretch[int(row)] = int(stretch)
        if self._container is not None:
            self._container.grid_rowconfigure(int(row),
                                              weight=int(stretch))

    def setColumnStretch(self, column, stretch):
        self._col_stretch[int(column)] = int(stretch)
        if self._container is not None:
            self._container.grid_columnconfigure(int(column),
                                                 weight=int(stretch))

    def setHorizontalSpacing(self, spacing):
        self._spacing = int(spacing)

    def setVerticalSpacing(self, spacing):
        self._spacing = int(spacing)

    def _apply(self, item):
        kind, value, args, kwargs = item
        if kind in ("stretch", "spacing"):
            return
        row = int(args[0]) if len(args) > 0 else 0
        column = int(args[1]) if len(args) > 1 else 0
        rowspan = int(args[2]) if len(args) > 2 else 1
        colspan = int(args[3]) if len(args) > 3 else 1
        left, top, right, bottom = self._margins
        if kind == "layout":
            frame = self._subframe()
            frame.grid(row=row, column=column, rowspan=rowspan,
                       columnspan=colspan, sticky="nsew",
                       padx=(left, right), pady=(top, bottom))
            value._set_container(frame)
            return
        value._w.grid(in_=self._container, row=row, column=column, rowspan=rowspan,
                      columnspan=colspan, sticky="nsew",
                      padx=max(2, self._spacing // 2),
                      pady=max(2, self._spacing // 2))
        value._managed = True
        value._visible = True
        for col in self._col_stretch:
            self._container.grid_columnconfigure(
                col, weight=self._col_stretch[col])
        for r in self._row_stretch:
            self._container.grid_rowconfigure(
                r, weight=self._row_stretch[r])


class QFormLayout(QLayout):
    def __init__(self, parent=None):
        QLayout.__init__(self, parent)
        self._row = 0

    def addRow(self, label, field=None):
        item = ("row", (label, field), (), {})
        if self._container is None:
            self._items.append(item)
        else:
            self._apply(item)

    def _apply(self, item):
        kind, value, args, kwargs = item
        if kind == "widget":
            value._w.grid(in_=self._container, row=self._row, column=0, columnspan=2,
                          sticky="nsew", padx=6, pady=3)
            value._managed = True
            value._visible = True
            self._row += 1
            return
        if kind != "row":
            return
        label, field = value
        if isinstance(label, str):
            label = QLabel(label)
            # QLabel was created parentless; its tk widget already
            # lives under the root, grid still reparents visually in
            # this layer because geometry is computed from the grid
            # master chain at render time.
        label._w.grid(in_=self._container, row=self._row, column=0, sticky="e",
                      padx=6, pady=3)
        label._managed = True
        label._visible = True
        if field is not None:
            if hasattr(field, "_w"):
                field._w.grid(in_=self._container, row=self._row, column=1, sticky="nsew",
                              padx=6, pady=3)
                field._managed = True
                field._visible = True
            elif hasattr(field, "_set_container"):
                frame = self._subframe()
                frame.grid(row=self._row, column=1, sticky="nsew",
                           padx=6, pady=3)
                field._set_container(frame)
        self._container.grid_columnconfigure(1, weight=1)
        self._row += 1


class QSpacerItem(object):
    def __init__(self, width=0, height=0, *args):
        self._w = int(width)
        self._h = int(height)


# ------------------------------------------------------------------
# QWidget base
# ------------------------------------------------------------------
class QWidget(QObject):
    customContextMenuRequested = pyqtSignal(object)

    def __init__(self, parent=None, flags=None):
        QObject.__init__(self, parent)
        self._parent_qt = parent
        self._layout = None
        self._managed = False
        self._visible = False
        self._enabled = True
        self._title = getattr(self, "_title", "")
        self._tooltip = ""
        self._stylesheet = ""
        self._style_rules = []
        self._style_props = {}
        self._style_hover = False
        self._style_pressed = False
        self._style_focus = False
        self._style_bound = False
        self._style_defaults = None
        self._style_applied = {}
        self._font = QFont()
        self._palette = QPalette()
        self._expanding = False
        self._fixed_size = None
        self._min_size = (0, 0)
        self._max_size = (16777215, 16777215)
        self._geometry = (0, 0, 0, 0)
        self._window = None
        self._is_window = parent is None
        self._w = self._make_tk_widget(parent)
        self._bind_events()
        _qt_register_widget(self)
        # An application or ancestor style sheet set before this
        # widget existed applies from creation, as in Qt.
        if _qt_app_style_rules or len(_stylesheet_sources(self)) > 1:
            self._apply_stylesheet()

    def _make_tk_widget(self, parent):
        return tk.Frame(_parent_tk(parent))

    def _bind_events(self):
        cls = type(self)
        try:
            if cls.mousePressEvent is not QWidget.mousePressEvent:
                self._w.bind("<Button-1>", self._on_mouse_press)
            if cls.mouseReleaseEvent is not QWidget.mouseReleaseEvent:
                self._w.bind("<ButtonRelease-1>", self._on_mouse_release)
            if cls.mouseMoveEvent is not QWidget.mouseMoveEvent:
                self._w.bind("<Motion>", self._on_mouse_move)
            if cls.keyPressEvent is not QWidget.keyPressEvent:
                self._w.bind("<KeyPress>", self._on_key_press)
        except Exception:
            pass

    def _on_mouse_press(self, event):
        self.mousePressEvent(QMouseEvent(
            getattr(event, "x", 0), getattr(event, "y", 0),
            Qt.LeftButton))

    def _on_mouse_release(self, event):
        self.mouseReleaseEvent(QMouseEvent(
            getattr(event, "x", 0), getattr(event, "y", 0),
            Qt.LeftButton))

    def _on_mouse_move(self, event):
        self.mouseMoveEvent(QMouseEvent(
            getattr(event, "x", 0), getattr(event, "y", 0),
            Qt.NoButton))

    def _on_key_press(self, event):
        text = getattr(event, "char", "") or ""
        self.keyPressEvent(QKeyEvent(ord(text[0]) if text else 0, text))

    # Event handlers subclasses may override.
    def mousePressEvent(self, event):
        pass

    def mouseReleaseEvent(self, event):
        pass

    def mouseMoveEvent(self, event):
        pass

    def keyPressEvent(self, event):
        pass

    def paintEvent(self, event):
        pass

    def resizeEvent(self, event):
        pass

    def closeEvent(self, event):
        event.accept()

    def showEvent(self, event):
        pass

    def hideEvent(self, event):
        pass

    def event(self, event):
        return False

    # Layout
    def setLayout(self, layout):
        self._layout = layout
        layout._set_container(self._w)
        return layout

    def layout(self):
        return self._layout

    # Window / visibility
    def setWindowTitle(self, title):
        self._title = str(title)
        if self._window is not None:
            self._window.title(self._title)
        elif self._is_window and _qt_root is not None:
            _qt_root.title(self._title)

    def windowTitle(self):
        return self._title

    def setWindowIcon(self, icon):
        self._icon = icon

    def show(self):
        if not self._managed:
            if self._window is not None:
                self._w.pack(fill="both", expand=True)
                self._window.deiconify()
            elif self._is_window:
                self._claim_root()
                self._w.pack(fill="both", expand=True)
            else:
                self._w.pack(fill="both", expand=True)
            self._managed = True
        elif self._window is not None:
            self._window.deiconify()
        self._visible = True
        self.showEvent(QEvent(QEvent.Show))
        self._paint_if_needed()
        if _qt_root is not None:
            try:
                _qt_root.update_idletasks()
            except Exception:
                pass

    def _claim_root(self):
        global _qt_root_claimed
        if not _qt_root_claimed:
            _qt_root_claimed = True
            if self._title:
                _qt_root.title(self._title)
            if self._geometry[2] > 0:
                _qt_root.geometry("%dx%d" % (self._geometry[2],
                                             self._geometry[3]))

    def _paint_if_needed(self):
        if type(self).paintEvent is not QWidget.paintEvent:
            width = self.width() or self._geometry[2] or 400
            height = self.height() or self._geometry[3] or 300
            self.paintEvent(QPaintEvent(QRect(0, 0, width, height)))

    def showMaximized(self):
        self.show()

    def showFullScreen(self):
        self.show()

    def showMinimized(self):
        self.hide()

    def hide(self):
        if self._window is not None:
            self._window.withdraw()
        elif self._managed:
            try:
                self._w.pack_forget()
            except Exception:
                try:
                    self._w.grid_forget()
                except Exception:
                    pass
            self._managed = False
        self._visible = False
        self.hideEvent(QEvent(QEvent.Hide))

    def setVisible(self, visible):
        if visible:
            self.show()
        else:
            self.hide()

    def isVisible(self):
        return self._visible

    def isHidden(self):
        return not self._visible

    def close(self):
        event = QCloseEvent()
        if type(self).closeEvent is not QWidget.closeEvent:
            self.closeEvent(event)
            if not event.isAccepted():
                return False
        if self._window is not None:
            self._window.destroy()
            self._window = None
        elif self._is_window and _qt_root is not None:
            _qt_root.destroy()
        else:
            self.hide()
        self._visible = False
        return True

    def raise_(self):
        try:
            self._w.lift()
        except Exception:
            pass

    def lower(self):
        try:
            self._w.lower()
        except Exception:
            pass

    def activateWindow(self):
        self.raise_()

    def isWindow(self):
        return self._is_window

    def window(self):
        return self

    def parentWidget(self):
        return self._parent_qt

    # Geometry
    def resize(self, width, height=None):
        if isinstance(width, QSize):
            height = width.height()
            width = width.width()
        x, y, _w, _h = self._geometry
        self._geometry = (x, y, int(width), int(height))
        if self._is_window and _qt_root is not None \
                and self._window is None:
            _qt_root.geometry("%dx%d" % (int(width), int(height)))
        elif self._window is not None:
            self._window.geometry("%dx%d" % (int(width), int(height)))
        else:
            try:
                self._w.config(width=int(width), height=int(height))
            except Exception:
                pass
        self.resizeEvent(QResizeEvent(QSize(int(width), int(height))))

    def move(self, x, y=None):
        if isinstance(x, QPoint):
            y = x.y()
            x = x.x()
        _x, _y, w, h = self._geometry
        self._geometry = (int(x), int(y), w, h)
        if not self._is_window:
            self._w.place(x=int(x), y=int(y))
            self._managed = True
            self._visible = True

    def setGeometry(self, x, y=None, width=None, height=None):
        if isinstance(x, QRect):
            width = x.width()
            height = x.height()
            y = x.y()
            x = x.x()
        self._geometry = (int(x), int(y), int(width), int(height))
        if self._is_window:
            self.resize(int(width), int(height))
        else:
            self._w.place(x=int(x), y=int(y), width=int(width),
                          height=int(height))
            self._managed = True
            self._visible = True

    def geometry(self):
        return QRect(self._geometry[0], self._geometry[1],
                     self.width(), self.height())

    def width(self):
        try:
            value = self._w.winfo_width()
            if value > 1:
                return value
        except Exception:
            pass
        return self._geometry[2]

    def height(self):
        try:
            value = self._w.winfo_height()
            if value > 1:
                return value
        except Exception:
            pass
        return self._geometry[3]

    def size(self):
        return QSize(self.width(), self.height())

    def pos(self):
        return QPoint(self._geometry[0], self._geometry[1])

    def x(self):
        return self._geometry[0]

    def y(self):
        return self._geometry[1]

    def rect(self):
        return QRect(0, 0, self.width(), self.height())

    def setFixedSize(self, width, height=None):
        if isinstance(width, QSize):
            height = width.height()
            width = width.width()
        self._fixed_size = (int(width), int(height))
        self.resize(int(width), int(height))

    def setFixedWidth(self, width):
        self._fixed_size = (int(width), self._geometry[3])
        try:
            self._w.config(width=int(width))
        except Exception:
            pass

    def setFixedHeight(self, height):
        self._fixed_size = (self._geometry[2], int(height))
        try:
            self._w.config(height=int(height))
        except Exception:
            pass

    def setMinimumSize(self, width, height=None):
        if isinstance(width, QSize):
            height = width.height()
            width = width.width()
        self._min_size = (int(width), int(height))
        if self._is_window and _qt_root is not None:
            try:
                _qt_root.minsize(int(width), int(height))
            except Exception:
                pass

    def setMaximumSize(self, width, height=None):
        if isinstance(width, QSize):
            height = width.height()
            width = width.width()
        self._max_size = (int(width), int(height))

    def setMinimumWidth(self, width):
        self._min_size = (int(width), self._min_size[1])

    def setMinimumHeight(self, height):
        self._min_size = (self._min_size[0], int(height))

    def setMaximumWidth(self, width):
        self._max_size = (int(width), self._max_size[1])

    def setMaximumHeight(self, height):
        self._max_size = (self._max_size[0], int(height))

    def minimumSize(self):
        return QSize(self._min_size[0], self._min_size[1])

    def maximumSize(self):
        return QSize(self._max_size[0], self._max_size[1])

    def sizeHint(self):
        # Measured from real PyQt6/Fusion: QPushButton 80x25,
        # QLabel 17 high, QLineEdit/QComboBox/QProgressBar 25,
        # QCheckBox 22. The tk widget's requested size carries
        # those numbers (see py_tk_req_size). Style-sheet
        # min/max-width/height clamp the hint.
        try:
            width = self._w.winfo_reqwidth()
            height = self._w.winfo_reqheight()
        except Exception:
            width = max(self._geometry[2], 80)
            height = max(self._geometry[3], 25)
        width = max(self._min_size[0],
                    min(self._max_size[0], width))
        height = max(self._min_size[1],
                     min(self._max_size[1], height))
        return QSize(width, height)

    def adjustSize(self):
        pass

    def update(self):
        self._paint_if_needed()
        if _qt_root is not None:
            try:
                _qt_root.update_idletasks()
            except Exception:
                pass

    def repaint(self):
        self.update()

    # Appearance / state
    def setEnabled(self, enabled):
        self._enabled = bool(enabled)
        try:
            self._w.config(state="normal" if enabled else "disabled")
        except Exception:
            pass
        # :disabled / :enabled rules follow the state.
        self._style_state_changed()

    def isEnabled(self):
        return self._enabled

    def setDisabled(self, disabled):
        self.setEnabled(not disabled)

    def setStyleSheet(self, sheet):
        self._stylesheet = str(sheet)
        self._style_rules = _parse_stylesheet(sheet)
        # Class rules cascade to matching descendants, as in Qt.
        self._stylesheet_refresh()

    def styleSheet(self):
        return self._stylesheet

    def _style_state_changed(self):
        # checked/down/default/flat changed: :checked and friends
        # may start or stop matching.
        if hasattr(self, "_w") and (_qt_app_style_rules
                                    or len(_stylesheet_sources(self)) > 1):
            self._apply_stylesheet()

    def _stylesheet_refresh(self):
        # Re-apply to this widget and every registered descendant
        # (their cascade includes this widget's rules).
        if not hasattr(self, "_w"):
            return
        for widget in list(_qt_widgets):
            current = widget
            while current is not None:
                if current is self:
                    try:
                        if widget._w.winfo_exists():
                            widget._apply_stylesheet()
                    except Exception:
                        pass
                    break
                current = getattr(current, "_parent_qt", None)

    # tk options a style sheet may drive, captured before the first
    # application so a property that stops matching (hover ends,
    # sheet cleared) can be put back.
    _STYLE_OPTIONS = ("bg", "fg", "bd", "relief", "padx", "pady",
                      "font", "justify", "anchor",
                      "highlightthickness", "highlightbackground",
                      "highlightcolor", "selectbackground",
                      "selectforeground", "inactiveselectbackground",
                      "disabledforeground", "activebackground",
                      "activeforeground")

    def _style_capture_defaults(self):
        if self._style_defaults is not None:
            return
        defaults = {}
        for option in QWidget._STYLE_OPTIONS:
            try:
                defaults[option] = self._w.cget(option)
            except Exception:
                defaults[option] = None  # option not on this widget
        self._style_defaults = defaults

    def _style_default(self, option):
        # The value to restore when a property stops applying. On
        # CPython's tkinter cget reports the real default. In the
        # SagamiOS tk layer an unset option reads back as "" and
        # cannot be unset again, so approximate the theme defaults
        # (py_tkinter.h) by widget class instead.
        value = self._style_defaults.get(option)
        if value not in (None, ""):
            return value
        names = _widget_class_names(self)
        if option == "bg":
            if "QPushButton" in names or "QToolButton" in names:
                return "#fefefe"  # Fusion button face top
            if "QLineEdit" in names or "QTextEdit" in names \
                    or "QListWidget" in names \
                    or "QTreeWidget" in names:
                return "#191c21"
            return "#23262d"
        if option == "fg":
            if "QPushButton" in names or "QToolButton" in names:
                return "#000000"
            return "#ecf0f4"
        if option in ("bd", "padx", "pady", "highlightthickness"):
            return 0
        if option == "relief":
            return "flat"
        return value

    def _apply_stylesheet(self):
        if not hasattr(self, "_w"):
            return
        self._style_capture_defaults()
        props = _stylesheet_computed(self)
        self._style_props = props
        options = {}

        color = props.get("color")
        if color:
            options["fg"] = color
            if not self._enabled:
                options["disabledforeground"] = color
        background = props.get("background-color")
        if background:
            options["bg"] = background
            options["activebackground"] = background
        if color:
            options["activeforeground"] = color

        # Border: width and colour. The colour rides the tk
        # highlight ring where that option exists (CPython); the
        # SagamiOS renderer draws a fixed-colour 1px frame border
        # for a non-flat relief and ignores bd/highlight colours,
        # so width and colour are stored there rather than drawn.
        # The button face relief ("qt" and friends) is never
        # replaced, so a border rule cannot break the Fusion face.
        border_width = _css_length(props.get("border-width", ""))
        border_style = props.get("border-style", "")
        border_color = props.get("border-color")
        if border_width is not None or border_style:
            if border_style in ("none", "hidden") \
                    or border_width == 0:
                options["bd"] = 0
                options["highlightthickness"] = 0
            elif border_width:
                options["highlightthickness"] = border_width
                if border_color:
                    options["highlightbackground"] = border_color
                    options["highlightcolor"] = border_color
                names = _widget_class_names(self)
                if "QLabel" in names:
                    options["bd"] = border_width
                    options["relief"] = "solid"
                elif "QFrame" in names:
                    options["relief"] = "solid"

        # Padding maps to the tk widget's internal padx/pady where
        # it has them. Margin is kept in _style_props only: the
        # layout managers own the geometry padding, and overriding
        # it here would fight the layout spacing.
        for side, option in (("left", "padx"), ("right", "padx"),
                             ("top", "pady"), ("bottom", "pady")):
            length = _css_length(props.get("padding-" + side, ""))
            if length is not None:
                options[option] = max(options.get(option, 0), length)

        # Font: kept on the QFont and passed to tk. CPython draws
        # it; the SagamiOS fixed bitmap font does not scale, so
        # family/size/weight are stored there, not drawn.
        family = props.get("font-family", "").strip("\"'")
        size = _css_length(props.get("font-size", ""))
        if props.get("font-size", "").strip().lower() in (
                "xx-small", "x-small", "small", "medium", "large",
                "x-large", "xx-large"):
            size = {"xx-small": 9, "x-small": 10, "small": 12,
                    "medium": 14, "large": 16, "x-large": 20,
                    "xx-large": 26}[props["font-size"].strip().lower()]
        weight = props.get("font-weight", "").strip().lower()
        bold = weight in ("bold", "bolder", "600", "700", "800",
                          "900")
        italic = props.get("font-style", "").strip().lower() in (
            "italic", "oblique")
        if family or size or weight or italic:
            if family:
                self._font.setFamily(family.split(",")[0].strip())
            if size:
                self._font.setPixelSize(size)
            if weight:
                self._font.setBold(bold)
            if italic:
                self._font.setItalic(True)
            style = "bold" if bold else "normal"
            if italic:
                style += " italic"
            options["font"] = (self._font.family()
                               or "TkDefaultFont",
                               -(size or 13), style)

        align = props.get("text-align", "").strip().lower()
        if align in ("left", "center", "right"):
            options["justify"] = align
            options["anchor"] = {"left": "w", "center": "center",
                                 "right": "e"}[align]

        selection_bg = props.get("selection-background-color")
        if selection_bg:
            options["selectbackground"] = selection_bg
            options["inactiveselectbackground"] = selection_bg
        selection_fg = props.get("selection-color")
        if selection_fg:
            options["selectforeground"] = selection_fg

        # min/max sizes feed minimumSize()/maximumSize()/sizeHint
        # and, for a top-level window, the root min/max size. The
        # pack/grid geometry itself does not clamp to them.
        for prop, setter in (("min-width", self.setMinimumWidth),
                             ("min-height", self.setMinimumHeight),
                             ("max-width", self.setMaximumWidth),
                             ("max-height", self.setMaximumHeight)):
            length = _css_length(props.get(prop, ""))
            if length is not None:
                setter(length)
        if self._is_window and _qt_root is not None:
            try:
                _qt_root.minsize(self._min_size[0],
                                 self._min_size[1])
            except Exception:
                pass
            if self._max_size[0] < 16777215 \
                    or self._max_size[1] < 16777215:
                try:
                    _qt_root.maxsize(self._max_size[0],
                                     self._max_size[1])
                except Exception:
                    pass

        # Restore options that applied last time but no longer do,
        # then set the current ones. Each option is set on its own
        # so one the widget does not have cannot block the rest.
        for option in list(self._style_applied.keys()):
            if option not in options:
                default = self._style_default(option)
                if default is not None:
                    try:
                        self._w.config(**{option: default})
                    except Exception:
                        pass
        for option in options:
            if option not in self._style_applied:
                # First time this option is driven: the current
                # value is the one to restore later (it may have
                # been set after construction, e.g. a tool button's
                # flat relief).
                try:
                    self._style_defaults[option] = \
                        self._w.cget(option)
                except Exception:
                    self._style_defaults[option] = None
            if self._style_defaults.get(option) is None:
                continue  # widget has no such tk option
            if option in ("highlightbackground", "highlightcolor") \
                    and self._style_defaults.get(option) == "":
                # Unknown option in the SagamiOS tk layer; asking
                # for it would only raise. Stored, not drawn.
                continue
            try:
                self._w.config(**{option: options[option]})
            except Exception:
                pass
        self._style_applied = options

        if not self._style_bound and _stylesheet_needs_events(self):
            self._bind_style_events()

    def _bind_style_events(self):
        # Pseudo-state tracking. The tk layer's bind() replaces the
        # handler for a sequence (there is no add="+"), so where a
        # mouse handler already exists for a subclass override, the
        # style handler chains to it instead of replacing it.
        # clicked/toggled ride the command callback, not a binding,
        # and are untouched.
        self._style_bound = True
        cls = type(self)
        try:
            self._w.bind("<Enter>", self._on_style_enter)
            self._w.bind("<Leave>", self._on_style_leave)
            if cls.mousePressEvent is not QWidget.mousePressEvent:
                self._w.bind("<Button-1>",
                             self._on_style_press_chained)
            else:
                self._w.bind("<Button-1>", self._on_style_press)
            if cls.mouseReleaseEvent is not QWidget.mouseReleaseEvent:
                self._w.bind("<ButtonRelease-1>",
                             self._on_style_release_chained)
            else:
                self._w.bind("<ButtonRelease-1>",
                             self._on_style_release)
            self._w.bind("<FocusIn>", self._on_style_focus_in)
            if not hasattr(cls, "_on_focus_out"):
                self._w.bind("<FocusOut>", self._on_style_focus_out)
            # QLineEdit owns <FocusOut> on the same tk widget; its
            # handler clears the style focus state itself.
        except Exception:
            pass

    def _on_style_enter(self, event=None):
        if not self._style_hover:
            self._style_hover = True
            self._apply_stylesheet()

    def _on_style_leave(self, event=None):
        if self._style_hover or self._style_pressed:
            self._style_hover = False
            self._style_pressed = False
            self._apply_stylesheet()

    def _on_style_press(self, event=None):
        if not self._style_pressed:
            self._style_pressed = True
            self._apply_stylesheet()

    def _on_style_release(self, event=None):
        if self._style_pressed:
            self._style_pressed = False
            self._apply_stylesheet()

    def _on_style_press_chained(self, event=None):
        self._on_style_press(event)
        self._on_mouse_press(event)

    def _on_style_release_chained(self, event=None):
        self._on_style_release(event)
        self._on_mouse_release(event)

    def _on_style_focus_in(self, event=None):
        if not self._style_focus:
            self._style_focus = True
            self._apply_stylesheet()

    def _on_style_focus_out(self, event=None):
        if self._style_focus:
            self._style_focus = False
            self._apply_stylesheet()

    def setFont(self, font):
        self._font = font

    def font(self):
        return self._font

    def setPalette(self, palette):
        self._palette = palette

    def palette(self):
        return self._palette

    def setToolTip(self, text):
        self._tooltip = str(text)

    def toolTip(self):
        return self._tooltip

    def setCursor(self, cursor):
        self._cursor = cursor

    def setFocus(self, reason=None):
        try:
            self._w.focus_set()
        except Exception:
            pass

    def hasFocus(self):
        return False

    def setFocusPolicy(self, policy):
        self._focus_policy = policy

    def setSizePolicy(self, horizontal, vertical=None):
        if isinstance(horizontal, QSizePolicy):
            policy = horizontal
            self._expanding = int(policy.horizontalPolicy() or 0) >= 7 \
                or int(policy.verticalPolicy() or 0) >= 7
        else:
            self._expanding = int(horizontal) >= 7 or \
                (vertical is not None and int(vertical) >= 7)

    def setAttribute(self, attribute, on=True):
        if not hasattr(self, "_attributes"):
            self._attributes = {}
        self._attributes[int(attribute)] = bool(on)

    def testAttribute(self, attribute):
        return getattr(self, "_attributes", {}).get(int(attribute), False)

    def setWindowFlags(self, flags):
        self._window_flags = flags

    def setWindowModality(self, modality):
        self._modality = modality

    def setContextMenuPolicy(self, policy):
        self._context_policy = policy
        if int(policy) == int(Qt.CustomContextMenu):
            try:
                self._w.bind("<Button-3>", self._on_context_menu)
            except Exception:
                pass

    def _on_context_menu(self, event):
        self.customContextMenuRequested.emit(QPoint(
            getattr(event, "x", 0), getattr(event, "y", 0)))

    def mapToGlobal(self, point):
        return point

    def mapFromGlobal(self, point):
        return point

    def grabMouse(self):
        pass

    def releaseMouse(self):
        pass

    def setMouseTracking(self, tracking):
        self._mouse_tracking = bool(tracking)

    def setAcceptDrops(self, accept):
        self._accept_drops = bool(accept)


class QFrame(QWidget):
    NoFrame = _enum("QFrame.NoFrame", 0)
    Box = _enum("QFrame.Box", 1)
    Panel = _enum("QFrame.Panel", 2)
    StyledPanel = _enum("QFrame.StyledPanel", 6)
    HLine = _enum("QFrame.HLine", 4)
    VLine = _enum("QFrame.VLine", 5)
    Plain = _enum("QFrame.Plain", 0)
    Raised = _enum("QFrame.Raised", 32)
    Sunken = _enum("QFrame.Sunken", 48)

    class Shape(object):
        NoFrame = _enum("QFrame.NoFrame", 0)
        Box = _enum("QFrame.Box", 1)
        Panel = _enum("QFrame.Panel", 2)
        StyledPanel = _enum("QFrame.StyledPanel", 6)
        HLine = _enum("QFrame.HLine", 4)
        VLine = _enum("QFrame.VLine", 5)

    class Shadow(object):
        Plain = _enum("QFrame.Plain", 0)
        Raised = _enum("QFrame.Raised", 32)
        Sunken = _enum("QFrame.Sunken", 48)

    def setFrameShape(self, shape):
        self._frame_shape = shape
        relief = "flat"
        if int(shape) in (1, 2, 6):
            relief = "groove"
        try:
            self._w.config(relief=relief, bd=1)
        except Exception:
            pass

    def setFrameShadow(self, shadow):
        self._frame_shadow = shadow

    def setLineWidth(self, width):
        try:
            self._w.config(bd=int(width))
        except Exception:
            pass


class QLabel(QFrame):
    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._text = str(text)
        self._alignment = Qt.AlignLeft
        self._word_wrap = False
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.Label(_parent_tk(parent), text=self._text, anchor="w",
                        justify="left")

    def setText(self, text):
        self._text = str(text)
        self._w.config(text=self._text)

    def text(self):
        return self._text

    def setAlignment(self, alignment):
        self._alignment = alignment
        anchor = _align_anchor(alignment)
        justify = "center" if anchor in ("center", "n", "s") else \
            "right" if "e" in anchor else "left"
        self._w.config(anchor=anchor, justify=justify)

    def alignment(self):
        return self._alignment

    def setWordWrap(self, wrap):
        self._word_wrap = bool(wrap)
        self._w.config(wraplength=480 if wrap else 0)

    def wordWrap(self):
        return self._word_wrap

    def setPixmap(self, pixmap):
        self._pixmap = pixmap

    def pixmap(self):
        return getattr(self, "_pixmap", None)

    def setBuddy(self, buddy):
        self._buddy = buddy

    def setIndent(self, indent):
        self._indent = int(indent)

    def setMargin(self, margin):
        self._margin = int(margin)

    def clear(self):
        self.setText("")


class QAbstractButton(QWidget):
    _v_fixed = True  # real Qt vertical size policy: Fixed
    clicked = pyqtSignal(bool)
    pressed = pyqtSignal()
    released = pyqtSignal()
    toggled = pyqtSignal(bool)

    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._text = str(text)
        self._checked = False
        self._checkable = False
        self._down = False
        self._default = False
        self._flat = False
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        try:
            return tk.Button(_parent_tk(parent), text=self._text,
                             relief="qt", command=self._on_click)
        except Exception:
            # CPython's tkinter has no Fusion "qt" relief; the
            # SagamiOS tk layer does and never takes this branch.
            return tk.Button(_parent_tk(parent), text=self._text,
                             relief="raised", command=self._on_click)

    def _sync_face(self):
        # Checked/down buttons sink like real Qt; tool buttons stay
        # flat until hovered or pressed.
        if self._checked or self._down:
            relief = "qtsunken"
        elif self._flat:
            relief = "qtflat"
        else:
            relief = "qt"
        try:
            self._w.config(relief=relief,
                           default="active" if self._default
                           else "normal")
        except Exception:
            pass

    def _on_click(self):
        if self._checkable:
            self._checked = not self._checked
            self._sync_checked()
            self._style_state_changed()
            self.toggled.emit(self._checked)
        self.pressed.emit()
        self.clicked.emit(self._checked)
        self.released.emit()

    def setText(self, text):
        self._text = str(text)
        try:
            self._w.config(text=self._text)
        except Exception:
            pass

    def text(self):
        return self._text

    def setCheckable(self, checkable):
        self._checkable = bool(checkable)

    def isCheckable(self):
        return self._checkable

    def setChecked(self, checked):
        checked = bool(checked)
        if checked != self._checked:
            self._checked = checked
            self._sync_checked()
            self._style_state_changed()
            self.toggled.emit(checked)

    def isChecked(self):
        return self._checked

    def _sync_checked(self):
        self._sync_face()

    def setDown(self, down):
        self._down = bool(down)
        self._sync_face()
        self._style_state_changed()

    def isDown(self):
        return self._down

    def click(self):
        self._on_click()

    def setIcon(self, icon):
        self._icon = icon

    def setShortcut(self, shortcut):
        self._shortcut = shortcut

    def setAutoDefault(self, auto):
        self._auto_default = bool(auto)

    def setDefault(self, default):
        self._default = bool(default)
        self._sync_face()
        self._style_state_changed()

    def isDefault(self):
        return self._default

    def setFlat(self, flat):
        self._flat = bool(flat)
        self._sync_face()
        self._style_state_changed()

    def isFlat(self):
        return self._flat


class QPushButton(QAbstractButton):
    pass


class QToolButton(QAbstractButton):
    def __init__(self, parent=None):
        QAbstractButton.__init__(self, "", parent)
        self._flat = True
        self._sync_face()


class QCheckBox(QAbstractButton):
    stateChanged = pyqtSignal(int)

    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._text = str(text)
        self._checked = False
        self._checkable = True
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.IntVar(value=0)
        return tk.Checkbutton(_parent_tk(parent), text=self._text,
                              variable=self._var, command=self._on_toggle,
                              anchor="w")

    def _on_toggle(self):
        self._checked = bool(self._var.get())
        self._style_state_changed()
        self.toggled.emit(self._checked)
        self.stateChanged.emit(2 if self._checked else 0)
        self.clicked.emit(self._checked)

    def _sync_checked(self):
        if self._var is not None:
            self._var.set(1 if self._checked else 0)

    def checkState(self):
        return Qt.Checked if self._checked else Qt.Unchecked

    def setCheckState(self, state):
        self.setChecked(int(state) == 2)


class QRadioButton(QAbstractButton):
    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._text = str(text)
        self._checked = False
        self._checkable = True
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.IntVar(value=0)
        return tk.Radiobutton(_parent_tk(parent), text=self._text,
                              variable=self._var, value=1,
                              command=self._on_toggle, anchor="w")

    def _on_toggle(self):
        self._checked = True
        # Exclusive within the same Qt parent.
        parent = self._parent_qt
        if parent is not None:
            for sibling in getattr(parent, "_children", []):
                if sibling is not self and \
                        isinstance(sibling, QRadioButton) and \
                        sibling._checked:
                    sibling._checked = False
                    sibling._sync_checked()
                    sibling._style_state_changed()
                    sibling.toggled.emit(False)
        self._style_state_changed()
        self.toggled.emit(True)
        self.clicked.emit(True)

    def _sync_checked(self):
        if self._var is not None:
            self._var.set(1 if self._checked else 0)


class QButtonGroup(QObject):
    buttonClicked = pyqtSignal(object)
    idClicked = pyqtSignal(int)

    def __init__(self, parent=None):
        QObject.__init__(self, parent)
        self._buttons = []
        self._exclusive = True

    def addButton(self, button, id=-1):
        self._buttons.append((button, int(id)))
        button.clicked.connect(
            lambda checked=False, b=button, i=int(id):
            self._on_clicked(b, i))

    def _on_clicked(self, button, id):
        if self._exclusive:
            for other, _other_id in self._buttons:
                if other is not button and other.isChecked():
                    other.setChecked(False)
        self.buttonClicked.emit(button)
        self.idClicked.emit(id)

    def buttons(self):
        return [button for button, _id in self._buttons]

    def checkedButton(self):
        for button, _id in self._buttons:
            if button.isChecked():
                return button
        return None

    def checkedId(self):
        for button, id in self._buttons:
            if button.isChecked():
                return id
        return -1

    def setExclusive(self, exclusive):
        self._exclusive = bool(exclusive)


class QLineEdit(QWidget):
    _v_fixed = True  # real Qt vertical size policy: Fixed
    textChanged = pyqtSignal(str)
    textEdited = pyqtSignal(str)
    returnPressed = pyqtSignal()
    editingFinished = pyqtSignal()
    selectionChanged = pyqtSignal()
    cursorPositionChanged = pyqtSignal(int, int)

    Normal = _enum("QLineEdit.Normal", 0)
    NoEcho = _enum("QLineEdit.NoEcho", 1)
    Password = _enum("QLineEdit.Password", 2)
    PasswordEchoOnEdit = _enum("QLineEdit.PasswordEchoOnEdit", 3)

    class EchoMode(object):
        Normal = _enum("QLineEdit.Normal", 0)
        NoEcho = _enum("QLineEdit.NoEcho", 1)
        Password = _enum("QLineEdit.Password", 2)
        PasswordEchoOnEdit = _enum("QLineEdit.PasswordEchoOnEdit", 3)

    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._initial = str(text)
        self._var = None
        self._placeholder = ""
        self._read_only = False
        self._echo_mode = QLineEdit.Normal
        self._max_length = 32767
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.StringVar(value=self._initial)
        entry = tk.Entry(_parent_tk(parent), textvariable=self._var)
        entry.bind("<Return>", self._on_return)
        entry.bind("<KeyRelease>", self._on_key_release)
        entry.bind("<FocusOut>", self._on_focus_out)
        return entry

    def _on_return(self, event=None):
        self.returnPressed.emit()
        self.editingFinished.emit()

    def _on_key_release(self, event=None):
        self.textChanged.emit(self.text())
        self.textEdited.emit(self.text())

    def _on_focus_out(self, event=None):
        # This handler owns <FocusOut> on the entry, so it also
        # clears the style-sheet :focus state (see
        # QWidget._bind_style_events).
        self._on_style_focus_out(event)
        self.editingFinished.emit()

    def setText(self, text):
        self._var.set(str(text))
        self.textChanged.emit(str(text))

    def text(self):
        return self._var.get()

    def clear(self):
        self.setText("")

    def setPlaceholderText(self, text):
        self._placeholder = str(text)

    def placeholderText(self):
        return self._placeholder

    def setEchoMode(self, mode):
        self._echo_mode = mode
        show = "*" if int(mode) in (1, 2, 3) else ""
        self._w.config(show=show)

    def echoMode(self):
        return self._echo_mode

    def setReadOnly(self, read_only):
        self._read_only = bool(read_only)
        self._w.config(state="disabled" if read_only else "normal")

    def isReadOnly(self):
        return self._read_only

    def setMaxLength(self, length):
        self._max_length = int(length)

    def maxLength(self):
        return self._max_length

    def selectAll(self):
        try:
            self._w.selection_range(0, "end")
        except Exception:
            pass

    def setSelection(self, start, length):
        try:
            self._w.selection_range(int(start), int(start) + int(length))
        except Exception:
            pass

    def selectedText(self):
        try:
            return self._w.selection_get()
        except Exception:
            return ""

    def cursorPosition(self):
        try:
            return self._w.index("insert")
        except Exception:
            return len(self.text())

    def setCursorPosition(self, position):
        try:
            self._w.icursor(int(position))
        except Exception:
            pass

    def insert(self, text):
        self.setText(self.text() + str(text))

    def setValidator(self, validator):
        self._validator = validator

    def setAlignment(self, alignment):
        self._alignment = alignment


class QTextEdit(QWidget):
    textChanged = pyqtSignal()
    cursorPositionChanged = pyqtSignal()
    selectionChanged = pyqtSignal()

    def __init__(self, text="", parent=None):
        if isinstance(text, QWidget):
            parent = text
            text = ""
        self._initial = str(text)
        QWidget.__init__(self, parent)
        self._expanding = True
        if self._initial:
            self.setPlainText(self._initial)

    def _make_tk_widget(self, parent):
        text = tk.Text(_parent_tk(parent), width=60, height=16,
                       wrap="word")
        text.bind("<KeyRelease>", self._on_key_release)
        return text

    def _on_key_release(self, event=None):
        self.textChanged.emit()

    def setPlainText(self, text):
        self._w.delete("1.0", "end")
        if text:
            self._w.insert("1.0", str(text))
        self.textChanged.emit()

    def toPlainText(self):
        return self._w.get("1.0", "end").rstrip("\n")

    def setText(self, text):
        self.setPlainText(text)

    def toHtml(self):
        return self.toPlainText()

    def setHtml(self, html):
        self.setPlainText(html)

    def append(self, text):
        current = self.toPlainText()
        self.setPlainText(current + ("\n" if current else "") + str(text))

    def clear(self):
        self.setPlainText("")

    def setReadOnly(self, read_only):
        self._read_only = bool(read_only)
        self._w.config(state="disabled" if read_only else "normal")

    def isReadOnly(self):
        return getattr(self, "_read_only", False)

    def setPlaceholderText(self, text):
        self._placeholder = str(text)

    def selectAll(self):
        try:
            self._w.tag_add("sel", "1.0", "end")
        except Exception:
            pass

    def copy(self):
        pass

    def paste(self):
        pass

    def undo(self):
        pass

    def redo(self):
        pass

    def document(self):
        return self

    def setLineWrapMode(self, mode):
        self._wrap_mode = mode


class QPlainTextEdit(QTextEdit):
    pass


class QListWidgetItem(object):
    def __init__(self, text=""):
        self._text = str(text)
        self._data = {}
        self._checked = None

    def text(self):
        return self._text

    def setText(self, text):
        self._text = str(text)

    def setData(self, role, value):
        self._data[int(role)] = value

    def data(self, role):
        return self._data.get(int(role))

    def setCheckState(self, state):
        self._checked = state

    def checkState(self):
        return self._checked

    def setToolTip(self, text):
        self._tooltip = str(text)


class QListWidget(QWidget):
    itemClicked = pyqtSignal(object)
    itemDoubleClicked = pyqtSignal(object)
    itemChanged = pyqtSignal(object)
    currentRowChanged = pyqtSignal(int)
    currentItemChanged = pyqtSignal(object, object)
    currentTextChanged = pyqtSignal(str)

    def __init__(self, parent=None):
        self._items = []
        self._current = -1
        QWidget.__init__(self, parent)
        self._expanding = True

    def _make_tk_widget(self, parent):
        listbox = tk.Listbox(_parent_tk(parent), height=10)
        listbox.bind("<<ListboxSelect>>", self._on_select)
        listbox.bind("<Double-Button-1>", self._on_double)
        return listbox

    def _on_select(self, event=None):
        selection = self._w.curselection()
        if not selection:
            return
        row = int(selection[0])
        previous = self._items[self._current] \
            if 0 <= self._current < len(self._items) else None
        self._current = row
        item = self._items[row]
        self.currentRowChanged.emit(row)
        self.currentItemChanged.emit(item, previous)
        self.currentTextChanged.emit(item.text())
        self.itemClicked.emit(item)

    def _on_double(self, event=None):
        item = self.currentItem()
        if item is not None:
            self.itemDoubleClicked.emit(item)

    def addItem(self, item):
        if isinstance(item, str):
            item = QListWidgetItem(item)
        self._items.append(item)
        self._w.insert("end", item.text())
        return item

    def addItems(self, labels):
        for label in labels:
            self.addItem(label)

    def insertItem(self, row, item):
        if isinstance(item, str):
            item = QListWidgetItem(item)
        self._items.insert(int(row), item)
        self._w.insert(int(row), item.text())

    def takeItem(self, row):
        row = int(row)
        if 0 <= row < len(self._items):
            item = self._items.pop(row)
            self._w.delete(row)
            return item
        return None

    def clear(self):
        self._items = []
        self._current = -1
        self._w.delete(0, "end")

    def count(self):
        return len(self._items)

    def item(self, row):
        row = int(row)
        if 0 <= row < len(self._items):
            return self._items[row]
        return None

    def currentRow(self):
        return self._current

    def setCurrentRow(self, row):
        row = int(row)
        if 0 <= row < len(self._items):
            self._current = row
            self._w.selection_clear(0, "end")
            self._w.selection_set(row)
            self.currentRowChanged.emit(row)

    def currentItem(self):
        return self.item(self._current)

    def setCurrentItem(self, item):
        if item in self._items:
            self.setCurrentRow(self._items.index(item))

    def selectedItems(self):
        item = self.currentItem()
        return [item] if item is not None else []

    def sortItems(self, order=None):
        labels = sorted([item.text() for item in self._items],
                        reverse=order is not None and int(order) == 1)
        self.clear()
        self.addItems(labels)

    def setSelectionMode(self, mode):
        self._selection_mode = mode


class QComboBox(QWidget):
    _v_fixed = True  # real Qt vertical size policy: Fixed
    currentIndexChanged = pyqtSignal(int)
    currentTextChanged = pyqtSignal(str)
    activated = pyqtSignal(int)
    editTextChanged = pyqtSignal(str)

    def __init__(self, parent=None):
        self._items = []
        self._current = -1
        self._editable = False
        self._var = None
        self._listbox = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._var = tk.StringVar(value="")
        self._entry = tk.Entry(frame, textvariable=self._var)
        self._entry.pack(side="left", fill="x", expand=True)
        self._entry.bind("<KeyRelease>", self._on_edit)
        button = tk.Button(frame, text="v", width=2, relief="qt",
                           command=self._toggle_popup)
        button.pack(side="right")
        return frame

    def _on_edit(self, event=None):
        self.editTextChanged.emit(self.currentText())

    def _toggle_popup(self):
        if self._listbox is not None:
            self._listbox.destroy()
            self._listbox = None
            return
        self._listbox = tk.Listbox(self._w, height=min(8,
                                                       len(self._items)))
        for item in self._items:
            self._listbox.insert("end", item)
        self._listbox.pack(side="bottom", fill="x")
        self._listbox.bind("<<ListboxSelect>>", self._on_pick)

    def _on_pick(self, event=None):
        selection = self._listbox.curselection()
        if selection:
            self.setCurrentIndex(int(selection[0]))
            self.activated.emit(self._current)
        self._toggle_popup()

    def addItem(self, text, user_data=None):
        self._items.append(str(text))
        if self._current < 0:
            self._current = 0
            self._var.set(str(text))

    def addItems(self, texts):
        for text in texts:
            self.addItem(text)

    def insertItem(self, index, text):
        self._items.insert(int(index), str(text))

    def removeItem(self, index):
        if 0 <= int(index) < len(self._items):
            self._items.pop(int(index))

    def clear(self):
        self._items = []
        self._current = -1
        self._var.set("")

    def count(self):
        return len(self._items)

    def itemText(self, index):
        return self._items[int(index)]

    def currentIndex(self):
        return self._current

    def setCurrentIndex(self, index):
        index = int(index)
        if 0 <= index < len(self._items):
            self._current = index
            self._var.set(self._items[index])
            self.currentIndexChanged.emit(index)
            self.currentTextChanged.emit(self._items[index])

    def currentText(self):
        return self._var.get()

    def setCurrentText(self, text):
        if str(text) in self._items:
            self.setCurrentIndex(self._items.index(str(text)))
        else:
            self._var.set(str(text))

    def findText(self, text):
        return self._items.index(str(text)) if str(text) in self._items \
            else -1

    def setEditable(self, editable):
        self._editable = bool(editable)
        self._entry.config(state="normal" if editable else "readonly"
                           if False else "normal")

    def isEditable(self):
        return self._editable


class QSpinBox(QWidget):
    _v_fixed = True  # real Qt vertical size policy: Fixed
    valueChanged = pyqtSignal(int)
    editingFinished = pyqtSignal()

    def __init__(self, parent=None):
        self._value = 0
        self._minimum = 0
        self._maximum = 99
        self._step = 1
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._var = tk.StringVar(value="0")
        entry = tk.Entry(frame, textvariable=self._var, width=8)
        entry.pack(side="left")
        entry.bind("<Return>", self._on_commit)
        entry.bind("<FocusOut>", self._on_commit)
        up = tk.Button(frame, text="+", width=2, relief="qt", command=self.stepUp)
        up.pack(side="left")
        down = tk.Button(frame, text="-", width=2, relief="qt", command=self.stepDown)
        down.pack(side="left")
        return frame

    def _on_commit(self, event=None):
        try:
            self.setValue(int(self._var.get()))
        except Exception:
            self._var.set(str(self._value))
        self.editingFinished.emit()

    def setValue(self, value):
        value = max(self._minimum, min(self._maximum, int(value)))
        if value != self._value:
            self._value = value
            self._var.set(str(value))
            self.valueChanged.emit(value)
        else:
            self._var.set(str(value))

    def value(self):
        return self._value

    def setRange(self, minimum, maximum):
        self._minimum = int(minimum)
        self._maximum = int(maximum)
        self.setValue(self._value)

    def setMinimum(self, minimum):
        self._minimum = int(minimum)

    def setMaximum(self, maximum):
        self._maximum = int(maximum)

    def minimum(self):
        return self._minimum

    def maximum(self):
        return self._maximum

    def setSingleStep(self, step):
        self._step = int(step)

    def stepUp(self):
        self.setValue(self._value + self._step)

    def stepDown(self):
        self.setValue(self._value - self._step)

    def setSuffix(self, suffix):
        self._suffix = str(suffix)

    def setPrefix(self, prefix):
        self._prefix = str(prefix)


class QDoubleSpinBox(QSpinBox):
    valueChanged = pyqtSignal(float)

    def setValue(self, value):
        value = max(self._minimum, min(self._maximum, float(value)))
        if value != self._value:
            self._value = value
            self._var.set(str(value))
            self.valueChanged.emit(value)
        else:
            self._var.set(str(value))

    def setDecimals(self, decimals):
        self._decimals = int(decimals)


class QSlider(QWidget):
    valueChanged = pyqtSignal(int)
    sliderMoved = pyqtSignal(int)
    sliderPressed = pyqtSignal()
    sliderReleased = pyqtSignal()

    def __init__(self, orientation=None, parent=None):
        if isinstance(orientation, QWidget):
            parent = orientation
            orientation = Qt.Horizontal
        self._orientation = orientation if orientation is not None \
            else Qt.Horizontal
        self._value = 0
        self._minimum = 0
        self._maximum = 99
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        orient = "vertical" if int(self._orientation) == 2 \
            else "horizontal"
        scale = tk.Scale(_parent_tk(parent), from_=0, to=99,
                         orient=orient, showvalue=False,
                         command=self._on_scale)
        return scale

    def _on_scale(self, value):
        self._value = int(float(value))
        self.valueChanged.emit(self._value)
        self.sliderMoved.emit(self._value)

    def setValue(self, value):
        self._value = max(self._minimum, min(self._maximum, int(value)))
        self._w.set(self._value)
        self.valueChanged.emit(self._value)

    def value(self):
        return self._value

    def setRange(self, minimum, maximum):
        self._minimum = int(minimum)
        self._maximum = int(maximum)
        self._w.config(from_=self._minimum, to=self._maximum)

    def setMinimum(self, minimum):
        self.setRange(int(minimum), self._maximum)

    def setMaximum(self, maximum):
        self.setRange(self._minimum, int(maximum))

    def minimum(self):
        return self._minimum

    def maximum(self):
        return self._maximum

    def setOrientation(self, orientation):
        self._orientation = orientation
        self._w.config(orient="vertical" if int(orientation) == 2
                       else "horizontal")

    def setTickPosition(self, position):
        self._tick_position = position

    def setTickInterval(self, interval):
        self._tick_interval = int(interval)


class QProgressBar(QWidget):
    _v_fixed = True  # real Qt vertical size policy: Fixed
    valueChanged = pyqtSignal(int)

    def __init__(self, parent=None):
        self._value = 0
        self._minimum = 0
        self._maximum = 100
        self._format = "%p%"
        self._bar = None
        self._label = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._canvas = tk.Canvas(frame, width=220, height=18)
        self._canvas.pack(side="left", fill="x", expand=True)
        self._bar = self._canvas.create_rectangle(
            1, 1, 1, 17, fill="#5b8def", outline="")
        self._label = tk.Label(frame, text="0%")
        self._label.pack(side="right")
        return frame

    def setValue(self, value):
        self._value = max(self._minimum, min(self._maximum, int(value)))
        span = max(1, self._maximum - self._minimum)
        fraction = (self._value - self._minimum) / span
        try:
            self._canvas.coords(self._bar, 1, 1,
                                1 + int(218 * fraction), 17)
        except Exception:
            pass
        self._label.config(text="%d%%" % int(fraction * 100))
        self.valueChanged.emit(self._value)

    def value(self):
        return self._value

    def setRange(self, minimum, maximum):
        self._minimum = int(minimum)
        self._maximum = int(maximum)
        self.setValue(self._value)

    def setMinimum(self, minimum):
        self._minimum = int(minimum)

    def setMaximum(self, maximum):
        self._maximum = int(maximum)

    def setFormat(self, format):
        self._format = str(format)

    def setTextVisible(self, visible):
        self._text_visible = bool(visible)

    def reset(self):
        self.setValue(self._minimum)


class QGroupBox(QWidget):
    toggled = pyqtSignal(bool)

    def __init__(self, title="", parent=None):
        if isinstance(title, QWidget):
            parent = title
            title = ""
        self._title = str(title)
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.LabelFrame(_parent_tk(parent), text=self._title)

    def setTitle(self, title):
        self._title = str(title)
        self._w.config(text=self._title)

    def title(self):
        return self._title

    def setCheckable(self, checkable):
        self._checkable = bool(checkable)

    def setChecked(self, checked):
        self._checked = bool(checked)
        self._style_state_changed()
        self.toggled.emit(bool(checked))

    def isChecked(self):
        return getattr(self, "_checked", False)


class QTabWidget(QWidget):
    currentChanged = pyqtSignal(int)
    tabCloseRequested = pyqtSignal(int)

    def __init__(self, parent=None):
        self._pages = []
        self._current = -1
        self._tab_bar = None
        self._page_frame = None
        QWidget.__init__(self, parent)
        self._expanding = True

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._tab_bar = tk.Frame(frame)
        self._tab_bar.pack(side="top", fill="x")
        self._page_frame = tk.Frame(frame)
        self._page_frame.pack(side="top", fill="both", expand=True)
        return frame

    def addTab(self, widget, label):
        index = len(self._pages)
        self._pages.append((widget, str(label)))
        button = tk.Button(
            self._tab_bar, text=str(label), relief="qt",
            command=lambda i=index: self.setCurrentIndex(i))
        button.pack(side="left")
        if self._current < 0:
            self.setCurrentIndex(index)
        return index

    def insertTab(self, index, widget, label):
        return self.addTab(widget, label)

    def removeTab(self, index):
        if 0 <= int(index) < len(self._pages):
            widget, _label = self._pages.pop(int(index))
            widget.hide()

    def setCurrentIndex(self, index):
        index = int(index)
        if not (0 <= index < len(self._pages)):
            return
        for i, (widget, _label) in enumerate(self._pages):
            if i == index:
                widget._w.pack(in_=self._page_frame, fill="both", expand=True)
                widget._managed = True
                widget._visible = True
            else:
                try:
                    widget._w.pack_forget()
                except Exception:
                    pass
                widget._managed = False
                widget._visible = False
        self._current = index
        self.currentChanged.emit(index)

    def currentIndex(self):
        return self._current

    def currentWidget(self):
        if 0 <= self._current < len(self._pages):
            return self._pages[self._current][0]
        return None

    def setCurrentWidget(self, widget):
        for i, (page, _label) in enumerate(self._pages):
            if page is widget:
                self.setCurrentIndex(i)
                return

    def count(self):
        return len(self._pages)

    def tabText(self, index):
        return self._pages[int(index)][1]

    def setTabText(self, index, text):
        widget, _label = self._pages[int(index)]
        self._pages[int(index)] = (widget, str(text))

    def setTabsClosable(self, closable):
        self._closable = bool(closable)


class QStackedWidget(QWidget):
    currentChanged = pyqtSignal(int)

    def __init__(self, parent=None):
        self._pages = []
        self._current = -1
        QWidget.__init__(self, parent)
        self._expanding = True

    def addWidget(self, widget):
        index = len(self._pages)
        self._pages.append(widget)
        if self._current < 0:
            self.setCurrentIndex(index)
        return index

    def insertWidget(self, index, widget):
        self._pages.insert(int(index), widget)
        return int(index)

    def removeWidget(self, widget):
        if widget in self._pages:
            self._pages.remove(widget)
            widget.hide()

    def setCurrentIndex(self, index):
        index = int(index)
        if not (0 <= index < len(self._pages)):
            return
        for i, widget in enumerate(self._pages):
            if i == index:
                widget._w.pack(in_=self._w, fill="both", expand=True)
                widget._managed = True
                widget._visible = True
            else:
                try:
                    widget._w.pack_forget()
                except Exception:
                    pass
                widget._managed = False
                widget._visible = False
        self._current = index
        self.currentChanged.emit(index)

    def currentIndex(self):
        return self._current

    def currentWidget(self):
        if 0 <= self._current < len(self._pages):
            return self._pages[self._current]
        return None

    def setCurrentWidget(self, widget):
        if widget in self._pages:
            self.setCurrentIndex(self._pages.index(widget))

    def count(self):
        return len(self._pages)


class QSplitter(QWidget):
    splitterMoved = pyqtSignal(int, int)

    def __init__(self, orientation=None, parent=None):
        if isinstance(orientation, QWidget):
            parent = orientation
            orientation = Qt.Horizontal
        self._orientation = orientation if orientation is not None \
            else Qt.Horizontal
        self._widgets = []
        QWidget.__init__(self, parent)
        self._expanding = True

    def addWidget(self, widget):
        self._widgets.append(widget)
        vertical = int(self._orientation) == 2
        widget._w.pack(in_=self._w, side="top" if vertical else "left",
                       fill="both", expand=True)
        widget._managed = True
        widget._visible = True

    def insertWidget(self, index, widget):
        self.addWidget(widget)

    def count(self):
        return len(self._widgets)

    def widget(self, index):
        return self._widgets[int(index)]

    def setSizes(self, sizes):
        self._sizes = list(sizes)

    def sizes(self):
        return getattr(self, "_sizes", [100] * len(self._widgets))

    def setOrientation(self, orientation):
        self._orientation = orientation


class QScrollArea(QWidget):
    def __init__(self, parent=None):
        self._content = None
        QWidget.__init__(self, parent)
        self._expanding = True

    def setWidget(self, widget):
        self._content = widget
        widget._w.pack(in_=self._w, fill="both", expand=True)
        widget._managed = True
        widget._visible = True

    def widget(self):
        return self._content

    def setWidgetResizable(self, resizable):
        self._resizable = bool(resizable)


class QTableWidgetItem(object):
    def __init__(self, text=""):
        self._text = str(text)
        self._data = {}
        self._checked = None

    def text(self):
        return self._text

    def setText(self, text):
        self._text = str(text)

    def setData(self, role, value):
        self._data[int(role)] = value

    def data(self, role):
        return self._data.get(int(role))

    def setCheckState(self, state):
        self._checked = state

    def checkState(self):
        return self._checked


class QTableWidget(QWidget):
    cellClicked = pyqtSignal(int, int)
    cellDoubleClicked = pyqtSignal(int, int)
    cellChanged = pyqtSignal(int, int)
    currentCellChanged = pyqtSignal(int, int, int, int)
    itemClicked = pyqtSignal(object)
    itemChanged = pyqtSignal(object)

    def __init__(self, rows=0, columns=0, parent=None):
        if isinstance(rows, QWidget):
            parent = rows
            rows = 0
        self._rows = int(rows)
        self._cols = int(columns)
        self._items = {}
        self._headers = []
        self._cells = {}
        self._current = (-1, -1)
        QWidget.__init__(self, parent)
        self._expanding = True
        self._rebuild()

    def _rebuild(self):
        for cell in list(self._cells.values()):
            try:
                cell.destroy()
            except Exception:
                pass
        self._cells = {}
        header_row = 1 if self._headers else 0
        for column, label in enumerate(self._headers):
            cell = tk.Label(self._w, text=label, relief="groove")
            cell.grid(row=0, column=column, sticky="nsew")
            self._cells[(-1, column)] = cell
        for row in range(self._rows):
            for column in range(self._cols):
                item = self._items.get((row, column))
                text = item.text() if item is not None else ""
                cell = tk.Entry(self._w, width=14)
                cell.insert(0, text)
                cell.grid(row=row + header_row, column=column,
                          sticky="nsew")
                cell.bind("<Button-1>",
                          lambda event, r=row, c=column:
                          self._on_cell(r, c))
                cell.bind("<KeyRelease>",
                          lambda event, r=row, c=column:
                          self._on_edit(r, c))
                self._cells[(row, column)] = cell
        for column in range(self._cols):
            self._w.grid_columnconfigure(column, weight=1)

    def _on_cell(self, row, column):
        previous = self._current
        self._current = (row, column)
        self.cellClicked.emit(row, column)
        self.currentCellChanged.emit(row, column,
                                     previous[0], previous[1])
        item = self.item(row, column)
        if item is not None:
            self.itemClicked.emit(item)

    def _on_edit(self, row, column):
        cell = self._cells.get((row, column))
        if cell is None:
            return
        item = self._items.get((row, column))
        if item is None:
            item = QTableWidgetItem()
            self._items[(row, column)] = item
        item.setText(cell.get())
        self.cellChanged.emit(row, column)
        self.itemChanged.emit(item)

    def setRowCount(self, rows):
        self._rows = int(rows)
        self._rebuild()

    def setColumnCount(self, columns):
        self._cols = int(columns)
        self._rebuild()

    def rowCount(self):
        return self._rows

    def columnCount(self):
        return self._cols

    def setHorizontalHeaderLabels(self, labels):
        self._headers = [str(label) for label in labels]
        if len(self._headers) > self._cols:
            self._cols = len(self._headers)
        self._rebuild()

    def setVerticalHeaderLabels(self, labels):
        self._vheaders = [str(label) for label in labels]

    def setItem(self, row, column, item):
        row = int(row)
        column = int(column)
        if row >= self._rows:
            self._rows = row + 1
        if column >= self._cols:
            self._cols = column + 1
        self._items[(row, column)] = item
        cell = self._cells.get((row, column))
        if cell is None:
            self._rebuild()
        else:
            cell.delete(0, "end")
            cell.insert(0, item.text())

    def item(self, row, column):
        return self._items.get((int(row), int(column)))

    def currentRow(self):
        return self._current[0]

    def currentColumn(self):
        return self._current[1]

    def setCurrentCell(self, row, column):
        self._current = (int(row), int(column))

    def insertRow(self, row):
        self.setRowCount(self._rows + 1)

    def removeRow(self, row):
        self.setRowCount(max(0, self._rows - 1))

    def clear(self):
        self._items = {}
        self._rebuild()

    def clearContents(self):
        self.clear()

    def setSelectionBehavior(self, behavior):
        self._selection_behavior = behavior

    def setEditTriggers(self, triggers):
        self._edit_triggers = triggers

    def horizontalHeader(self):
        return self

    def verticalHeader(self):
        return self

    def setStretchLastSection(self, stretch):
        pass

    def resizeColumnsToContents(self):
        pass

    def resizeRowsToContents(self):
        pass


class QTreeWidgetItem(object):
    def __init__(self, texts=None):
        if isinstance(texts, str):
            texts = [texts]
        self._texts = [str(text) for text in texts] if texts else [""]
        self._children = []

    def text(self, column=0):
        column = int(column)
        return self._texts[column] if column < len(self._texts) else ""

    def setText(self, column, text):
        column = int(column)
        while len(self._texts) <= column:
            self._texts.append("")
        self._texts[column] = str(text)

    def addChild(self, child):
        self._children.append(child)

    def childCount(self):
        return len(self._children)

    def child(self, index):
        return self._children[int(index)]


class QTreeWidget(QWidget):
    itemClicked = pyqtSignal(object, int)
    itemDoubleClicked = pyqtSignal(object, int)
    currentItemChanged = pyqtSignal(object, object)

    def __init__(self, parent=None):
        self._items = []
        self._flat = []
        QWidget.__init__(self, parent)
        self._expanding = True

    def _make_tk_widget(self, parent):
        listbox = tk.Listbox(_parent_tk(parent), height=12)
        listbox.bind("<<ListboxSelect>>", self._on_select)
        return listbox

    def _refresh(self):
        self._w.delete(0, "end")
        self._flat = []

        def walk(item, depth):
            self._flat.append(item)
            self._w.insert("end", "  " * depth + item.text(0))
            for child in item._children:
                walk(child, depth + 1)

        for item in self._items:
            walk(item, 0)

    def _on_select(self, event=None):
        selection = self._w.curselection()
        if selection and int(selection[0]) < len(self._flat):
            self.itemClicked.emit(self._flat[int(selection[0])], 0)

    def addTopLevelItem(self, item):
        self._items.append(item)
        self._refresh()

    def addTopLevelItems(self, items):
        for item in items:
            self._items.append(item)
        self._refresh()

    def setHeaderLabels(self, labels):
        self._headers = [str(label) for label in labels]

    def setColumnCount(self, count):
        self._cols = int(count)

    def clear(self):
        self._items = []
        self._refresh()

    def currentItem(self):
        selection = self._w.curselection()
        if selection and int(selection[0]) < len(self._flat):
            return self._flat[int(selection[0])]
        return None

    def expandAll(self):
        pass

    def collapseAll(self):
        pass


class QCalendarWidget(QWidget):
    clicked = pyqtSignal(object)
    selectionChanged = pyqtSignal()

    def __init__(self, parent=None):
        self._date = QDate.currentDate()
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        frame = tk.Frame(_parent_tk(parent))
        self._label = tk.Label(frame, text=self._date.toString())
        self._label.pack()
        grid = tk.Frame(frame)
        grid.pack()
        for day in range(1, 32):
            row = (day - 1) // 7
            column = (day - 1) % 7
            button = tk.Button(
                grid, text=str(day), width=3, relief="qt",
                command=lambda d=day: self._pick(d))
            button.grid(row=row, column=column)
        return frame

    def _pick(self, day):
        self._date = QDate(self._date.year(), self._date.month(), day)
        self._label.config(text=self._date.toString())
        self.clicked.emit(self._date)
        self.selectionChanged.emit()

    def selectedDate(self):
        return self._date

    def setSelectedDate(self, date):
        self._date = date
        self._label.config(text=date.toString())


class QLCDNumber(QWidget):
    def __init__(self, parent=None):
        self._value = 0
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        return tk.Label(_parent_tk(parent), text="0", anchor="e")

    def display(self, value):
        self._value = value
        self._w.config(text=str(value))

    def value(self):
        return self._value

    def intValue(self):
        return int(self._value)

    def setDigitCount(self, count):
        self._digits = int(count)


class QDial(QSlider):
    pass


class QScrollBar(QSlider):
    pass


class QDateEdit(QWidget):
    _v_fixed = True  # real Qt vertical size policy: Fixed
    dateChanged = pyqtSignal(object)

    def __init__(self, date=None, parent=None):
        if isinstance(date, QWidget):
            parent = date
            date = None
        self._date = date if date is not None else QDate.currentDate()
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.StringVar(value=self._date.toString())
        entry = tk.Entry(_parent_tk(parent), textvariable=self._var)
        entry.bind("<Return>", self._on_commit)
        return entry

    def _on_commit(self, event=None):
        parts = self._var.get().split("-")
        if len(parts) == 3:
            try:
                self._date = QDate(int(parts[0]), int(parts[1]),
                                   int(parts[2]))
                self.dateChanged.emit(self._date)
            except Exception:
                pass

    def date(self):
        return self._date

    def setDate(self, date):
        self._date = date
        self._var.set(date.toString())
        self.dateChanged.emit(date)

    def setCalendarPopup(self, popup):
        self._popup = bool(popup)

    def setDisplayFormat(self, format):
        self._format = str(format)


class QTimeEdit(QDateEdit):
    timeChanged = pyqtSignal(object)

    def __init__(self, time_value=None, parent=None):
        if isinstance(time_value, QWidget):
            parent = time_value
            time_value = None
        self._time = time_value if time_value is not None \
            else QTime.currentTime()
        self._date = QDate.currentDate()
        self._var = None
        QWidget.__init__(self, parent)

    def _make_tk_widget(self, parent):
        self._var = tk.StringVar(value=self._time.toString())
        entry = tk.Entry(_parent_tk(parent), textvariable=self._var)
        entry.bind("<Return>", self._on_commit)
        return entry

    def _on_commit(self, event=None):
        parts = self._var.get().split(":")
        if len(parts) >= 2:
            try:
                self._time = QTime(int(parts[0]), int(parts[1]),
                                   int(parts[2]) if len(parts) > 2 else 0)
                self.timeChanged.emit(self._time)
            except Exception:
                pass

    def time(self):
        return self._time

    def setTime(self, time_value):
        self._time = time_value
        self._var.set(time_value.toString())
        self.timeChanged.emit(time_value)
