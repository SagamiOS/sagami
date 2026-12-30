# Standard-library compatibility shim for the SagamiOS Python subset.
# Original code for SagamiOS; not CPython, no third-party code. The parent
# wiring executes this file once and exposes _MODULES (at the end) as
# importable modules. It also runs on host CPython for self-testing.
# Supported range, honestly (anything else raises AttributeError or
# NotImplementedError instead of pretending to succeed):
#   json: dumps/loads/dump/load (indent/sort_keys/separators/ensure_ascii/
#     default), JSONEncoder/Decoder. ASCII; \uXXXX above U+007F -> "?".
#   re: compile/search/match/fullmatch/findall/finditer/sub/subn/split/
#     escape; . * + ? {m,n} greedy+lazy, [] ^ $ \d \w \s \b \A \Z,
#     groups, (?:) (?P<name>) (?=) (?!) (?i) etc, backrefs. No lookbehind
#     or possessive quantifiers. Step limit -> RuntimeError.
#   collections: Counter/defaultdict/OrderedDict/deque/namedtuple/ChainMap.
#     They wrap dict/list (subclasses carry no storage here), so isinstance
#     vs dict/list is False; protocol methods are provided. namedtuple is
#     not a tuple but supports index/iterate/_asdict/_replace.
#   itertools: chain/count/cycle/repeat/islice/product/permutations/
#     combinations(_with_replacement)/accumulate/groupby/compress/
#     dropwhile/takewhile/starmap/zip_longest/tee/pairwise/batched. Finite
#     results are lists (groupby groups too); count/cycle/repeat and chain
#     over an iterator are lazy: consume with next()/islice, never list().
#   functools: partial/reduce/lru_cache/cache/wraps/update_wrapper/
#     cmp_to_key/total_ordering/singledispatch/cached_property.
#   datetime: date/time/datetime/timedelta/timezone, today/now/utcnow,
#     isoformat/fromisoformat, strftime/strptime (%Y %y %m %d %H %M %S %f
#     %j %I %p %A %a %B %b %%), arithmetic/comparisons. Naive; timestamp
#     conversions are UTC-based (no time-zone database).
#   pathlib: Path/PurePath, / join, name/suffix/stem/parent/parts,
#     exists/is_file/is_dir, read_text/write_text, mkdir/unlink/rename,
#     iterdir, glob (simple * ? [..], no **), with_name/suffix, cwd/home.
#   csv: reader/writer/DictReader/DictWriter, quoting modes, quoted fields
#     with embedded commas/quotes/newlines. Readers parse eagerly.
#   urllib.parse: quote/unquote(_plus)/urlencode/parse_qs(l)/urlparse/
#     urlunparse/urljoin, ASCII percent-encoding. urllib.request: Request
#     objects and data: URLs only; http/https/ftp raise OSError (no network
#     stack for Python). urllib.error: URLError/HTTPError alias OSError.
#   textwrap: wrap/fill/shorten/dedent/indent/TextWrapper.
#   statistics: mean/fmean/median(_low/_high)/mode/multimode/pvariance/
#     variance/pstdev/stdev/harmonic_mean/geometric_mean/quantiles.
#   heapq: heappush/pop/heapify/heappushpop/heapreplace/nlargest/
#     nsmallest/merge (list). bisect: bisect/insort _left/_right.
#   base64: b64/urlsafe/standard/b32/b16 encode+decode; binascii:
#     hexlify/unhexlify/crc32. No bytes type here: str (1 byte/char) or
#     list of ints in, str out. hashlib: md5/sha1/sha224/sha256 pure
#     Python, new/update/digest/hexdigest/copy; digest() is str,
#     hexdigest() exact; sha384/512/blake2/shake NotImplementedError.
#   copy: copy/deepcopy (list/dict/set/tuple, plain objects, cycles).
#   operator: arithmetic/comparison/logic, item/attrgetter, methodcaller.
#   io: StringIO/BytesIO (str-backed), SEEK_*, open is the built-in open.
#   enum: functional Enum("Color", ["RED", ...]) gives real members
#     (iterate, lookup by value/name). Class syntax class Color(Enum):
#     RED = 1 cannot be rewritten without metaclasses, so Color.RED stays
#     the raw value; Color(1) still builds a member. IntEnum/Flag/
#     IntFlag/auto/unique follow the same rule.
#   dataclasses: @dataclass over fields with a default or field(); bare
#     annotations carry no value here and cannot be discovered. init/
#     repr/eq/order/frozen, field(default/default_factory), fields/asdict/
#     astuple/replace/is_dataclass, __post_init__.
#   typing: dummy subscriptable annotations (Any/List/Dict/Optional/Union/
#     Callable/Iterable/...), TypeVar, Generic/Protocol bases, cast,
#     TYPE_CHECKING=False, NamedTuple/TypedDict/NewType functional forms.
#     No runtime type checking.
import math as _math; import os as _os; import time as _time

# ---- helpers ----
def _is_int(x): return isinstance(x, int) and (not isinstance(x, bool))
def _is_num(x): return isinstance(x, int) or isinstance(x, float)
def _typename(x):
    try: return type(x).__name__
    except Exception: return 'object'
def _pad(n, width):
    s = str(abs(n))
    while len(s) < width: s = '0' + s
    return '-' + s if n < 0 else s
def _hex(n, width):
    digits = '0123456789abcdef'
    if n == 0: s = '0'
    else:
        s = ''
        while n > 0:
            s = digits[n & 15] + s; n = n >> 4
    while len(s) < width: s = '0' + s
    return s
class _Iter(object):
    def __init__(self, next_fn): self._next_fn = next_fn
    def __iter__(self): return self
    def __next__(self): return self._next_fn()
def _puller(obj):
    if hasattr(obj, '__next__'): return lambda: next(obj)
    it = iter(obj); return lambda: next(it)
def _to_list(obj):
    if isinstance(obj, list): return list(obj)
    if isinstance(obj, tuple): return list(obj)
    if isinstance(obj, str): return [c for c in obj]
    if isinstance(obj, dict): return list(obj.keys())
    if isinstance(obj, set): return [x for x in obj]
    pull = _puller(obj); out = []
    while True:
        try: out.append(pull())
        except StopIteration: return out
def _byte_list(data):
    if isinstance(data, str): return [ord(c) & 255 for c in data]
    if isinstance(data, list) or isinstance(data, tuple):
        out = []
        for b in data:
            if not _is_int(b) or b < 0 or b > 255: raise ValueError('bytes must be in range(0, 256)')
            out.append(b)
        return out
    raise TypeError('expected str or list of ints, got ' + _typename(data))
def _byte_str(bs): return ''.join([chr(b & 255) for b in bs])

# ---- collections ----
class Counter(object):
    def __init__(self, iterable=None, **kw):
        self._d = {}
        if iterable is not None: self.update(iterable)
        if kw: self.update(kw)
    def update(self, iterable=None, **kw):
        if iterable is not None:
            if isinstance(iterable, Counter):
                for k in iterable.keys(): self._d[k] = self._d.get(k, 0) + iterable[k]
            elif isinstance(iterable, dict):
                for k in iterable.keys(): self._d[k] = self._d.get(k, 0) + iterable[k]
            else:
                for k in _to_list(iterable): self._d[k] = self._d.get(k, 0) + 1
        for k in kw.keys(): self._d[k] = self._d.get(k, 0) + kw[k]
    def subtract(self, iterable=None, **kw):
        if iterable is not None:
            if isinstance(iterable, Counter) or isinstance(iterable, dict):
                for k in iterable.keys(): self._d[k] = self._d.get(k, 0) - iterable[k]
            else:
                for k in _to_list(iterable): self._d[k] = self._d.get(k, 0) - 1
        for k in kw.keys(): self._d[k] = self._d.get(k, 0) - kw[k]
    def most_common(self, n=None):
        items = [(k, self._d[k]) for k in self._d.keys()]; items.sort(key=lambda kv: -kv[1])
        return items if n is None else items[:n]
    def elements(self):
        out = []
        for k in self._d.keys():
            for i in range(self._d[k]): out.append(k)
        return out
    def total(self): return sum([self._d[k] for k in self._d.keys()])
    def __getitem__(self, k): return self._d.get(k, 0)
    def __setitem__(self, k, v): self._d[k] = v
    def __delitem__(self, k): del self._d[k]
    def __contains__(self, k): return k in self._d
    def __iter__(self): return iter(list(self._d.keys()))
    def __len__(self): return len(self._d)
    def keys(self): return list(self._d.keys())
    def values(self): return list(self._d.values())
    def items(self): return [(k, self._d[k]) for k in self._d.keys()]
    def get(self, k, default=None): return self._d.get(k, default)
    def pop(self, k, *args):
        if k in self._d:
            v = self._d[k]; del self._d[k]; return v
        if args: return args[0]
        raise KeyError(repr(k))
    def setdefault(self, k, default=0):
        if k not in self._d: self._d[k] = default
        return self._d[k]
    def clear(self): self._d = {}
    def copy(self):
        c = Counter(); c._d = dict(self._d); return c
    def _combine(self, other, fn, keep_positive):
        out = Counter(); keys = list(self._d.keys())
        for k in other.keys():
            if k not in self._d: keys.append(k)
        for k in keys:
            v = fn(self._d.get(k, 0), other[k] if isinstance(other, Counter) else other.get(k, 0))
            if not keep_positive or v > 0: out._d[k] = v
        return out
    def __add__(self, other): return self._combine(other, lambda a, b: a + b, True)
    def __sub__(self, other): return self._combine(other, lambda a, b: a - b, True)
    def __and__(self, other): return self._combine(other, lambda a, b: min(a, b), True)
    def __or__(self, other): return self._combine(other, lambda a, b: max(a, b), True)
    def __eq__(self, other):
        if isinstance(other, Counter): return self._d == other._d
        if isinstance(other, dict): return self._d == other
        return False
    def __ne__(self, other): return not self.__eq__(other)
    def __repr__(self):
        if not self._d: return 'Counter()'
        inner = ', '.join([repr(k) + ': ' + repr(self._d[k]) for k, v in self.most_common()])
        return 'Counter({' + inner + '})'
    __str__ = __repr__
class defaultdict(object):
    def __init__(self, default_factory=None, *args, **kw):
        if default_factory is not None and (not callable(default_factory)):
            raise TypeError('first argument must be callable or None')
        self.default_factory = default_factory; self._d = {}
        if args: self.update(args[0])
        if kw: self.update(kw)
    def __getitem__(self, k):
        if k in self._d: return self._d[k]
        if self.default_factory is None: raise KeyError(repr(k))
        v = self.default_factory(); self._d[k] = v; return v
    def __setitem__(self, k, v): self._d[k] = v
    def __delitem__(self, k): del self._d[k]
    def __contains__(self, k): return k in self._d
    def __iter__(self): return iter(list(self._d.keys()))
    def __len__(self): return len(self._d)
    def keys(self): return list(self._d.keys())
    def values(self): return list(self._d.values())
    def items(self): return [(k, self._d[k]) for k in self._d.keys()]
    def get(self, k, default=None): return self._d.get(k, default)
    def pop(self, k, *args):
        if k in self._d:
            v = self._d[k]; del self._d[k]; return v
        if args: return args[0]
        raise KeyError(repr(k))
    def setdefault(self, k, default=None):
        if k not in self._d: self._d[k] = default
        return self._d[k]
    def update(self, other=None, **kw):
        if other is not None:
            if isinstance(other, dict) or hasattr(other, 'keys'):
                for k in other.keys(): self._d[k] = other[k]
            else:
                for pair in _to_list(other): self._d[pair[0]] = pair[1]
        for k in kw.keys(): self._d[k] = kw[k]
    def clear(self): self._d = {}
    def copy(self):
        c = defaultdict(self.default_factory); c._d = dict(self._d); return c
    def __eq__(self, other):
        if isinstance(other, defaultdict): return self._d == other._d
        if isinstance(other, dict): return self._d == other
        return False
    def __ne__(self, other): return not self.__eq__(other)
    def __repr__(self): return 'defaultdict(' + repr(self.default_factory) + ', ' + repr(self._d) + ')'
    __str__ = __repr__
class OrderedDict(object):
    def __init__(self, *args, **kw):
        self._d = {}; self._keys = []
        if args: self.update(args[0])
        if kw: self.update(kw)
    def __setitem__(self, k, v):
        if k not in self._d: self._keys.append(k)
        self._d[k] = v
    def __getitem__(self, k): return self._d[k]
    def __delitem__(self, k):
        del self._d[k]; self._keys.remove(k)
    def __contains__(self, k): return k in self._d
    def __iter__(self): return iter(list(self._keys))
    def __len__(self): return len(self._keys)
    def keys(self): return list(self._keys)
    def values(self): return [self._d[k] for k in self._keys]
    def items(self): return [(k, self._d[k]) for k in self._keys]
    def get(self, k, default=None): return self._d.get(k, default)
    def pop(self, k, *args):
        if k in self._d:
            v = self._d[k]; del self[k]; return v
        if args: return args[0]
        raise KeyError(repr(k))
    def popitem(self, last=True):
        if not self._keys: raise KeyError('dictionary is empty')
        k = self._keys[-1] if last else self._keys[0]; v = self._d[k]; del self[k]; return (k, v)
    def move_to_end(self, k, last=True):
        if k not in self._d: raise KeyError(repr(k))
        self._keys.remove(k)
        if last: self._keys.append(k)
        else: self._keys.insert(0, k)
    def setdefault(self, k, default=None):
        if k not in self._d: self[k] = default
        return self._d[k]
    def update(self, other=None, **kw):
        if other is not None:
            if isinstance(other, dict) or hasattr(other, 'keys'):
                for k in other.keys(): self[k] = other[k]
            else:
                for pair in _to_list(other): self[pair[0]] = pair[1]
        for k in kw.keys(): self[k] = kw[k]
    def clear(self):
        self._d = {}; self._keys = []
    def copy(self):
        c = OrderedDict(); c.update(self); return c
    def __eq__(self, other):
        if isinstance(other, OrderedDict): return self.items() == other.items()
        if isinstance(other, dict): return self._d == other
        return False
    def __ne__(self, other): return not self.__eq__(other)
    def __repr__(self):
        inner = ', '.join([repr(k) + ': ' + repr(self._d[k]) for k in self._keys])
        return 'OrderedDict({' + inner + '})' if inner else 'OrderedDict()'
    __str__ = __repr__
class deque(object):
    def __init__(self, iterable=None, maxlen=None):
        self._items = []; self.maxlen = maxlen
        if iterable is not None: self.extend(iterable)
    def _trim(self):
        if self.maxlen is not None:
            while len(self._items) > self.maxlen: self._items.pop(0)
    def append(self, x):
        self._items.append(x); self._trim()
    def appendleft(self, x):
        self._items.insert(0, x)
        if self.maxlen is not None:
            while len(self._items) > self.maxlen: self._items.pop()
    def pop(self):
        if not self._items: raise IndexError('pop from an empty deque')
        return self._items.pop()
    def popleft(self):
        if not self._items: raise IndexError('pop from an empty deque')
        return self._items.pop(0)
    def extend(self, iterable):
        for x in _to_list(iterable): self.append(x)
    def extendleft(self, iterable):
        for x in _to_list(iterable): self.appendleft(x)
    def rotate(self, n=1):
        if not self._items: return
        n = n % len(self._items)
        if n: self._items = self._items[-n:] + self._items[:-n]
    def remove(self, x): self._items.remove(x)
    def index(self, x, start=0, stop=None):
        items = self._items if stop is None else self._items[:stop]; return items.index(x, start)
    def count(self, x): return self._items.count(x)
    def clear(self): self._items = []
    def copy(self):
        d = deque(maxlen=self.maxlen); d._items = list(self._items); return d
    def reverse(self): self._items.reverse()
    def __len__(self): return len(self._items)
    def __iter__(self): return iter(list(self._items))
    def __contains__(self, x): return x in self._items
    def __getitem__(self, i): return self._items[i]
    def __setitem__(self, i, v): self._items[i] = v
    def __delitem__(self, i): del self._items[i]
    def __eq__(self, other):
        if isinstance(other, deque): return self._items == other._items
        return False
    def __ne__(self, other): return not self.__eq__(other)
    def __add__(self, other):
        if not isinstance(other, deque): raise TypeError('can only concatenate deque to deque')
        d = deque(maxlen=self.maxlen); d._items = self._items + other._items; d._trim(); return d
    def __mul__(self, n):
        d = deque(maxlen=self.maxlen); d._items = self._items * n; d._trim(); return d
    __rmul__ = __mul__
    def __repr__(self):
        if self.maxlen is None: return 'deque(' + repr(self._items) + ')'
        return 'deque(' + repr(self._items) + ', maxlen=' + repr(self.maxlen) + ')'
    __str__ = __repr__
def namedtuple(typename, field_names, defaults=None, rename=False):
    if isinstance(field_names, str): fields = field_names.replace(',', ' ').split()
    else: fields = [str(f) for f in _to_list(field_names)]
    for i in range(len(fields)):
        f = fields[i]
        if rename and (not f.isalnum() or f[0].isdigit() or f.startswith('_')): fields[i] = '_' + str(i)
    defaults = list(defaults) if defaults is not None else []; ndef = len(defaults)
    class _NamedTuple(object):
        _fields = tuple(fields); _field_defaults = {}
        def __init__(self, *args, **kw):
            vals = list(args)
            if len(vals) > len(fields): raise TypeError(typename + ' takes ' + str(len(fields)) + ' arguments')
            for i in range(len(vals), len(fields)):
                name = fields[i]
                if name in kw:
                    vals.append(kw[name]); del kw[name]
                elif i >= len(fields) - ndef: vals.append(defaults[i - (len(fields) - ndef)])
                else: raise TypeError(typename + ' missing argument: ' + name)
            if kw: raise TypeError(typename + ' got unexpected keyword: ' + list(kw.keys())[0])
            self._vals = tuple(vals)
            for i in range(len(fields)): setattr(self, fields[i], vals[i])
        def __len__(self): return len(self._vals)
        def __iter__(self): return iter(list(self._vals))
        def __getitem__(self, i): return self._vals[i]
        def __contains__(self, x): return x in self._vals
        def __eq__(self, other):
            if isinstance(other, _NamedTuple): return self._vals == other._vals
            if isinstance(other, tuple): return self._vals == other
            return False
        def __ne__(self, other): return not self.__eq__(other)
        def __lt__(self, other): return self._vals < tuple(_to_list(other))
        def __le__(self, other): return self._vals <= tuple(_to_list(other))
        def __gt__(self, other): return self._vals > tuple(_to_list(other))
        def __ge__(self, other): return self._vals >= tuple(_to_list(other))
        def __hash__(self): return hash(self._vals)
        def __add__(self, other): return self._vals + tuple(_to_list(other))
        def __mul__(self, n): return self._vals * n
        def index(self, x, *args): return self._vals.index(x, *args)
        def count(self, x): return self._vals.count(x)
        def _asdict(self):
            d = {}
            for i in range(len(fields)): d[fields[i]] = self._vals[i]
            return d
        def _replace(self, **kw):
            d = self._asdict()
            for k in kw.keys():
                if k not in d: raise ValueError('got unexpected field: ' + k)
                d[k] = kw[k]
            return _NamedTuple(*[d[f] for f in fields])
        def __repr__(self):
            inner = ', '.join([fields[i] + '=' + repr(self._vals[i]) for i in range(len(fields))])
            return typename + '(' + inner + ')'
        __str__ = __repr__
    for i in range(ndef): _NamedTuple._field_defaults[fields[len(fields) - ndef + i]] = defaults[i]
    try:
        _NamedTuple.__name__ = typename; _NamedTuple.__qualname__ = typename
    except Exception: pass
    return _NamedTuple
class ChainMap(object):
    def __init__(self, *maps): self.maps = list(maps) if maps else [{}]
    def __getitem__(self, k):
        for m in self.maps:
            if k in m: return m[k]
        raise KeyError(repr(k))
    def __setitem__(self, k, v): self.maps[0][k] = v
    def __delitem__(self, k):
        if k in self.maps[0]: del self.maps[0][k]
        else: raise KeyError(repr(k))
    def __contains__(self, k):
        for m in self.maps:
            if k in m: return True
        return False
    def __len__(self): return len(self.keys())
    def __iter__(self): return iter(self.keys())
    def keys(self):
        seen = []
        for m in self.maps:
            for k in m.keys():
                if k not in seen: seen.append(k)
        return seen
    def values(self): return [self[k] for k in self.keys()]
    def items(self): return [(k, self[k]) for k in self.keys()]
    def get(self, k, default=None):
        for m in self.maps:
            if k in m: return m[k]
        return default
    def new_child(self, m=None):
        child = ChainMap(m if m is not None else {}); child.maps = child.maps + self.maps; return child
    @property
    def parents(self): return ChainMap(*self.maps[1:]) if len(self.maps) > 1 else ChainMap()
    def __repr__(self): return 'ChainMap(' + ', '.join([repr(m) for m in self.maps]) + ')'
    __str__ = __repr__

# ---- itertools (finite results are lists; see header) ----
def _it_chain(*iterables):
    if all([isinstance(x, list) or isinstance(x, tuple) or isinstance(x, str) or isinstance(x, dict) or isinstance(x,
        set) for x in iterables]):
        out = []
        for x in iterables: out.extend(_to_list(x))
        return out
    state = {'i': 0, 'pull': None}
    def nxt():
        while state['i'] < len(iterables):
            if state['pull'] is None: state['pull'] = _puller(iterables[state['i']])
            try: return state['pull']()
            except StopIteration:
                state['i'] += 1; state['pull'] = None
        raise StopIteration()
    return _Iter(nxt)
class _ChainFactory(object):
    def __call__(self, *iterables): return _it_chain(*iterables)
    def from_iterable(self, iterables): return _it_chain(*_to_list(iterables))
_it_chain_obj = _ChainFactory()
def _it_count(start=0, step=1):
    state = {'v': start}
    def nxt():
        v = state['v']; state['v'] = v + step; return v
    return _Iter(nxt)
def _it_cycle(iterable):
    items = _to_list(iterable); state = {'i': 0}
    def nxt():
        if not items: raise StopIteration()
        v = items[state['i'] % len(items)]; state['i'] += 1; return v
    return _Iter(nxt)
def _it_repeat(obj, times=None):
    state = {'n': 0}
    def nxt():
        if times is not None and state['n'] >= times: raise StopIteration()
        state['n'] += 1; return obj
    return _Iter(nxt)
def _it_islice(iterable, *args):
    if len(args) == 1: start, stop, step = (0, args[0], 1)
    elif len(args) == 2: start, stop, step = (args[0], args[1], 1)
    elif len(args) == 3: start, stop, step = args
    else: raise TypeError('islice expected 2 to 4 arguments')
    if step is None: step = 1
    if start < 0 or step <= 0 or (stop is not None and stop < 0):
        raise ValueError('indices for islice() must be None or non-negative')
    pull = _puller(iterable); out = []; i = 0
    while stop is None or i < stop:
        try: v = pull()
        except StopIteration: break
        if i >= start and (i - start) % step == 0: out.append(v)
        i += 1
        if stop is None and len(out) > 1000000: raise RuntimeError('islice without stop over infinite input')
    return out
def _it_product(*iterables, **kw):
    pools = [_to_list(x) for x in iterables]; repeat = kw.get('repeat', 1); pools = pools * repeat; result = [()]
    for pool in pools: result = _product_step(result, pool)
    return result
def _product_step(result, pool):
    out = []
    for x in result:
        for y in pool: out.append(x + (y,))
    return out
def _it_permutations(iterable, r=None):
    pool = _to_list(iterable); n = len(pool)
    if r is None: r = n
    if r < 0 or r > n: return []
    out = []; used = [False] * n; cur = []
    def rec():
        if len(cur) == r:
            out.append(tuple(cur)); return
        for i in range(n):
            if not used[i]:
                used[i] = True; cur.append(pool[i]); rec(); cur.pop(); used[i] = False
    rec(); return out
def _it_combinations(iterable, r, replacement=False):
    pool = _to_list(iterable); n = len(pool)
    if r < 0: raise ValueError('r must be non-negative')
    out = []; cur = []
    def rec(start):
        if len(cur) == r:
            out.append(tuple(cur)); return
        for i in range(start, n):
            cur.append(pool[i]); rec(i if replacement else i + 1); cur.pop()
    rec(0); return out
def _it_accumulate(iterable, func=None, initial=None):
    items = _to_list(iterable); out = []
    if initial is not None:
        acc = initial; out.append(acc); start = 0
    elif items:
        acc = items[0]; out.append(acc); start = 1
    else: return out
    for i in range(start, len(items)):
        acc = func(acc, items[i]) if func is not None else acc + items[i]; out.append(acc)
    return out
def _it_groupby(iterable, key=None):
    out = []
    for item in _to_list(iterable):
        k = key(item) if key is not None else item
        if out and out[-1][0] == k: out[-1][1].append(item)
        else: out.append((k, [item]))
    return out
def _it_compress(data, selectors):
    d = _to_list(data); s = _to_list(selectors); return [d[i] for i in range(min(len(d), len(s))) if s[i]]
def _it_dropwhile(pred, iterable):
    out = []; dropping = True
    for x in _to_list(iterable):
        if dropping and pred(x): continue
        dropping = False; out.append(x)
    return out
def _it_takewhile(pred, iterable):
    out = []
    for x in _to_list(iterable):
        if not pred(x): break
        out.append(x)
    return out
def _it_starmap(func, iterable): return [func(*args) for args in _to_list(iterable)]
def _it_zip_longest(*iterables, **kw):
    fill = kw.get('fillvalue', None); pools = [_to_list(x) for x in iterables]; n = 0
    for p in pools: n = max(n, len(p))
    out = []
    for i in range(n): out.append(tuple([p[i] if i < len(p) else fill for p in pools]))
    return out
def _it_tee(iterable, n=2):
    items = _to_list(iterable); return tuple([list(items) for i in range(n)])
def _it_pairwise(iterable):
    items = _to_list(iterable); return [(items[i], items[i + 1]) for i in range(len(items) - 1)]
def _it_batched(iterable, n, strict=False):
    if n < 1: raise ValueError('n must be at least one')
    items = _to_list(iterable); out = [tuple(items[i:i + n]) for i in range(0, len(items), n)]
    if strict and out and (len(out[-1]) != n): raise ValueError('batched(): incomplete batch')
    return out

# ---- functools / operator / copy ----
class partial(object):
    def __init__(self, func, *args, **kw):
        if isinstance(func, partial):
            self.func = func.func; merged = dict(func.keywords); merged.update(kw); self.args = func.args + args
            self.keywords = merged
        else:
            self.func = func; self.args = args; self.keywords = kw
    def __call__(self, *args, **kw):
        merged = dict(self.keywords); merged.update(kw); return self.func(*self.args + args, **merged)
    def __repr__(self):
        return 'functools.partial(' + repr(self.func) + ', ' + repr(self.args) + ', ' + repr(self.keywords) + ')'
def _ft_reduce(func, iterable, *initial):
    items = _to_list(iterable)
    if initial:
        acc = initial[0]; start = 0
    elif items:
        acc = items[0]; start = 1
    else: raise TypeError('reduce() of empty iterable with no initial value')
    for i in range(start, len(items)): acc = func(acc, items[i])
    return acc
def _ft_wraps(wrapped):
    def decorate(wrapper):
        for attr in ['__name__', '__doc__', '__module__']:
            try: setattr(wrapper, attr, getattr(wrapped, attr))
            except Exception: pass
        try: wrapper.__wrapped__ = wrapped
        except Exception: pass
        return wrapper
    return decorate
def _ft_update_wrapper(wrapper, wrapped): return _ft_wraps(wrapped)(wrapper)
class _Cached(object):
    def __init__(self, func, maxsize):
        self._func = func; self._maxsize = maxsize; self._cache = {}; self._order = []; self._hits = 0
        self._misses = 0; self.__wrapped__ = func
        try: self.__name__ = func.__name__
        except Exception: pass
    def __call__(self, *args, **kw):
        key = (args, tuple(sorted([(k, kw[k]) for k in kw.keys()])))
        if key in self._cache:
            self._hits += 1; return self._cache[key]
        self._misses += 1; result = self._func(*args, **kw)
        if self._maxsize is None or self._maxsize > 0:
            self._cache[key] = result; self._order.append(key)
            if self._maxsize is not None:
                while len(self._order) > self._maxsize:
                    old = self._order.pop(0)
                    if old in self._cache: del self._cache[old]
        return result
    def cache_info(self): return (self._hits, self._misses, self._maxsize, len(self._cache))
    def cache_clear(self):
        self._cache = {}; self._order = []; self._hits = 0; self._misses = 0
def _ft_lru_cache(maxsize=128, typed=False, **kw):
    if callable(maxsize): return _Cached(maxsize, 128)
    def decorate(func): return _Cached(func, maxsize)
    return decorate
class _CmpKey(object):
    def __init__(self, obj, cmp_fn):
        self.obj = obj; self._cmp = cmp_fn
    def __lt__(self, other): return self._cmp(self.obj, other.obj) < 0
    def __le__(self, other): return self._cmp(self.obj, other.obj) <= 0
    def __gt__(self, other): return self._cmp(self.obj, other.obj) > 0
    def __ge__(self, other): return self._cmp(self.obj, other.obj) >= 0
    def __eq__(self, other): return isinstance(other, _CmpKey) and self._cmp(self.obj, other.obj) == 0
    def __ne__(self, other): return not self.__eq__(other)
def _ft_cmp_to_key(cmp_fn): return lambda obj: _CmpKey(obj, cmp_fn)
def _ft_total_ordering(cls):
    ops = {'__lt__': lambda a, b: not (a > b or a == b), '__le__': lambda a, b: a < b or a == b, '__gt__': lambda a,
        b: not (a < b or a == b), '__ge__': lambda a, b: a > b or a == b}
    defined = [name for name in ops.keys() if name in cls.__dict__]
    if not defined: raise ValueError('must define at least one ordering operation')
    for name in ops.keys():
        if name not in cls.__dict__: setattr(cls, name, ops[name])
    return cls
class _SingleDispatch(object):
    def __init__(self, func):
        self._func = func; self._registry = {}; self.__wrapped__ = func
    def register(self, typ, func=None):
        if func is None:
            def decorate(f):
                self._registry[typ] = f; return f
            return decorate
        self._registry[typ] = func; return func
    def dispatch(self, typ):
        for t in self._registry.keys():
            try:
                if issubclass(typ, t): return self._registry[t]
            except Exception: pass
        return self._func
    def __call__(self, *args, **kw):
        if not args: raise TypeError('singledispatch function needs an argument')
        return self.dispatch(type(args[0]))(*args, **kw)
def _ft_singledispatch(func): return _SingleDispatch(func)
class _CachedProperty(object):
    def __init__(self, func):
        self._func = func; self._name = None
        try: self.__name__ = func.__name__
        except Exception: pass
    def __set_name__(self, owner, name): self._name = name
    def __get__(self, obj, objtype=None):
        if obj is None: return self
        name = self._name
        if name is None: name = getattr(self._func, '__name__', '_cached_value')
        cache = obj.__dict__
        if name in cache: return cache[name]
        value = self._func(obj)
        try: setattr(obj, name, value)
        except Exception: pass
        return value
def _op_itemgetter(*items):
    if len(items) == 1:
        item = items[0]; return lambda obj: obj[item]
    return lambda obj: tuple([obj[i] for i in items])
def _op_attrgetter(*attrs):
    def get_one(obj, attr):
        for part in attr.split('.'): obj = getattr(obj, part)
        return obj
    if len(attrs) == 1: return lambda obj: get_one(obj, attrs[0])
    return lambda obj: tuple([get_one(obj, a) for a in attrs])
def _op_methodcaller(name, *args, **kw): return lambda obj: getattr(obj, name)(*args, **kw)
def _copy_shallow(x):
    if isinstance(x, list): return list(x)
    if isinstance(x, dict): return dict(x)
    if isinstance(x, set): return set([v for v in x])
    if isinstance(x, tuple): return tuple(x)
    if hasattr(x, 'copy') and callable(getattr(x, 'copy')) and (not isinstance(x, str)):
        try: return x.copy()
        except Exception: pass
    if hasattr(x, '__dict__'):
        try:
            cls = type(x); new = object.__new__(cls)
            for k in x.__dict__.keys(): setattr(new, k, x.__dict__[k])
            return new
        except Exception: return x
    return x
def _copy_deep(x, memo=None):
    if memo is None: memo = {}
    oid = id(x)
    if oid in memo: return memo[oid]
    if isinstance(x, list):
        out = []; memo[oid] = out
        for v in x: out.append(_copy_deep(v, memo))
        return out
    if isinstance(x, dict):
        out = {}; memo[oid] = out
        for k in x.keys(): out[_copy_deep(k, memo)] = _copy_deep(x[k], memo)
        return out
    if isinstance(x, set):
        out = set(); memo[oid] = out
        for v in x: out.add(_copy_deep(v, memo))
        return out
    if isinstance(x, tuple): return tuple([_copy_deep(v, memo) for v in x])
    if hasattr(x, '__dict__') and (not isinstance(x, str)) and (not _is_num(x)) and (x is not None):
        try:
            cls = type(x); new = object.__new__(cls); memo[oid] = new
            for k in x.__dict__.keys(): setattr(new, k, _copy_deep(x.__dict__[k], memo))
            return new
        except Exception: return x
    return x

# ---- io ----
class _StringIO(object):
    def __init__(self, initial=''):
        self._buf = initial if initial is not None else ''; self._pos = 0; self.closed = False
    def _check(self):
        if self.closed: raise ValueError('I/O operation on closed file')
    def write(self, s):
        self._check(); s = str(s); buf = self._buf
        if self._pos > len(buf): buf = buf + ' ' * (self._pos - len(buf))
        self._buf = buf[:self._pos] + s + buf[self._pos + len(s):]; self._pos += len(s); return len(s)
    def read(self, size=-1):
        self._check()
        if size is None or size < 0:
            out = self._buf[self._pos:]; self._pos = len(self._buf)
        else:
            out = self._buf[self._pos:self._pos + size]; self._pos += len(out)
        return out
    def readline(self, size=-1):
        self._check()
        if self._pos >= len(self._buf): return ''
        idx = self._buf.find('\n', self._pos); end = len(self._buf) if idx < 0 else idx + 1
        if size is not None and size >= 0: end = min(end, self._pos + size)
        out = self._buf[self._pos:end]; self._pos = end; return out
    def readlines(self, hint=-1):
        lines = []
        while True:
            line = self.readline()
            if line == '': return lines
            lines.append(line)
    def writelines(self, lines):
        for line in _to_list(lines): self.write(line)
    def seek(self, offset, whence=0):
        self._check()
        if whence == 0: self._pos = offset
        elif whence == 1: self._pos += offset
        elif whence == 2: self._pos = len(self._buf) + offset
        else: raise ValueError('invalid whence')
        if self._pos < 0: raise ValueError('negative seek position')
        return self._pos
    def tell(self): return self._pos
    def truncate(self, size=None):
        self._check()
        if size is None: size = self._pos
        self._buf = self._buf[:size]; return size
    def getvalue(self): return self._buf
    def flush(self): self._check()
    def close(self): self.closed = True
    def readable(self): return True
    def writable(self): return True
    def seekable(self): return True
    def __iter__(self): return self
    def __next__(self):
        line = self.readline()
        if line == '': raise StopIteration()
        return line
    def __enter__(self): return self
    def __exit__(self, *args):
        self.close(); return False
class _IOBase(object): pass

# ---- json ----
_JSON_ESCAPES = {'"': '\\"', '\\': '\\\\', '\n': '\\n', '\r': '\\r', '\t': '\\t', '\x08': '\\b', '\x0c': '\\f'}
def _json_quote(s, ensure_ascii):
    out = ['"']
    for c in s:
        if c in _JSON_ESCAPES: out.append(_JSON_ESCAPES[c])
        elif ord(c) < 32 or (ensure_ascii and ord(c) > 126): out.append('\\u' + _hex(ord(c), 4))
        else: out.append(c)
    out.append('"'); return ''.join(out)
def _json_dumps(obj, indent=None, sort_keys=False, separators=None, ensure_ascii=True, default=None, **kw):
    if separators is None: separators = (',', ': ') if indent is not None else (', ', ': ')
    item_sep, key_sep = separators
    def encode(o, level):
        if o is None: return 'null'
        if o is True: return 'true'
        if o is False: return 'false'
        if isinstance(o, str): return _json_quote(o, ensure_ascii)
        if _is_int(o): return str(o)
        if isinstance(o, float):
            if o != o: return 'NaN'
            if o == _math.inf: return 'Infinity'
            if o == -_math.inf: return '-Infinity'
            return repr(o)
        if isinstance(o, list) or isinstance(o, tuple) or isinstance(o, deque) or (hasattr(o,
            '_fields') and hasattr(o, '_asdict')):
            items = _to_list(o)
            if not items: return '[]'
            parts = [encode(v, level + 1) for v in items]
            if indent is None: return '[' + item_sep.join(parts) + ']'
            pad = ' ' * (indent * (level + 1)); pad_end = ' ' * (indent * level)
            return '[\n' + pad + (',' + '\n' + pad).join(parts) + '\n' + pad_end + ']'
        if isinstance(o, dict) or isinstance(o, Counter) or isinstance(o, defaultdict) or isinstance(o,
            OrderedDict) or isinstance(o, ChainMap):
            keys = list(o.keys()); pairs = []
            for k in keys:
                if isinstance(k, str): ks = k
                elif _is_int(k) or isinstance(k, float): ks = str(k)
                elif k is True: ks = 'true'
                elif k is False: ks = 'false'
                elif k is None: ks = 'null'
                else: raise TypeError('keys must be str, int, float, bool or None, not ' + _typename(k))
                pairs.append((ks, o[k]))
            if sort_keys: pairs.sort(key=lambda kv: kv[0])
            if not pairs: return '{}'
            parts = [_json_quote(k, ensure_ascii) + key_sep + encode(v, level + 1) for k, v in pairs]
            if indent is None: return '{' + item_sep.join(parts) + '}'
            pad = ' ' * (indent * (level + 1)); pad_end = ' ' * (indent * level)
            return '{\n' + pad + (',' + '\n' + pad).join(parts) + '\n' + pad_end + '}'
        if default is not None: return encode(default(o), level)
        raise TypeError('object of type ' + _typename(o) + ' is not JSON serializable')
    return encode(obj, 0)
class _JsonParser(object):
    def __init__(self, text):
        self.s = text; self.i = 0; self.n = len(text)
    def error(self, msg): raise ValueError(msg + ' at char ' + str(self.i))
    def ws(self):
        while self.i < self.n and self.s[self.i] in ' \t\n\r': self.i += 1
    def parse(self):
        self.ws(); value = self.value(); self.ws()
        if self.i != self.n: self.error('Extra data')
        return value
    def value(self):
        self.ws()
        if self.i >= self.n: self.error('Expecting value')
        c = self.s[self.i]
        if c == '{': return self.obj()
        if c == '[': return self.arr()
        if c == '"': return self.string()
        if self.s[self.i:self.i + 4] == 'true':
            self.i += 4; return True
        if self.s[self.i:self.i + 5] == 'false':
            self.i += 5; return False
        if self.s[self.i:self.i + 4] == 'null':
            self.i += 4; return None
        if self.s[self.i:self.i + 3] == 'NaN':
            self.i += 3; return _math.nan
        if self.s[self.i:self.i + 8] == 'Infinity':
            self.i += 8; return _math.inf
        if self.s[self.i:self.i + 9] == '-Infinity':
            self.i += 9; return -_math.inf
        return self.number()
    def obj(self):
        self.i += 1; out = {}; self.ws()
        if self.i < self.n and self.s[self.i] == '}':
            self.i += 1; return out
        while True:
            self.ws()
            if self.i >= self.n or self.s[self.i] != '"': self.error('Expecting property name')
            key = self.string(); self.ws()
            if self.i >= self.n or self.s[self.i] != ':': self.error("Expecting ':' delimiter")
            self.i += 1; out[key] = self.value(); self.ws()
            if self.i < self.n and self.s[self.i] == ',':
                self.i += 1; continue
            if self.i < self.n and self.s[self.i] == '}':
                self.i += 1; return out
            self.error("Expecting ',' delimiter")
    def arr(self):
        self.i += 1; out = []; self.ws()
        if self.i < self.n and self.s[self.i] == ']':
            self.i += 1; return out
        while True:
            out.append(self.value()); self.ws()
            if self.i < self.n and self.s[self.i] == ',':
                self.i += 1; continue
            if self.i < self.n and self.s[self.i] == ']':
                self.i += 1; return out
            self.error("Expecting ',' delimiter")
    def string(self):
        self.i += 1; out = []
        escapes = {'"': '"', '\\': '\\', '/': '/', 'b': '\x08', 'f': '\x0c', 'n': '\n', 'r': '\r', 't': '\t'}
        while self.i < self.n:
            c = self.s[self.i]; self.i += 1
            if c == '"': return ''.join(out)
            if c == '\\':
                if self.i >= self.n: break
                e = self.s[self.i]; self.i += 1
                if e == 'u':
                    code = self.hex4()
                    if 55296 <= code and code <= 56319 and (self.s[self.i:self.i + 2] == '\\u'):
                        self.i += 2; low = self.hex4()
                        if 56320 <= low and low <= 57343: code = 65536 + (code - 55296 << 10) + (low - 56320)
                    if code < 128: out.append(chr(code))
                    else:
                        try: out.append(chr(code))
                        except Exception: out.append('?')
                elif e in escapes: out.append(escapes[e])
                else: self.error('Invalid escape')
            elif ord(c) < 32: self.error('Invalid control character')
            else: out.append(c)
        self.error('Unterminated string')
    def hex4(self):
        text = self.s[self.i:self.i + 4]
        if len(text) != 4: self.error('Invalid unicode escape')
        value = 0
        for c in text:
            value = value * 16
            if '0' <= c and c <= '9': value += ord(c) - 48
            elif 'a' <= c and c <= 'f': value += ord(c) - 87
            elif 'A' <= c and c <= 'F': value += ord(c) - 55
            else: self.error('Invalid unicode escape')
        self.i += 4; return value
    def number(self):
        start = self.i
        if self.i < self.n and self.s[self.i] == '-': self.i += 1
        digits = 0
        while self.i < self.n and self.s[self.i].isdigit():
            self.i += 1; digits += 1
        is_float = False
        if self.i < self.n and self.s[self.i] == '.':
            is_float = True; self.i += 1; frac = 0
            while self.i < self.n and self.s[self.i].isdigit():
                self.i += 1; frac += 1
            if frac == 0: self.error('Expecting digit after decimal point')
        if self.i < self.n and self.s[self.i] in 'eE':
            is_float = True; self.i += 1
            if self.i < self.n and self.s[self.i] in '+-': self.i += 1
            exp = 0
            while self.i < self.n and self.s[self.i].isdigit():
                self.i += 1; exp += 1
            if exp == 0: self.error('Expecting digit in exponent')
        if digits == 0: self.error('Expecting value')
        text = self.s[start:self.i]; return float(text) if is_float else int(text)
def _json_loads(text, **kw):
    if not isinstance(text, str): raise TypeError('the JSON object must be str')
    return _JsonParser(text).parse()
def _json_dump(obj, fp, **kw): fp.write(_json_dumps(obj, **kw))
def _json_load(fp, **kw): return _json_loads(fp.read(), **kw)
class _JSONEncoder(object):
    def __init__(self, **kw): self.kw = kw
    def encode(self, obj): return _json_dumps(obj, **self.kw)
    def iterencode(self, obj): return [_json_dumps(obj, **self.kw)]
class _JSONDecoder(object):
    def __init__(self, **kw): self.kw = kw
    def decode(self, text): return _json_loads(text)
    def raw_decode(self, text, idx=0):
        parser = _JsonParser(text[idx:]); value = parser.value(); return (value, idx + parser.i)

# ---- re: backtracking engine (see header) ----
_RE_I = 2; _RE_M = 8; _RE_S = 16; _RE_X = 64; _RE_A = 256; _RE_U = 32; _RE_L = 4
class _ReParser(object):
    def __init__(self, pattern, flags):
        self.s = pattern; self.i = 0; self.n = len(pattern); self.flags = flags; self.ngroups = 0
        self.groupindex = {}
    def error(self, msg): raise ValueError(msg + ' at position ' + str(self.i))
    def peek(self): return self.s[self.i] if self.i < self.n else ''
    def parse(self):
        node = self.alternation()
        if self.i != self.n: self.error('unbalanced parenthesis')
        return node
    def skip_ws(self):
        if self.flags & _RE_X:
            while self.i < self.n:
                c = self.s[self.i]
                if c in ' \t\n\r\x0c\x0b': self.i += 1
                elif c == '#':
                    while self.i < self.n and self.s[self.i] != '\n': self.i += 1
                else: break
    def alternation(self):
        branches = [self.sequence()]
        while self.peek() == '|':
            self.i += 1; branches.append(self.sequence())
        return branches[0] if len(branches) == 1 else ('alt', branches)
    def sequence(self):
        nodes = []
        while True:
            self.skip_ws()
            if self.i >= self.n or self.s[self.i] in '|)': break
            node = self.atom(); node = self.quantifier(node)
            if node is not None: nodes.append(node)
        if not nodes: return ('empty',)
        return nodes[0] if len(nodes) == 1 else ('seq', nodes)
    def quantifier(self, node):
        if node is None: return None
        while self.i < self.n and self.s[self.i] in '*+?{':
            c = self.s[self.i]
            if c == '{':
                parsed = self.brace_quantifier()
                if parsed is None: break
                lo, hi = parsed
            elif c == '*':
                self.i += 1; lo, hi = (0, -1)
            elif c == '+':
                self.i += 1; lo, hi = (1, -1)
            else:
                self.i += 1; lo, hi = (0, 1)
            greedy = True
            if self.peek() == '?':
                greedy = False; self.i += 1
            elif self.peek() == '+': self.error('possessive quantifiers are not supported')
            if node[0] in ('anchor', 'look'): self.error('nothing to repeat')
            node = ('rep', node, lo, hi, greedy)
        return node
    def brace_quantifier(self):
        end = self.s.find('}', self.i)
        if end < 0: return None
        inner = self.s[self.i + 1:end]; parts = inner.split(',')
        for p in parts:
            if p != '' and (not p.isdigit()): return None
        if len(parts) == 1 and parts[0] != '':
            self.i = end + 1; return (int(parts[0]), int(parts[0]))
        if len(parts) == 2 and (parts[0] != '' or parts[1] != ''):
            self.i = end + 1; lo = int(parts[0]) if parts[0] != '' else 0
            hi = int(parts[1]) if parts[1] != '' else -1
            if hi >= 0 and lo > hi: self.error('min repeat greater than max repeat')
            return (lo, hi)
        return None
    def atom(self):
        c = self.s[self.i]
        if c == '(': return self.group()
        if c == '[': return self.char_class()
        if c == '.':
            self.i += 1; return ('any',)
        if c == '^':
            self.i += 1; return ('anchor', '^')
        if c == '$':
            self.i += 1; return ('anchor', '$')
        if c == '\\': return self.escape(False)
        if c in '*+?': self.error('nothing to repeat')
        self.i += 1; return ('char', c)
    def group(self):
        self.i += 1
        if self.s[self.i:self.i + 2] == '?:':
            self.i += 2; node = self.alternation(); self.expect_close(); return node
        if self.s[self.i:self.i + 2] == '?=':
            self.i += 2; node = self.alternation(); self.expect_close(); return ('look', node, True)
        if self.s[self.i:self.i + 2] == '?!':
            self.i += 2; node = self.alternation(); self.expect_close(); return ('look', node, False)
        if self.s[self.i:self.i + 3] == '?P<':
            end = self.s.find('>', self.i)
            if end < 0: self.error('missing >, unterminated name')
            name = self.s[self.i + 3:end]; self.i = end + 1; self.ngroups += 1; index = self.ngroups
            self.groupindex[name] = index; node = self.alternation(); self.expect_close()
            return ('group', index, node)
        if self.s[self.i:self.i + 3] == '?P=':
            end = self.s.find(')', self.i)
            if end < 0: self.error('missing ), unterminated name')
            name = self.s[self.i + 3:end]; self.i = end + 1
            if name not in self.groupindex: self.error('unknown group name ' + name)
            return ('backref', self.groupindex[name])
        if self.peek() == '?':
            j = self.i + 1; neg = False; new_flags = self.flags
            while j < self.n and self.s[j] in 'imsxauL-':
                ch = self.s[j]
                if ch == '-': neg = True
                else:
                    bit = {'i': _RE_I, 'm': _RE_M, 's': _RE_S, 'x': _RE_X, 'a': _RE_A, 'u': _RE_U, 'L': _RE_L}[ch]
                    new_flags = new_flags & ~bit if neg else new_flags | bit
                j += 1
            if j < self.n and self.s[j] == ')':
                self.flags = new_flags; self.i = j + 1; return None
            if j < self.n and self.s[j] == ':':
                old = self.flags; self.flags = new_flags; self.i = j + 1; node = self.alternation()
                self.expect_close(); self.flags = old; return node
            if self.s[self.i:self.i + 2] == '?#':
                end = self.s.find(')', self.i)
                if end < 0: self.error('missing ), unterminated comment')
                self.i = end + 1; return None
            self.error('unknown extension ?' + self.s[self.i + 1:self.i + 2])
        self.ngroups += 1; index = self.ngroups; node = self.alternation(); self.expect_close()
        return ('group', index, node)
    def expect_close(self):
        if self.peek() != ')': self.error('missing ), unterminated subpattern')
        self.i += 1
    def escape(self, in_class):
        self.i += 1
        if self.i >= self.n: self.error('bad escape at end of pattern')
        c = self.s[self.i]; self.i += 1
        if c in 'dDwWsS': return ('class', False, [('set', c)])
        if not in_class and c in 'bBAZz': return ('anchor', c)
        if in_class and c == 'b': return ('char', '\x08')
        simple = {'n': '\n', 't': '\t', 'r': '\r', 'f': '\x0c', 'v': '\x0b', 'a': '\x07', '0': '\x00'}
        if c in simple: return ('char', simple[c])
        if c == 'x':
            text = self.s[self.i:self.i + 2]
            if len(text) != 2: self.error('incomplete escape')
            self.i += 2
            try: return ('char', chr(int(text, 16)))
            except Exception: self.error('bad escape')
        if c.isdigit() and c != '0':
            if in_class: self.error('bad escape')
            return ('backref', int(c))
        if c.isalnum(): self.error('bad escape \\' + c)
        return ('char', c)
    def char_class(self):
        self.i += 1; neg = False
        if self.peek() == '^':
            neg = True; self.i += 1
        items = []; first = True
        while True:
            if self.i >= self.n: self.error('unterminated character set')
            if self.s[self.i] == ']' and (not first):
                self.i += 1; break
            first = False
            if self.s[self.i] == '\\':
                node = self.escape(True)
                if node[0] == 'class':
                    items.extend(node[2]); continue
                lo = node[1]
            else:
                lo = self.s[self.i]; self.i += 1
            if self.peek() == '-' and self.i + 1 < self.n and (self.s[self.i + 1] != ']'):
                self.i += 1
                if self.s[self.i] == '\\':
                    node = self.escape(True)
                    if node[0] != 'char': self.error('bad character range')
                    hi = node[1]
                else:
                    hi = self.s[self.i]; self.i += 1
                if ord(lo) > ord(hi): self.error('bad character range')
                items.append(('range', lo, hi))
            else: items.append(('char', lo))
        return ('class', neg, items)
def _re_is_word(c): return c.isalnum() or c == '_'
def _re_class_match(items, neg, c, flags):
    matched = False
    for item in items:
        if item[0] == 'char':
            if c == item[1] or (flags & _RE_I and c.lower() == item[1].lower()): matched = True
        elif item[0] == 'range':
            if item[1] <= c and c <= item[2]: matched = True
            elif flags & _RE_I:
                lc = c.lower(); uc = c.upper()
                if item[1] <= lc and lc <= item[2] or (item[1] <= uc and uc <= item[2]): matched = True
        else:
            kind = item[1]
            if kind == 'd': ok = c.isdigit()
            elif kind == 'D': ok = not c.isdigit()
            elif kind == 'w': ok = _re_is_word(c)
            elif kind == 'W': ok = not _re_is_word(c)
            elif kind == 's': ok = c in ' \t\n\r\x0c\x0b'
            else: ok = c not in ' \t\n\r\x0c\x0b'
            if ok: matched = True
    return matched != neg
class _ReEngine(object):
    def __init__(self, node, text, flags, ngroups):
        self.node = node; self.s = text; self.n = len(text); self.flags = flags; self.ngroups = ngroups
        self.steps = 0; self.result = None
    def run_at(self, pos):
        groups = [None] * (self.ngroups + 1)
        def done(end, grps):
            self.result = (end, list(grps)); return True
        self.steps = 0
        if self.match(self.node, pos, groups, done): return self.result
        return None
    def match(self, node, pos, groups, cont):
        self.steps += 1
        if self.steps > 200000: raise RuntimeError('regular expression step limit exceeded')
        kind = node[0]
        if kind == 'empty': return cont(pos, groups)
        if kind == 'char':
            if pos < self.n:
                c = self.s[pos]
                if c == node[1] or (self.flags & _RE_I and c.lower() == node[1].lower()): return cont(pos + 1, groups)
            return False
        if kind == 'any':
            if pos < self.n and (self.flags & _RE_S or self.s[pos] != '\n'): return cont(pos + 1, groups)
            return False
        if kind == 'class':
            if pos < self.n and _re_class_match(node[2], node[1], self.s[pos], self.flags):
                return cont(pos + 1, groups)
            return False
        if kind == 'anchor': return cont(pos, groups) if self.anchor_ok(node[1], pos) else False
        if kind == 'seq': return self.match_seq(node[1], 0, pos, groups, cont)
        if kind == 'alt':
            for branch in node[1]:
                if self.match(branch, pos, groups, cont): return True
            return False
        if kind == 'group':
            index = node[1]
            def after(end, grps):
                new = list(grps); new[index] = (pos, end); return cont(end, new)
            return self.match(node[2], pos, groups, after)
        if kind == 'backref':
            span = groups[node[1]] if node[1] < len(groups) else None
            if span is None: return False
            text = self.s[span[0]:span[1]]
            if self.s[pos:pos + len(text)] == text: return cont(pos + len(text), groups)
            return False
        if kind == 'look':
            found = [False]
            def probe(end, grps):
                found[0] = True; return True
            self.match(node[1], pos, groups, probe)
            if found[0] == node[2]: return cont(pos, groups)
            return False
        if kind == 'rep': return self.match_rep(node, pos, groups, cont)
        return False
    def match_seq(self, nodes, index, pos, groups, cont):
        if index >= len(nodes): return cont(pos, groups)
        return self.match(nodes[index], pos, groups, lambda p, g: self.match_seq(nodes, index + 1, p, g, cont))
    def anchor_ok(self, kind, pos):
        if kind == '^': return pos == 0 or bool(self.flags & _RE_M and pos > 0 and (self.s[pos - 1] == '\n'))
        if kind == '$':
            if pos == self.n: return True
            if self.s[pos] == '\n' and pos == self.n - 1: return True
            return bool(self.flags & _RE_M and self.s[pos] == '\n')
        if kind == 'A': return pos == 0
        if kind == 'Z' or kind == 'z': return pos == self.n
        before = pos > 0 and _re_is_word(self.s[pos - 1]); after = pos < self.n and _re_is_word(self.s[pos])
        if kind == 'b': return before != after
        return before == after
    def single_char_ok(self, node, pos):
        if pos >= self.n: return False
        if node[0] == 'char':
            c = self.s[pos]; return c == node[1] or bool(self.flags & _RE_I and c.lower() == node[1].lower())
        if node[0] == 'any': return bool(self.flags & _RE_S) or self.s[pos] != '\n'
        if node[0] == 'class': return _re_class_match(node[2], node[1], self.s[pos], self.flags)
        return False
    def match_rep(self, node, pos, groups, cont):
        inner, lo, hi, greedy = (node[1], node[2], node[3], node[4])
        if inner[0] in ('char', 'any', 'class'):
            count = 0; p = pos
            while (hi < 0 or count < hi) and self.single_char_ok(inner, p):
                p += 1; count += 1
            if greedy:
                while count >= lo:
                    if cont(pos + count, groups): return True
                    count -= 1
                return False
            count = lo
            while hi < 0 or count <= hi:
                if pos + count > self.n: return False
                ok = True
                for k in range(count):
                    if not self.single_char_ok(inner, pos + k): ok = False
                if ok and cont(pos + count, groups): return True
                if not ok: return False
                count += 1
            return False
        def rec(count, p, grps):
            if greedy:
                if hi < 0 or count < hi:
                    def after(end, g2):
                        if end == p: return cont(end, g2) if count + 1 >= lo else False
                        return rec(count + 1, end, g2)
                    if self.match(inner, p, grps, after): return True
                return cont(p, grps) if count >= lo else False
            if count >= lo and cont(p, grps): return True
            if hi >= 0 and count >= hi: return False
            def after2(end, g2):
                if end == p: return False
                return rec(count + 1, end, g2)
            return self.match(inner, p, grps, after2)
        return rec(0, pos, groups)
class _ReMatch(object):
    def __init__(self, pattern, text, start, end, groups):
        self.re = pattern; self.string = text; self._start = start; self._end = end; self._groups = groups
        self.pos = 0; self.endpos = len(text); self.lastindex = None
        for i in range(1, len(groups)):
            if groups[i] is not None: self.lastindex = i
        self.lastgroup = None
        for name in pattern.groupindex.keys():
            if pattern.groupindex[name] == self.lastindex: self.lastgroup = name
    def _span_of(self, index):
        if isinstance(index, str):
            if index not in self.re.groupindex: raise IndexError('no such group')
            index = self.re.groupindex[index]
        if index == 0: return (self._start, self._end)
        if index < 0 or index >= len(self._groups): raise IndexError('no such group')
        return self._groups[index]
    def group(self, *args):
        if not args: args = (0,)
        values = []
        for index in args:
            span = self._span_of(index); values.append(None if span is None else self.string[span[0]:span[1]])
        return values[0] if len(values) == 1 else tuple(values)
    def groups(self, default=None):
        out = []
        for i in range(1, len(self._groups)):
            span = self._groups[i]; out.append(default if span is None else self.string[span[0]:span[1]])
        return tuple(out)
    def groupdict(self, default=None):
        out = {}
        for name in self.re.groupindex.keys():
            span = self._groups[self.re.groupindex[name]]
            out[name] = default if span is None else self.string[span[0]:span[1]]
        return out
    def start(self, index=0):
        span = self._span_of(index); return -1 if span is None else span[0]
    def end(self, index=0):
        span = self._span_of(index); return -1 if span is None else span[1]
    def span(self, index=0):
        span = self._span_of(index); return (-1, -1) if span is None else span
    def expand(self, template): return _re_expand(template, self)
    def __getitem__(self, index): return self.group(index)
    def __repr__(self): return '<re.Match object; span=' + repr(self.span()) + ', match=' + repr(self.group()) + '>'
def _re_expand(template, match):
    out = []; i = 0
    while i < len(template):
        c = template[i]
        if c != '\\' or i + 1 >= len(template):
            out.append(c); i += 1; continue
        nxt = template[i + 1]
        if nxt == 'g' and i + 2 < len(template) and (template[i + 2] == '<'):
            end = template.find('>', i + 3)
            if end < 0: raise ValueError('missing > in replacement')
            name = template[i + 3:end]; value = match.group(int(name) if name.isdigit() else name)
            out.append(value if value is not None else ''); i = end + 1
        elif nxt.isdigit() and nxt != '0':
            j = i + 1; num = ''
            while j < len(template) and template[j].isdigit() and (len(num) < 2):
                num += template[j]; j += 1
            if int(num) >= len(match._groups):
                num = num[0]; j = i + 2
            value = match.group(int(num)); out.append(value if value is not None else ''); i = j
        elif nxt in 'nrt':
            out.append({'n': '\n', 'r': '\r', 't': '\t'}[nxt]); i += 2
        else:
            out.append(nxt); i += 2
    return ''.join(out)
class _RePattern(object):
    def __init__(self, pattern, flags=0):
        if not isinstance(pattern, str): raise TypeError('pattern must be str')
        parser = _ReParser(pattern, flags); self._node = parser.parse(); self.pattern = pattern; self.flags = flags
        self.groups = parser.ngroups; self.groupindex = parser.groupindex
    def _search(self, text, pos, endpos, anchored, full):
        if endpos is None: endpos = len(text)
        sub = text[:endpos]; engine = _ReEngine(self._node, sub, self.flags, self.groups); start = pos
        while start <= endpos:
            result = engine.run_at(start)
            if result is not None and (not full or result[0] == endpos):
                groups = list(result[1]); groups[0] = (start, result[0])
                return _ReMatch(self, text, start, result[0], groups)
            if anchored: return None
            start += 1
        return None
    def search(self, text, pos=0, endpos=None): return self._search(text, pos, endpos, False, False)
    def match(self, text, pos=0, endpos=None): return self._search(text, pos, endpos, True, False)
    def fullmatch(self, text, pos=0, endpos=None): return self._search(text, pos, endpos, True, True)
    def finditer(self, text, pos=0, endpos=None):
        out = []
        if endpos is None: endpos = len(text)
        i = pos
        while i <= endpos:
            m = self.search(text, i, endpos)
            if m is None: break
            out.append(m); i = m.end() + 1 if m.end() == m.start() else m.end()
        return out
    def findall(self, text, pos=0, endpos=None):
        out = []
        for m in self.finditer(text, pos, endpos):
            if self.groups == 0: out.append(m.group())
            elif self.groups == 1:
                value = m.group(1); out.append(value if value is not None else '')
            else: out.append(tuple([v if v is not None else '' for v in m.groups()]))
        return out
    def subn(self, repl, text, count=0):
        out = []; last = 0; done = 0; i = 0
        while i <= len(text):
            if count and done >= count: break
            m = self.search(text, i)
            if m is None: break
            out.append(text[last:m.start()]); out.append(repl(m) if callable(repl) else _re_expand(repl, m))
            last = m.end(); done += 1; i = m.end() + 1 if m.end() == m.start() else m.end()
            if m.end() == m.start() and last < len(text):
                out.append(text[last]); last += 1
        out.append(text[last:]); return (''.join(out), done)
    def sub(self, repl, text, count=0): return self.subn(repl, text, count)[0]
    def split(self, text, maxsplit=0):
        out = []; last = 0; done = 0; i = 0
        while i <= len(text):
            if maxsplit and done >= maxsplit: break
            m = self.search(text, i)
            if m is None: break
            out.append(text[last:m.start()])
            for v in m.groups(): out.append(v)
            last = m.end(); done += 1; i = m.end() + 1 if m.end() == m.start() else m.end()
        out.append(text[last:]); return out
    def __repr__(self): return 're.compile(' + repr(self.pattern) + ')'
_re_cache = {}
def _re_compile(pattern, flags=0):
    if isinstance(pattern, _RePattern):
        if flags: raise ValueError('cannot process flags argument with a compiled pattern')
        return pattern
    key = (pattern, flags)
    if key in _re_cache: return _re_cache[key]
    compiled = _RePattern(pattern, flags)
    if len(_re_cache) > 512: _re_cache.clear()
    _re_cache[key] = compiled; return compiled
def _re_escape(pattern):
    special = '()[]{}?*+-|^$\\.&~# \t\n\r\x0b\x0c'; return ''.join(['\\' + c if c in special else c for c in pattern])

# ---- datetime (naive; UTC-based timestamps) ----
_MONTH_DAYS = [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
_MONTH_NAMES = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October',
    'November', 'December']
_DAY_NAMES = ['Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday']
def _is_leap(year): return year % 4 == 0 and (year % 100 != 0 or year % 400 == 0)
def _days_in_month(year, month):
    if month == 2 and _is_leap(year): return 29
    return _MONTH_DAYS[month - 1]
def _days_from_civil(y, m, d):
    y = y - (1 if m <= 2 else 0); era = (y if y >= 0 else y - 399) // 400; yoe = y - era * 400; mp = (m + 9) % 12
    doy = (153 * mp + 2) // 5 + d - 1; doe = yoe * 365 + yoe // 4 - yoe // 100 + doy
    return era * 146097 + doe - 719468
def _civil_from_days(z):
    z += 719468; era = (z if z >= 0 else z - 146096) // 146097; doe = z - era * 146097
    yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365; y = yoe + era * 400
    doy = doe - (365 * yoe + yoe // 4 - yoe // 100); mp = (5 * doy + 2) // 153; d = doy - (153 * mp + 2) // 5 + 1
    m = mp + 3 if mp < 10 else mp - 9; return (y + (1 if m <= 2 else 0), m, d)
class timedelta(object):
    def __init__(self, days=0, seconds=0, microseconds=0, milliseconds=0, minutes=0, hours=0, weeks=0):
        total_us = ((((weeks * 7 + days) * 24 + hours) * 60 + minutes) * 60 + seconds) * 1000000 \
            + milliseconds * 1000 + microseconds
        if isinstance(total_us, float): total_us = int(total_us + (0.5 if total_us >= 0 else -0.5))
        self.days, rem = divmod(total_us, 86400000000); self.seconds, self.microseconds = divmod(rem, 1000000)
    def _total_us(self): return (self.days * 86400 + self.seconds) * 1000000 + self.microseconds
    def total_seconds(self): return self.days * 86400.0 + self.seconds + self.microseconds / 1000000.0
    def __repr__(self):
        parts = []
        if self.days: parts.append('days=' + str(self.days))
        if self.seconds: parts.append('seconds=' + str(self.seconds))
        if self.microseconds: parts.append('microseconds=' + str(self.microseconds))
        return 'datetime.timedelta(' + (', '.join(parts) or '0') + ')'
    def __str__(self):
        text = ''
        if self.days: text += str(self.days) + (' day, ' if abs(self.days) == 1 else ' days, ')
        secs = self.seconds; text += str(secs // 3600) + ':' + _pad(secs // 60 % 60, 2) + ':' + _pad(secs % 60, 2)
        if self.microseconds: text += '.' + _pad(self.microseconds, 6)
        return text
    def __add__(self, other):
        if isinstance(other, timedelta): return timedelta(microseconds=self._total_us() + other._total_us())
        return NotImplemented
    __radd__ = __add__
    def __sub__(self, other):
        if isinstance(other, timedelta): return timedelta(microseconds=self._total_us() - other._total_us())
        return NotImplemented
    def __neg__(self): return timedelta(microseconds=-self._total_us())
    def __pos__(self): return timedelta(microseconds=self._total_us())
    def __abs__(self): return timedelta(microseconds=abs(self._total_us()))
    def __mul__(self, other):
        if _is_num(other): return timedelta(microseconds=self._total_us() * other)
        return NotImplemented
    __rmul__ = __mul__
    def __truediv__(self, other):
        if isinstance(other, timedelta): return self._total_us() / other._total_us()
        if _is_num(other): return timedelta(microseconds=self._total_us() / other)
        return NotImplemented
    def __floordiv__(self, other):
        if isinstance(other, timedelta): return self._total_us() // other._total_us()
        if _is_num(other): return timedelta(microseconds=self._total_us() // other)
        return NotImplemented
    def __mod__(self, other):
        if isinstance(other, timedelta): return timedelta(microseconds=self._total_us() % other._total_us())
        return NotImplemented
    def __eq__(self, other): return isinstance(other, timedelta) and self._total_us() == other._total_us()
    def __ne__(self, other): return not self.__eq__(other)
    def __lt__(self, other): return self._total_us() < other._total_us()
    def __le__(self, other): return self._total_us() <= other._total_us()
    def __gt__(self, other): return self._total_us() > other._total_us()
    def __ge__(self, other): return self._total_us() >= other._total_us()
    def __bool__(self): return self._total_us() != 0
    def __hash__(self): return hash(self._total_us())
class tzinfo(object):
    def utcoffset(self, dt): return None
    def dst(self, dt): return None
    def tzname(self, dt): return None
class timezone(tzinfo):
    utc = None
    def __init__(self, offset, name=None):
        if not isinstance(offset, timedelta): raise TypeError('offset must be a timedelta')
        if offset <= timedelta(hours=-24) or offset >= timedelta(hours=24):
            raise ValueError('offset must be between -24 and +24 hours')
        self._offset = offset; self._name = name
    def utcoffset(self, dt): return self._offset
    def dst(self, dt): return timedelta(0)
    def tzname(self, dt):
        if self._name is not None: return self._name
        secs = int(self._offset.total_seconds())
        if secs == 0: return 'UTC'
        sign = '+' if secs >= 0 else '-'; secs = abs(secs)
        return 'UTC' + sign + _pad(secs // 3600, 2) + ':' + _pad(secs // 60 % 60, 2)
    def __repr__(self):
        if self._offset == timedelta(0): return 'datetime.timezone.utc'
        return 'datetime.timezone(' + repr(self._offset) + ')'
    def __eq__(self, other): return isinstance(other, timezone) and self._offset == other._offset
    def __ne__(self, other): return not self.__eq__(other)
    def __hash__(self): return hash(self._offset)
timezone.utc = timezone(timedelta(0))
def _strftime(fmt, y, mo, d, h, mi, s, us, weekday, yearday):
    out = []; i = 0
    while i < len(fmt):
        c = fmt[i]
        if c != '%' or i + 1 >= len(fmt):
            out.append(c); i += 1; continue
        code = fmt[i + 1]; i += 2
        if code == 'Y': out.append(_pad(y, 4))
        elif code == 'y': out.append(_pad(y % 100, 2))
        elif code == 'm': out.append(_pad(mo, 2))
        elif code == 'd': out.append(_pad(d, 2))
        elif code == 'H': out.append(_pad(h, 2))
        elif code == 'M': out.append(_pad(mi, 2))
        elif code == 'S': out.append(_pad(s, 2))
        elif code == 'f': out.append(_pad(us, 6))
        elif code == 'j': out.append(_pad(yearday, 3))
        elif code == 'I': out.append(_pad(h % 12 if h % 12 else 12, 2))
        elif code == 'p': out.append('AM' if h < 12 else 'PM')
        elif code == 'A': out.append(_DAY_NAMES[weekday])
        elif code == 'a': out.append(_DAY_NAMES[weekday][:3])
        elif code == 'B': out.append(_MONTH_NAMES[mo - 1])
        elif code == 'b' or code == 'h': out.append(_MONTH_NAMES[mo - 1][:3])
        elif code == 'e': out.append(str(d).rjust(2))
        elif code == '%': out.append('%')
        elif code == 'z' or code == 'Z': out.append('')
        else: raise ValueError('unsupported strftime directive %' + code)
    return ''.join(out)
def _strptime(text, fmt):
    fields = {'year': 1900, 'month': 1, 'day': 1, 'hour': 0, 'minute': 0, 'second': 0, 'micro': 0, 'ampm': None,
        'yearday': None}
    i = 0; j = 0
    def read_int(max_digits):
        nonlocal_i = [j]; start = j
        while nonlocal_i[0] < len(text) and text[nonlocal_i[0]].isdigit() and (nonlocal_i[0] - start < max_digits):
            nonlocal_i[0] += 1
        if nonlocal_i[0] == start: raise ValueError('time data does not match format')
        return (int(text[start:nonlocal_i[0]]), nonlocal_i[0])
    while i < len(fmt):
        if fmt[i] != '%':
            if fmt[i].isspace():
                while j < len(text) and text[j].isspace(): j += 1
            else:
                if j >= len(text) or text[j] != fmt[i]: raise ValueError('time data does not match format')
                j += 1
            i += 1; continue
        code = fmt[i + 1] if i + 1 < len(fmt) else ''; i += 2
        if code == '%':
            if j >= len(text) or text[j] != '%': raise ValueError('time data does not match format')
            j += 1
        elif code in 'YymdHMSIj':
            value, j = read_int(4 if code == 'Y' else 3 if code == 'j' else 2)
            if code == 'Y': fields['year'] = value
            elif code == 'y': fields['year'] = 1900 + value if value >= 69 else 2000 + value
            elif code == 'm': fields['month'] = value
            elif code == 'd': fields['day'] = value
            elif code == 'H' or code == 'I': fields['hour'] = value
            elif code == 'M': fields['minute'] = value
            elif code == 'S': fields['second'] = value
            else: fields['yearday'] = value
        elif code == 'f':
            start = j
            while j < len(text) and text[j].isdigit() and (j - start < 6): j += 1
            digits = text[start:j]
            if not digits: raise ValueError('time data does not match format')
            fields['micro'] = int(digits + '0' * (6 - len(digits)))
        elif code == 'p':
            part = text[j:j + 2].upper()
            if part not in ('AM', 'PM'): raise ValueError('time data does not match format')
            fields['ampm'] = part; j += 2
        elif code in 'AaBb':
            names = _DAY_NAMES if code in 'Aa' else _MONTH_NAMES; matched = False
            for idx in range(len(names)):
                for form in (names[idx], names[idx][:3]):
                    if text[j:j + len(form)].lower() == form.lower():
                        if code in 'Bb': fields['month'] = idx + 1
                        j += len(form); matched = True; break
                if matched: break
            if not matched: raise ValueError('time data does not match format')
        else: raise ValueError('unsupported strptime directive %' + code)
    if j != len(text): raise ValueError('unconverted data remains: ' + text[j:])
    if fields['ampm'] == 'PM' and fields['hour'] < 12: fields['hour'] += 12
    if fields['ampm'] == 'AM' and fields['hour'] == 12: fields['hour'] = 0
    if fields['yearday'] is not None:
        base = date(fields['year'], 1, 1) + timedelta(days=fields['yearday'] - 1); fields['month'] = base.month
        fields['day'] = base.day
    return fields
class date(object):
    min = None; max = None; resolution = None
    def __init__(self, year, month, day):
        if not (1 <= year and year <= 9999): raise ValueError('year must be in 1..9999')
        if not (1 <= month and month <= 12): raise ValueError('month must be in 1..12')
        if not (1 <= day and day <= _days_in_month(year, month)): raise ValueError('day is out of range for month')
        self.year = year; self.month = month; self.day = day
    @classmethod
    def today(cls):
        t = _time.localtime(); return cls(t[0], t[1], t[2])
    @classmethod
    def fromtimestamp(cls, ts):
        days = int(ts // 86400); y, m, d = _civil_from_days(days); return cls(y, m, d)
    @classmethod
    def fromordinal(cls, n):
        if n < 1: raise ValueError('ordinal must be >= 1')
        y, m, d = _civil_from_days(n - 719163); return cls(y, m, d)
    @classmethod
    def fromisoformat(cls, text):
        parts = text.strip().split('-')
        if len(parts) != 3: raise ValueError('Invalid isoformat string: ' + repr(text))
        return cls(int(parts[0]), int(parts[1]), int(parts[2]))
    def toordinal(self): return _days_from_civil(self.year, self.month, self.day) + 719163
    def weekday(self): return (self.toordinal() - 1) % 7
    def isoweekday(self): return self.weekday() + 1
    def isocalendar(self):
        thursday = self + timedelta(days=3 - self.weekday()); iso_year = thursday.year; jan1 = date(iso_year, 1, 1)
        week = (thursday.toordinal() - jan1.toordinal()) // 7 + 1; return (iso_year, week, self.isoweekday())
    def isoformat(self): return _pad(self.year, 4) + '-' + _pad(self.month, 2) + '-' + _pad(self.day, 2)
    def strftime(self, fmt):
        yearday = self.toordinal() - date(self.year, 1, 1).toordinal() + 1
        return _strftime(fmt, self.year, self.month, self.day, 0, 0, 0, 0, self.weekday(), yearday)
    def timetuple(self):
        yearday = self.toordinal() - date(self.year, 1, 1).toordinal() + 1
        return (self.year, self.month, self.day, 0, 0, 0, self.weekday(), yearday, -1)
    def ctime(self): return self.strftime('%a %b %e %H:%M:%S %Y')
    def replace(self, year=None, month=None, day=None):
        return date(self.year if year is None else year, self.month if month is None else month,
            self.day if day is None else day)
    def __add__(self, other):
        if isinstance(other, timedelta): return date.fromordinal(self.toordinal() + other.days)
        return NotImplemented
    __radd__ = __add__
    def __sub__(self, other):
        if isinstance(other, timedelta): return date.fromordinal(self.toordinal() - other.days)
        if isinstance(other, date): return timedelta(days=self.toordinal() - other.toordinal())
        return NotImplemented
    def _cmp_key(self): return self.toordinal()
    def __eq__(self, other):
        return isinstance(other, date) and self._cmp_key() == other._cmp_key() and (not isinstance(other, datetime))
    def __ne__(self, other): return not self.__eq__(other)
    def __lt__(self, other): return self._cmp_key() < other._cmp_key()
    def __le__(self, other): return self._cmp_key() <= other._cmp_key()
    def __gt__(self, other): return self._cmp_key() > other._cmp_key()
    def __ge__(self, other): return self._cmp_key() >= other._cmp_key()
    def __hash__(self): return hash(self.toordinal())
    def __repr__(self): return 'datetime.date(' + str(self.year) + ', ' + str(self.month) + ', ' + str(self.day) + ')'
    def __str__(self): return self.isoformat()
date.min = date(1, 1, 1); date.max = date(9999, 12, 31); date.resolution = timedelta(days=1)
class time(object):
    min = None; max = None; resolution = None
    def __init__(self, hour=0, minute=0, second=0, microsecond=0, tzinfo=None, fold=0):
        if not (0 <= hour and hour <= 23): raise ValueError('hour must be in 0..23')
        if not (0 <= minute and minute <= 59): raise ValueError('minute must be in 0..59')
        if not (0 <= second and second <= 59): raise ValueError('second must be in 0..59')
        if not (0 <= microsecond and microsecond <= 999999): raise ValueError('microsecond must be in 0..999999')
        self.hour = hour; self.minute = minute; self.second = second; self.microsecond = microsecond
        self.tzinfo = tzinfo; self.fold = fold
    @classmethod
    def fromisoformat(cls, text):
        parsed = _parse_iso_time(text.strip()); return cls(*parsed)
    def isoformat(self, timespec='auto'):
        base = _pad(self.hour, 2) + ':' + _pad(self.minute, 2) + ':' + _pad(self.second, 2)
        if self.microsecond or timespec == 'microseconds': base += '.' + _pad(self.microsecond, 6)
        elif timespec == 'milliseconds': base += '.' + _pad(self.microsecond // 1000, 3)
        elif timespec == 'minutes': base = base[:5]
        elif timespec == 'hours': base = base[:2]
        return base + _tz_suffix(self.tzinfo, None)
    def strftime(self, fmt):
        return _strftime(fmt, 1900, 1, 1, self.hour, self.minute, self.second, self.microsecond, 0, 1)
    def replace(self, hour=None, minute=None, second=None, microsecond=None, tzinfo=None):
        return time(self.hour if hour is None else hour, self.minute if minute is None else minute,
            self.second if second is None else second, self.microsecond if microsecond is None else microsecond, \
            self.tzinfo if tzinfo is None else tzinfo)
    def utcoffset(self): return self.tzinfo.utcoffset(None) if self.tzinfo else None
    def tzname(self): return self.tzinfo.tzname(None) if self.tzinfo else None
    def _key(self): return (self.hour, self.minute, self.second, self.microsecond)
    def __eq__(self, other): return isinstance(other, time) and self._key() == other._key()
    def __ne__(self, other): return not self.__eq__(other)
    def __lt__(self, other): return self._key() < other._key()
    def __le__(self, other): return self._key() <= other._key()
    def __gt__(self, other): return self._key() > other._key()
    def __ge__(self, other): return self._key() >= other._key()
    def __hash__(self): return hash(self._key())
    def __repr__(self):
        parts = [str(self.hour), str(self.minute)]
        if self.second or self.microsecond: parts.append(str(self.second))
        if self.microsecond: parts.append(str(self.microsecond))
        return 'datetime.time(' + ', '.join(parts) + ')'
    def __str__(self): return self.isoformat()
time.min = time(0, 0, 0); time.max = time(23, 59, 59, 999999); time.resolution = timedelta(microseconds=1)
def _tz_suffix(tz, dt):
    if tz is None: return ''
    offset = tz.utcoffset(dt)
    if offset is None: return ''
    secs = int(offset.total_seconds()); sign = '+' if secs >= 0 else '-'; secs = abs(secs)
    return sign + _pad(secs // 3600, 2) + ':' + _pad(secs // 60 % 60, 2)
def _parse_iso_time(text):
    tz = None
    if text.endswith('Z') or text.endswith('z'):
        tz = timezone.utc; text = text[:-1]
    else:
        for sign in ('+', '-'):
            idx = text.rfind(sign)
            if idx > 0:
                off = text[idx + 1:].replace(':', '')
                if off.isdigit() and len(off) in (2, 4, 6):
                    hours = int(off[:2]); mins = int(off[2:4]) if len(off) >= 4 else 0
                    delta = timedelta(hours=hours, minutes=mins); tz = timezone(delta if sign == '+' else -delta)
                    text = text[:idx]
                break
    micro = 0
    if '.' in text:
        text, frac = text.split('.', 1)
        if not frac.isdigit(): raise ValueError('Invalid isoformat string')
        micro = int((frac + '000000')[:6])
    parts = text.split(':')
    if len(parts) < 2 or len(parts) > 3: raise ValueError('Invalid isoformat string')
    hour = int(parts[0]); minute = int(parts[1]); second = int(parts[2]) if len(parts) == 3 else 0
    return (hour, minute, second, micro, tz)
class datetime(date):
    min = None; max = None; resolution = None
    def __init__(self, year, month, day, hour=0, minute=0, second=0, microsecond=0, tzinfo=None, fold=0):
        date.__init__(self, year, month, day)
        if not (0 <= hour and hour <= 23): raise ValueError('hour must be in 0..23')
        if not (0 <= minute and minute <= 59): raise ValueError('minute must be in 0..59')
        if not (0 <= second and second <= 59): raise ValueError('second must be in 0..59')
        if not (0 <= microsecond and microsecond <= 999999): raise ValueError('microsecond must be in 0..999999')
        self.hour = hour; self.minute = minute; self.second = second; self.microsecond = microsecond
        self.tzinfo = tzinfo; self.fold = fold
    @classmethod
    def today(cls):
        t = _time.localtime(); return cls(t[0], t[1], t[2], t[3], t[4], t[5])
    @classmethod
    def now(cls, tz=None):
        if tz is not None: return cls.utcnow().replace(tzinfo=timezone.utc).astimezone(tz)
        return cls.today()
    @classmethod
    def utcnow(cls):
        t = _time.gmtime(); return cls(t[0], t[1], t[2], t[3], t[4], t[5])
    @classmethod
    def fromtimestamp(cls, ts, tz=None):
        result = cls.utcfromtimestamp(ts)
        if tz is not None: result = result.replace(tzinfo=timezone.utc).astimezone(tz)
        return result
    @classmethod
    def utcfromtimestamp(cls, ts):
        days = int(ts // 86400); rem = ts - days * 86400; y, m, d = _civil_from_days(days); hour = int(rem // 3600)
        rem -= hour * 3600; minute = int(rem // 60); rem -= minute * 60; second = int(rem)
        micro = int(round((rem - second) * 1000000))
        if micro >= 1000000:
            micro -= 1000000; second += 1
        return cls(y, m, d, hour, minute, second, micro)
    @classmethod
    def fromisoformat(cls, text):
        text = text.strip(); sep = -1
        for i in range(len(text)):
            if text[i] in 'T ':
                sep = i; break
        if sep < 0:
            d = date.fromisoformat(text); return cls(d.year, d.month, d.day)
        d = date.fromisoformat(text[:sep]); parsed = _parse_iso_time(text[sep + 1:])
        return cls(d.year, d.month, d.day, parsed[0], parsed[1], parsed[2], parsed[3], parsed[4])
    @classmethod
    def strptime(cls, text, fmt):
        f = _strptime(text, fmt)
        return cls(f['year'], f['month'], f['day'], f['hour'], f['minute'], f['second'], f['micro'])
    @classmethod
    def combine(cls, d, t, tzinfo=None):
        return cls(d.year, d.month, d.day, t.hour, t.minute, t.second, t.microsecond,
            tzinfo if tzinfo is not None else t.tzinfo)
    def date(self): return date(self.year, self.month, self.day)
    def time(self): return time(self.hour, self.minute, self.second, self.microsecond)
    def timetz(self): return time(self.hour, self.minute, self.second, self.microsecond, self.tzinfo)
    def timestamp(self):
        days = _days_from_civil(self.year, self.month, self.day)
        secs = days * 86400 + self.hour * 3600 + self.minute * 60 + self.second; offset = self.utcoffset()
        if offset is not None: secs -= int(offset.total_seconds())
        return secs + self.microsecond / 1000000.0
    def isoformat(self, sep='T', timespec='auto'):
        base = date.isoformat(self) + sep + _pad(self.hour, 2) + ':' + _pad(self.minute, 2) + ':' + _pad(self.second,
            2)
        if self.microsecond or timespec == 'microseconds': base += '.' + _pad(self.microsecond, 6)
        elif timespec == 'milliseconds': base += '.' + _pad(self.microsecond // 1000, 3)
        return base + _tz_suffix(self.tzinfo, self)
    def strftime(self, fmt):
        yearday = self.toordinal() - date(self.year, 1, 1).toordinal() + 1
        return _strftime(fmt, self.year, self.month, self.day, self.hour, self.minute, self.second, self.microsecond,
            self.weekday(), yearday)
    def timetuple(self):
        yearday = self.toordinal() - date(self.year, 1, 1).toordinal() + 1
        return (self.year, self.month, self.day, self.hour, self.minute, self.second, self.weekday(), yearday, -1)
    def ctime(self): return self.strftime('%a %b %e %H:%M:%S %Y')
    def replace(self, year=None, month=None, day=None, hour=None, minute=None, second=None, microsecond=None,
        tzinfo=None):
        return datetime(self.year if year is None else year, self.month if month is None else month,
            self.day if day is None else day, self.hour if hour is None else hour, self.minute if minute is None else \
            minute, self.second if second is None else second, self.microsecond if microsecond is None else \
            microsecond, self.tzinfo if tzinfo is None else tzinfo)
    def utcoffset(self): return self.tzinfo.utcoffset(self) if self.tzinfo else None
    def dst(self): return self.tzinfo.dst(self) if self.tzinfo else None
    def tzname(self): return self.tzinfo.tzname(self) if self.tzinfo else None
    def astimezone(self, tz=None):
        if tz is None: tz = timezone.utc
        offset = self.utcoffset(); base = self.replace(tzinfo=None)
        if offset is not None: base = base - offset
        target = tz.utcoffset(base)
        if target is not None: base = base + target
        return base.replace(tzinfo=tz)
    def _total_us(self):
        days = _days_from_civil(self.year, self.month, self.day)
        secs = days * 86400 + self.hour * 3600 + self.minute * 60 + self.second; offset = self.utcoffset()
        if offset is not None: secs -= int(offset.total_seconds())
        return secs * 1000000 + self.microsecond
    def __add__(self, other):
        if isinstance(other, timedelta):
            total = self._total_us() + (other.days * 86400 + other.seconds) * 1000000 + other.microseconds
            offset = self.utcoffset()
            if offset is not None: total += int(offset.total_seconds()) * 1000000
            days, rem = divmod(total, 86400000000); y, m, d = _civil_from_days(days)
            secs, micro = divmod(rem, 1000000)
            return datetime(y, m, d, secs // 3600, secs // 60 % 60, secs % 60, micro, self.tzinfo)
        return NotImplemented
    __radd__ = __add__
    def __sub__(self, other):
        if isinstance(other, timedelta): return self + -other
        if isinstance(other, datetime): return timedelta(microseconds=self._total_us() - other._total_us())
        return NotImplemented
    def _cmp_key(self): return self._total_us()
    def __eq__(self, other): return isinstance(other, datetime) and self._total_us() == other._total_us()
    def __hash__(self): return hash(self._total_us())
    def __repr__(self):
        parts = [str(self.year), str(self.month), str(self.day), str(self.hour), str(self.minute)]
        if self.second or self.microsecond: parts.append(str(self.second))
        if self.microsecond: parts.append(str(self.microsecond))
        return 'datetime.datetime(' + ', '.join(parts) + ')'
    def __str__(self): return self.isoformat(sep=' ')
datetime.min = datetime(1, 1, 1); datetime.max = datetime(9999, 12, 31, 23, 59, 59, 999999)
datetime.resolution = timedelta(microseconds=1)
def _date_strptime(text, fmt):
    f = _strptime(text, fmt); return date(f['year'], f['month'], f['day'])

# ---- pathlib ----
def _norm_path(p):
    p = p.replace('\\', '/'); absolute = p.startswith('/'); parts = []
    for part in p.split('/'):
        if part in ('', '.'): continue
        if part == '..':
            if parts and parts[-1] != '..': parts.pop()
            elif not absolute: parts.append(part)
        else: parts.append(part)
    out = ('/' if absolute else '') + '/'.join(parts); return out if out else '/' if absolute else '.'
def _fnmatch(name, pattern):
    ni = 0; pi = 0; star_p = -1; star_n = 0
    while ni < len(name):
        if pi < len(pattern) and pattern[pi] == '*':
            star_p = pi; star_n = ni; pi += 1; continue
        if pi < len(pattern) and _fnmatch_one(name[ni], pattern, pi):
            ni += 1; pi = _fnmatch_advance(pattern, pi); continue
        if star_p >= 0:
            pi = star_p + 1; star_n += 1; ni = star_n; continue
        return False
    while pi < len(pattern) and pattern[pi] == '*': pi += 1
    return pi == len(pattern)
def _fnmatch_advance(pattern, pi):
    if pattern[pi] == '[':
        end = pattern.find(']', pi + 1)
        if end > pi: return end + 1
    return pi + 1
def _fnmatch_one(c, pattern, pi):
    p = pattern[pi]
    if p == '?': return True
    if p == '[':
        end = pattern.find(']', pi + 1)
        if end < 0: return c == '['
        inner = pattern[pi + 1:end]; neg = inner.startswith('!') or inner.startswith('^')
        if neg: inner = inner[1:]
        matched = False; i = 0
        while i < len(inner):
            if i + 2 < len(inner) and inner[i + 1] == '-':
                if inner[i] <= c and c <= inner[i + 2]: matched = True
                i += 3
            else:
                if inner[i] == c: matched = True
                i += 1
        return matched != neg
    return c == p
class Path(object):
    def __init__(self, *parts):
        text = ''
        for part in parts:
            part = str(part)
            if part.startswith('/') or part.startswith('\\'): text = part
            elif text == '' or text.endswith('/'): text = text + part
            else: text = text + '/' + part
        self._path = _norm_path(text) if text else '.'
    @classmethod
    def cwd(cls): return cls(_os.getcwd())
    @classmethod
    def home(cls):
        try: home = _os.environ.get('HOME')
        except Exception: home = None
        if not home: raise RuntimeError('home directory is not available')
        return cls(home)
    def __str__(self): return self._path
    def __repr__(self): return 'PosixPath(' + repr(self._path) + ')'
    def __eq__(self, other): return isinstance(other, Path) and self._path == other._path
    def __ne__(self, other): return not self.__eq__(other)
    def __lt__(self, other): return self._path < str(other)
    def __le__(self, other): return self._path <= str(other)
    def __gt__(self, other): return self._path > str(other)
    def __ge__(self, other): return self._path >= str(other)
    def __hash__(self): return hash(self._path)
    def __truediv__(self, other): return Path(self._path, str(other))
    def __rtruediv__(self, other): return Path(str(other), self._path)
    def joinpath(self, *parts):
        result = self
        for part in parts: result = result / part
        return result
    @property
    def name(self):
        if self._path == '/': return ''
        return self._path.split('/')[-1]
    @property
    def suffix(self):
        name = self.name; idx = name.rfind('.'); return name[idx:] if idx > 0 else ''
    @property
    def suffixes(self):
        name = self.name; parts = name.split('.')
        if name.startswith('.'): parts = parts[1:]
        return ['.' + p for p in parts[1:]] if len(parts) > 1 else []
    @property
    def stem(self):
        name = self.name; suffix = self.suffix; return name[:len(name) - len(suffix)] if suffix else name
    @property
    def parent(self):
        if self._path == '/': return Path('/')
        idx = self._path.rfind('/')
        if idx < 0: return Path('.')
        if idx == 0: return Path('/')
        return Path(self._path[:idx])
    @property
    def parents(self):
        out = []; current = self.parent
        while True:
            out.append(current)
            if str(current) in ('/', '.'): return out
            current = current.parent
    @property
    def parts(self):
        if self._path == '/': return ('/',)
        pieces = [p for p in self._path.split('/') if p]
        if self._path.startswith('/'): return tuple(['/'] + pieces)
        return tuple(pieces) if pieces else ('.',)
    @property
    def anchor(self): return '/' if self._path.startswith('/') else ''
    @property
    def drive(self): return ''
    @property
    def root(self): return self.anchor
    def is_absolute(self): return self._path.startswith('/')
    def as_posix(self): return self._path
    def with_name(self, name):
        if '/' in name or '\\' in name: raise ValueError('Invalid name ' + repr(name))
        return self.parent / name
    def with_stem(self, stem): return self.with_name(stem + self.suffix)
    def with_suffix(self, suffix):
        if suffix and (not suffix.startswith('.')): raise ValueError('Invalid suffix ' + repr(suffix))
        return self.with_name(self.stem + suffix)
    def relative_to(self, other):
        base = _norm_path(str(other))
        if self._path == base: return Path('.')
        prefix = base + '/' if base != '/' else '/'
        if self._path.startswith(prefix): return Path(self._path[len(prefix):])
        raise ValueError(str(self) + ' is not in the subpath of ' + base)
    def is_relative_to(self, other):
        try:
            self.relative_to(other); return True
        except ValueError: return False
    def absolute(self):
        if self.is_absolute(): return Path(self._path)
        return Path(_os.getcwd(), self._path)
    def resolve(self, strict=False):
        result = self.absolute()
        if strict and (not result.exists()): raise FileNotFoundError(str(result))
        return result
    def exists(self): return _os.path.exists(self._path)
    def is_file(self): return _os.path.isfile(self._path)
    def is_dir(self): return _os.path.isdir(self._path)
    def is_symlink(self):
        try: return _os.path.islink(self._path)
        except Exception: return False
    def read_text(self, encoding=None, errors=None):
        f = open(self._path, 'r')
        try: return f.read()
        finally: f.close()
    def write_text(self, data, encoding=None, errors=None):
        f = open(self._path, 'w')
        try: return f.write(data)
        finally: f.close()
    def read_bytes(self): return self.read_text()
    def write_bytes(self, data):
        return self.write_text(data if isinstance(data, str) else _byte_str(_byte_list(data)))
    def open(self, mode='r', **kw): return open(self._path, mode)
    def mkdir(self, mode=511, parents=False, exist_ok=False):
        if parents:
            parent = self.parent
            if str(parent) not in ('.', '/') and (not parent.exists()): parent.mkdir(parents=True, exist_ok=True)
        if exist_ok and self.is_dir(): return
        _os.mkdir(self._path)
    def unlink(self, missing_ok=False):
        try: _os.remove(self._path)
        except Exception:
            if not missing_ok: raise
    def rmdir(self):
        try: _os.rmdir(self._path)
        except Exception: raise OSError('rmdir is not available for ' + self._path)
    def rename(self, target):
        _os.rename(self._path, str(target)); return Path(str(target))
    def replace(self, target): return self.rename(target)
    def iterdir(self):
        names = _os.listdir(self._path); return [self / name for name in names]
    def glob(self, pattern):
        if '**' in pattern: raise NotImplementedError('recursive glob ** is not supported')
        if '/' in pattern:
            head, rest = pattern.split('/', 1); out = []
            for child in self.glob(head):
                if child.is_dir(): out.extend(child.glob(rest))
            return out
        return [p for p in self.iterdir() if _fnmatch(p.name, pattern)]
    def rglob(self, pattern): raise NotImplementedError('recursive glob is not supported')
    def match(self, pattern): return _fnmatch(self.name, pattern) or _fnmatch(self._path, pattern)
    def stat(self): raise NotImplementedError('Path.stat is not supported')
    def touch(self, exist_ok=True):
        if self.exists(): return
        f = open(self._path, 'w'); f.close()

# ---- csv ----
_CSV_QUOTE_MINIMAL = 0; _CSV_QUOTE_ALL = 1; _CSV_QUOTE_NONNUMERIC = 2; _CSV_QUOTE_NONE = 3; _CsvError = Exception
def _csv_parse(text, delimiter, quotechar, doublequote, skipinitialspace):
    rows = []; row = []; field = []; i = 0; n = len(text); in_quotes = False; field_started = False
    while i < n:
        c = text[i]
        if in_quotes:
            if c == quotechar:
                if doublequote and i + 1 < n and (text[i + 1] == quotechar):
                    field.append(quotechar); i += 2
                else:
                    in_quotes = False; i += 1
            else:
                field.append(c); i += 1
            continue
        if c == quotechar and (not field):
            in_quotes = True; field_started = True; i += 1
        elif c == delimiter:
            row.append(''.join(field)); field = []; field_started = False; i += 1
            if skipinitialspace:
                while i < n and text[i] == ' ': i += 1
        elif c == '\r' or c == '\n':
            if c == '\r' and i + 1 < n and (text[i + 1] == '\n'): i += 1
            i += 1; row.append(''.join(field)); field = []; field_started = False; rows.append(row); row = []
        else:
            field.append(c); field_started = True; i += 1
    if in_quotes: raise ValueError('unexpected end of data')
    if field or row or field_started:
        row.append(''.join(field)); rows.append(row)
    return rows
def _csv_read_all(source):
    if isinstance(source, str): return source
    if hasattr(source, 'read'): return source.read()
    lines = []
    for line in _to_list(source): lines.append(str(line))
    text = ''.join(lines); return text
class _CsvReader(object):
    def __init__(self, source, delimiter=',', quotechar='"', quoting=_CSV_QUOTE_MINIMAL, doublequote=True,
        skipinitialspace=False, **kw):
        if 'dialect' in kw: kw.pop('dialect')
        if kw: raise TypeError('unsupported csv option: ' + list(kw.keys())[0])
        self.dialect = None
        self._rows = _csv_parse(_csv_read_all(source), delimiter, quotechar, doublequote, skipinitialspace)
        self._index = 0; self.line_num = 0
    def __iter__(self): return self
    def __next__(self):
        if self._index >= len(self._rows): raise StopIteration()
        row = self._rows[self._index]; self._index += 1; self.line_num = self._index; return row
class _CsvDictReader(object):
    def __init__(self, source, fieldnames=None, restkey=None, restval=None, **kw):
        self._reader = _CsvReader(source, **kw); self.restkey = restkey; self.restval = restval; self.line_num = 0
        if fieldnames is None:
            try: self.fieldnames = next(self._reader)
            except StopIteration: self.fieldnames = []
        else: self.fieldnames = list(fieldnames)
    def __iter__(self): return self
    def __next__(self):
        row = next(self._reader); self.line_num = self._reader.line_num; out = {}
        for i in range(len(self.fieldnames)): out[self.fieldnames[i]] = row[i] if i < len(row) else self.restval
        if len(row) > len(self.fieldnames): out[self.restkey] = row[len(self.fieldnames):]
        return out
def _csv_format_field(value, delimiter, quotechar, quoting, lineterminator):
    if value is None:
        text = ''; numeric = False
    elif _is_num(value) and (not isinstance(value, bool)):
        text = str(value); numeric = True
    else:
        text = str(value); numeric = False
    need = quoting == _CSV_QUOTE_ALL or (quoting == _CSV_QUOTE_NONNUMERIC and (not numeric)) or delimiter in text \
        or (quotechar in text) or ('\n' in text) or ('\r' in text)
    if quoting == _CSV_QUOTE_NONE: return text.replace(delimiter, '\\' + delimiter)
    if need: return quotechar + text.replace(quotechar, quotechar + quotechar) + quotechar
    return text
class _CsvWriter(object):
    def __init__(self, dest, delimiter=',', quotechar='"', quoting=_CSV_QUOTE_MINIMAL, lineterminator='\r\n', **kw):
        if 'dialect' in kw: kw.pop('dialect')
        if kw: raise TypeError('unsupported csv option: ' + list(kw.keys())[0])
        self._dest = dest; self.delimiter = delimiter; self.quotechar = quotechar; self.quoting = quoting
        self.lineterminator = lineterminator; self.dialect = None
    def writerow(self, row):
        parts = [_csv_format_field(v, self.delimiter, self.quotechar, self.quoting,
            self.lineterminator) for v in _to_list(row)]
        text = self.delimiter.join(parts) + self.lineterminator; self._dest.write(text); return len(text)
    def writerows(self, rows):
        for row in _to_list(rows): self.writerow(row)
class _CsvDictWriter(object):
    def __init__(self, dest, fieldnames, restval='', extrasaction='raise', **kw):
        self.fieldnames = list(fieldnames); self.restval = restval; self.extrasaction = extrasaction
        self._writer = _CsvWriter(dest, **kw)
    def writeheader(self): return self._writer.writerow(self.fieldnames)
    def writerow(self, row):
        if self.extrasaction == 'raise':
            for k in row.keys():
                if k not in self.fieldnames: raise ValueError('dict contains fields not in fieldnames: ' + repr(k))
        return self._writer.writerow([row.get(name, self.restval) for name in self.fieldnames])
    def writerows(self, rows):
        for row in _to_list(rows): self.writerow(row)

# ---- urllib.parse / request / error ----
_URL_SAFE = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-~'
def _url_quote(text, safe='/'):
    out = []
    for c in str(text):
        if c in _URL_SAFE or c in safe: out.append(c)
        else:
            code = ord(c)
            if code < 128: out.append('%' + _hex(code, 2).upper())
            else:
                if code < 2048: bs = [192 + code // 64, 128 + code % 64]
                elif code < 65536: bs = [224 + code // 4096, 128 + code // 64 % 64, 128 + code % 64]
                else: bs = [240 + code // 262144, 128 + code // 4096 % 64, 128 + code // 64 % 64, 128 + code % 64]
                for b in bs: out.append('%' + _hex(b, 2).upper())
    return ''.join(out)
def _url_unquote(text):
    bs = []; i = 0
    while i < len(text):
        if text[i] == '%' and i + 2 < len(text) + 1 and (i + 2 < len(text) + 0) and (i + 3 <= len(text)):
            part = text[i + 1:i + 3]
            try:
                bs.append(int(part, 16)); i += 3; continue
            except Exception: pass
        bs.append(ord(text[i]) & 255); i += 1
    out = []; i = 0
    while i < len(bs):
        b = bs[i]
        if b < 128:
            out.append(chr(b)); i += 1
        elif b >= 194 and b <= 223 and (i + 1 < len(bs)):
            code = (b - 192) * 64 + (bs[i + 1] - 128); out.append(chr(code) if code < 128 else _chr_or_q(code))
            i += 2
        elif b >= 224 and b <= 239 and (i + 2 < len(bs)):
            code = (b - 224) * 4096 + (bs[i + 1] - 128) * 64 + (bs[i + 2] - 128); out.append(_chr_or_q(code)); i += 3
        elif b >= 240 and i + 3 < len(bs):
            code = (b - 240) * 262144 + (bs[i + 1] - 128) * 4096 + (bs[i + 2] - 128) * 64 + (bs[i + 3] - 128)
            out.append(_chr_or_q(code)); i += 4
        else:
            out.append(_chr_or_q(b)); i += 1
    return ''.join(out)
def _chr_or_q(code):
    try: return chr(code)
    except Exception: return '?'
def _url_quote_plus(text, safe=''): return _url_quote(str(text), safe + ' ').replace(' ', '+')
def _url_unquote_plus(text): return _url_unquote(str(text).replace('+', ' '))
def _url_urlencode(query, doseq=False, safe='', quote_via=None):
    if quote_via is None: quote_via = _url_quote_plus
    if isinstance(query, dict) or hasattr(query, 'items'): pairs = [(k, query[k]) for k in query.keys()]
    else: pairs = _to_list(query)
    parts = []
    for pair in pairs:
        k, v = (pair[0], pair[1])
        if doseq and (isinstance(v, list) or isinstance(v, tuple)):
            for item in v: parts.append(quote_via(str(k), safe) + '=' + quote_via(str(item), safe))
        else: parts.append(quote_via(str(k), safe) + '=' + quote_via(str(v), safe))
    return '&'.join(parts)
def _url_parse_qsl(qs, keep_blank_values=False, separator='&'):
    if qs.startswith('?'): qs = qs[1:]
    out = []
    if not qs: return out
    for part in qs.split(separator):
        if not part: continue
        if '=' in part: k, v = part.split('=', 1)
        else:
            k, v = (part, '')
            if not keep_blank_values: continue
        if v == '' and (not keep_blank_values) and ('=' in part): pass
        out.append((_url_unquote_plus(k), _url_unquote_plus(v)))
    if not keep_blank_values: out = [(k, v) for k, v in out if v != '']
    return out
def _url_parse_qs(qs, keep_blank_values=False, separator='&'):
    out = {}
    for (k, v) in _url_parse_qsl(qs, keep_blank_values, separator):
        if k in out: out[k].append(v)
        else: out[k] = [v]
    return out
class _ParseResult(object):
    _fields = ('scheme', 'netloc', 'path', 'params', 'query', 'fragment')
    def __init__(self, scheme, netloc, path, params, query, fragment):
        self.scheme = scheme; self.netloc = netloc; self.path = path; self.params = params; self.query = query
        self.fragment = fragment; self._vals = (scheme, netloc, path, params, query, fragment)
    @property
    def username(self):
        if '@' not in self.netloc: return None
        userinfo = self.netloc.rsplit('@', 1)[0]; return _url_unquote(userinfo.split(':', 1)[0])
    @property
    def password(self):
        if '@' not in self.netloc: return None
        userinfo = self.netloc.rsplit('@', 1)[0]
        if ':' not in userinfo: return None
        return _url_unquote(userinfo.split(':', 1)[1])
    @property
    def hostname(self):
        host = self.netloc.rsplit('@', 1)[-1]
        if host.startswith('['):
            end = host.find(']'); return host[1:end].lower() if end > 0 else host.lower()
        return host.split(':')[0].lower() or None
    @property
    def port(self):
        host = self.netloc.rsplit('@', 1)[-1]
        if host.startswith('['):
            rest = host[host.find(']') + 1:]
            if rest.startswith(':') and rest[1:].isdigit(): return int(rest[1:])
            return None
        if ':' in host:
            part = host.rsplit(':', 1)[1]
            if part.isdigit(): return int(part)
            raise ValueError('Port could not be cast to integer')
        return None
    def geturl(self): return _url_urlunparse(self._vals)
    def __iter__(self): return iter(list(self._vals))
    def __len__(self): return 6
    def __getitem__(self, i): return self._vals[i]
    def __eq__(self, other):
        if isinstance(other, _ParseResult): return self._vals == other._vals
        if isinstance(other, tuple): return self._vals == other
        return False
    def __ne__(self, other): return not self.__eq__(other)
    def _asdict(self):
        out = {}
        for i in range(6): out[self._fields[i]] = self._vals[i]
        return out
    def __repr__(self):
        return 'ParseResult(scheme=' + repr(self.scheme) + ', netloc=' + repr(self.netloc) + ', path=' \
            + repr(self.path) + ', params=' + repr(self.params) + ', query=' + repr(self.query) + ', fragment=' \
            + repr(self.fragment) + ')'
def _url_urlparse(url, scheme='', allow_fragments=True):
    url = str(url); fragment = ''
    if allow_fragments and '#' in url: url, fragment = url.split('#', 1)
    found_scheme = scheme; rest = url; idx = url.find(':')
    if idx > 0:
        candidate = url[:idx]; valid = candidate[0].isalpha()
        for c in candidate:
            if not (c.isalnum() or c in '+-.'): valid = False
        if valid and '/' not in candidate:
            found_scheme = candidate.lower(); rest = url[idx + 1:]
    netloc = ''
    if rest.startswith('//'):
        rest = rest[2:]; end = len(rest)
        for sep in '/?':
            pos = rest.find(sep)
            if pos >= 0 and pos < end: end = pos
        netloc = rest[:end]; rest = rest[end:]
    query = ''
    if '?' in rest: rest, query = rest.split('?', 1)
    params = ''
    if ';' in rest:
        slash = rest.rfind('/'); semi = rest.rfind(';')
        if semi > slash:
            params = rest[semi + 1:]; rest = rest[:semi]
    return _ParseResult(found_scheme, netloc, rest, params, query, fragment)
def _url_urlunparse(parts):
    scheme, netloc, path, params, query, fragment = _to_list(parts); url = ''
    if netloc or (scheme and path and (not path.startswith('/'))):
        if path and (not path.startswith('/')): path = '/' + path
    if scheme: url += scheme + ':'
    if netloc: url += '//' + netloc
    url += path
    if params: url += ';' + params
    if query: url += '?' + query
    if fragment: url += '#' + fragment
    return url
def _url_urljoin(base, url):
    if not url: return base
    joined = _url_urlparse(url)
    if joined.scheme: return url
    b = _url_urlparse(base)
    if joined.netloc:
        return _url_urlunparse((b.scheme, joined.netloc, joined.path, joined.params, joined.query, joined.fragment))
    if joined.path.startswith('/'):
        path = _norm_path(joined.path)
        return _url_urlunparse((b.scheme, b.netloc, path, joined.params, joined.query, joined.fragment))
    if joined.path == '':
        return _url_urlunparse((b.scheme, b.netloc, b.path, b.params, joined.query or b.query, joined.fragment))
    base_dir = b.path[:b.path.rfind('/') + 1] if '/' in b.path else ''; path = _norm_path(base_dir + joined.path)
    if b.path.startswith('/') and (not path.startswith('/')): path = '/' + path
    return _url_urlunparse((b.scheme, b.netloc, path, joined.params, joined.query, joined.fragment))
class _UrlRequest(object):
    def __init__(self, url, data=None, headers=None, method=None, **kw):
        self.full_url = str(url); self.data = data; self.headers = {}
        if headers:
            for k in headers.keys(): self.headers[k.capitalize()] = headers[k]
        self._method = method
    @property
    def type(self): return _url_urlparse(self.full_url).scheme or 'http'
    @property
    def host(self): return _url_urlparse(self.full_url).netloc
    def get_method(self):
        if self._method: return self._method
        return 'POST' if self.data is not None else 'GET'
    def add_header(self, key, val): self.headers[key.capitalize()] = val
    def get_header(self, name, default=None): return self.headers.get(name.capitalize(), default)
    def has_header(self, name): return name.capitalize() in self.headers
class _UrlResponse(_StringIO):
    def __init__(self, body, url, headers=None):
        _StringIO.__init__(self, body); self.url = url; self.headers = headers if headers is not None else {}
        self.status = 200; self.code = 200
    def getcode(self): return 200
    def geturl(self): return self.url
    def info(self): return self.headers
def _url_urlopen(url, data=None, timeout=None, **kw):
    target = url.full_url if isinstance(url, _UrlRequest) else str(url)
    if target.startswith('data:'):
        rest = target[5:]
        if ',' not in rest: raise ValueError('invalid data URL')
        meta, payload = rest.split(',', 1)
        if meta.endswith(';base64'):
            body = _b64decode(payload); meta = meta[:-7]
        else: body = _url_unquote(payload)
        headers = {'Content-Type': meta if meta else 'text/plain'}; return _UrlResponse(body, target, headers)
    scheme = _url_urlparse(target).scheme
    raise OSError('urllib.request: ' + (scheme or 'http') + ' URLs are not supported on SagamiOS (no network stack \
        for Python)')
def _url_unsupported(name):
    def fail(*args, **kw):
        raise OSError('urllib.request.' + name + ' is not supported on SagamiOS (no network stack for Python)')
    return fail

# ---- textwrap / statistics / heapq / bisect ----
def _tw_wrap(text, width=70, initial_indent='', subsequent_indent='', break_long_words=True, break_on_hyphens=True,
    **kw):
    if width <= 0: raise ValueError('invalid width ' + str(width) + ' (must be > 0)')
    words = []
    for para in str(text).split('\n'):
        for word in para.split(' '):
            if word == '': continue
            if break_on_hyphens and '-' in word and (len(word) > 1):
                pieces = word.split('-')
                for i in range(len(pieces) - 1):
                    if pieces[i]: words.append(pieces[i] + '-')
                if pieces[-1]: words.append(pieces[-1])
            else: words.append(word)
    lines = []; indent = initial_indent; current = ''
    for word in words:
        while break_long_words and len(indent) + len(word) > width and (len(word) > width - len(indent)):
            room = width - len(indent) - len(current) - (1 if current else 0)
            if room <= 0:
                lines.append(indent + current); indent = subsequent_indent; current = ''; room = width - len(indent)
            current = current + (' ' if current else '') + word[:room]; word = word[room:]
            lines.append(indent + current); indent = subsequent_indent; current = ''
        if current == '': current = word
        elif len(indent) + len(current) + 1 + len(word) <= width: current = current + ' ' + word
        else:
            lines.append(indent + current); indent = subsequent_indent; current = word
    if current or not lines: lines.append(indent + current)
    return lines
def _tw_fill(text, **kw): return '\n'.join(_tw_wrap(text, **kw))
def _tw_shorten(text, width, placeholder=' [...]'):
    collapsed = ' '.join([w for w in str(text).split() if w])
    if len(collapsed) <= width: return collapsed
    if width < len(placeholder): raise ValueError('placeholder too large for max width')
    cut = collapsed[:width - len(placeholder)]
    if ' ' in cut: cut = cut[:cut.rfind(' ')]
    return cut + placeholder
def _tw_dedent(text):
    lines = str(text).split('\n'); margin = None
    for line in lines:
        stripped = line.lstrip(' \t')
        if stripped:
            indent = line[:len(line) - len(stripped)]
            if margin is None: margin = indent
            else:
                common = 0
                while common < len(margin) and common < len(indent) and (margin[common] == indent[common]):
                    common += 1
                margin = margin[:common]
    if not margin: return text
    out = []
    for line in lines:
        out.append(line[len(margin):] if line.startswith(margin) else line.lstrip(' \t') if not line.strip() else \
            line)
    return '\n'.join(out)
def _tw_indent(text, prefix, predicate=None):
    out = []
    for line in str(text).split('\n'):
        if predicate is None: take = line.strip() != ''
        else: take = predicate(line)
        out.append(prefix + line if take else line)
    return '\n'.join(out)
class _TextWrapper(object):
    def __init__(self, width=70, initial_indent='', subsequent_indent='', break_long_words=True,
        break_on_hyphens=True, **kw):
        self.width = width; self.initial_indent = initial_indent; self.subsequent_indent = subsequent_indent
        self.break_long_words = break_long_words; self.break_on_hyphens = break_on_hyphens
    def wrap(self, text):
        return _tw_wrap(text, self.width, self.initial_indent, self.subsequent_indent, self.break_long_words,
            self.break_on_hyphens)
    def fill(self, text): return '\n'.join(self.wrap(text))
def _stats_data(data):
    values = _to_list(data)
    if not values: raise ValueError('no data points')
    return values
def _stats_mean(data):
    values = _stats_data(data); return sum(values) / len(values)
def _stats_median(data):
    values = sorted(_stats_data(data)); n = len(values); mid = n // 2
    return values[mid] if n % 2 else (values[mid - 1] + values[mid]) / 2
def _stats_median_low(data):
    values = sorted(_stats_data(data)); return values[(len(values) - 1) // 2]
def _stats_median_high(data):
    values = sorted(_stats_data(data)); return values[len(values) // 2]
def _stats_mode(data):
    values = _stats_data(data); counts = Counter(values); best = None; best_count = -1
    for v in values:
        if counts[v] > best_count:
            best = v; best_count = counts[v]
    return best
def _stats_multimode(data):
    values = _stats_data(data); counts = Counter(values); top = max([counts[v] for v in counts.keys()]); out = []
    for v in values:
        if counts[v] == top and v not in out: out.append(v)
    return out
def _stats_pvariance(data, mu=None):
    values = _stats_data(data)
    if mu is None: mu = sum(values) / len(values)
    return sum([(x - mu) ** 2 for x in values]) / len(values)
def _stats_variance(data, xbar=None):
    values = _stats_data(data)
    if len(values) < 2: raise ValueError('variance requires at least two data points')
    if xbar is None: xbar = sum(values) / len(values)
    return sum([(x - xbar) ** 2 for x in values]) / (len(values) - 1)
def _stats_pstdev(data, mu=None): return _math.sqrt(_stats_pvariance(data, mu))
def _stats_stdev(data, xbar=None): return _math.sqrt(_stats_variance(data, xbar))
def _stats_harmonic(data):
    values = _stats_data(data)
    for v in values:
        if v <= 0: raise ValueError('harmonic mean does not support negative or zero values')
    return len(values) / sum([1.0 / v for v in values])
def _stats_geometric(data):
    values = _stats_data(data)
    for v in values:
        if v < 0: raise ValueError('geometric mean does not support negative values')
    if 0 in values: return 0.0
    return _math.exp(sum([_math.log(v) for v in values]) / len(values))
def _stats_quantiles(data, n=4, method='exclusive'):
    values = sorted(_stats_data(data))
    if n < 1: raise ValueError('n must be at least 1')
    if len(values) < 2: raise ValueError('must have at least two data points')
    out = []
    for i in range(1, n):
        if method == 'inclusive': pos = i * (len(values) - 1) / n
        else: pos = i * (len(values) + 1) / n - 1
        lo = int(_math.floor(pos)); frac = pos - lo; lo = max(0, min(lo, len(values) - 2))
        out.append(values[lo] + frac * (values[lo + 1] - values[lo]))
    return out
def _heap_siftup(heap, pos):
    item = heap[pos]
    while pos > 0:
        parent = (pos - 1) // 2
        if item < heap[parent]:
            heap[pos] = heap[parent]; pos = parent
        else: break
    heap[pos] = item
def _heap_siftdown(heap, pos):
    end = len(heap); item = heap[pos]; child = 2 * pos + 1
    while child < end:
        right = child + 1
        if right < end and heap[right] < heap[child]: child = right
        if heap[child] < item:
            heap[pos] = heap[child]; pos = child; child = 2 * pos + 1
        else: break
    heap[pos] = item
def _heap_push(heap, item):
    heap.append(item); _heap_siftup(heap, len(heap) - 1)
def _heap_pop(heap):
    if not heap: raise IndexError('index out of range')
    last = heap.pop()
    if heap:
        top = heap[0]; heap[0] = last; _heap_siftdown(heap, 0); return top
    return last
def _heapify(heap):
    for i in range(len(heap) // 2 - 1, -1, -1): _heap_siftdown(heap, i)
def _heap_pushpop(heap, item):
    if heap and heap[0] < item:
        item, heap[0] = (heap[0], item); _heap_siftdown(heap, 0)
    return item
def _heap_replace(heap, item):
    if not heap: raise IndexError('index out of range')
    top = heap[0]; heap[0] = item; _heap_siftdown(heap, 0); return top
def _heap_nlargest(n, iterable, key=None):
    items = _to_list(iterable)
    if key is not None: items.sort(key=key, reverse=True)
    else: items.sort(reverse=True)
    return items[:n] if n > 0 else []
def _heap_nsmallest(n, iterable, key=None):
    items = _to_list(iterable)
    if key is not None: items.sort(key=key)
    else: items.sort()
    return items[:n] if n > 0 else []
def _heap_merge(*iterables, **kw):
    key = kw.get('key', None); reverse = kw.get('reverse', False); out = []
    for iterable in iterables: out.extend(_to_list(iterable))
    if key is not None: out.sort(key=key, reverse=reverse)
    else: out.sort(reverse=reverse)
    return out
def _bisect_left(a, x, lo=0, hi=None, key=None):
    if hi is None: hi = len(a)
    while lo < hi:
        mid = (lo + hi) // 2; value = key(a[mid]) if key is not None else a[mid]
        if value < x: lo = mid + 1
        else: hi = mid
    return lo
def _bisect_right(a, x, lo=0, hi=None, key=None):
    if hi is None: hi = len(a)
    while lo < hi:
        mid = (lo + hi) // 2; value = key(a[mid]) if key is not None else a[mid]
        if x < value: hi = mid
        else: lo = mid + 1
    return lo
def _insort_left(a, x, lo=0, hi=None, key=None): a.insert(_bisect_left(a, x, lo, hi, key), x)
def _insort_right(a, x, lo=0, hi=None, key=None): a.insert(_bisect_right(a, x, lo, hi, key), x)

# ---- base64 / binascii (str in, str out) ----
_B64_ALPHABET = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
def _b64encode(data, altchars=None):
    bs = _byte_list(data); alphabet = _B64_ALPHABET
    if altchars is not None: alphabet = alphabet[:62] + altchars[0] + altchars[1]
    out = []
    for i in range(0, len(bs), 3):
        chunk = bs[i:i + 3]; n = len(chunk); value = chunk[0] << 16
        if n > 1: value |= chunk[1] << 8
        if n > 2: value |= chunk[2]
        out.append(alphabet[value >> 18 & 63]); out.append(alphabet[value >> 12 & 63])
        out.append(alphabet[value >> 6 & 63] if n > 1 else '='); out.append(alphabet[value & 63] if n > 2 else '=')
    return ''.join(out)
def _b64decode(data, altchars=None, validate=False):
    text = data if isinstance(data, str) else _byte_str(_byte_list(data)); alphabet = _B64_ALPHABET
    if altchars is not None: text = text.replace(altchars[0], '+').replace(altchars[1], '/')
    cleaned = []
    for c in text:
        if c in alphabet or c == '=': cleaned.append(c)
        elif validate: raise ValueError('Only base64 data is allowed')
    text = ''.join(cleaned)
    if len(text) % 4 == 1: raise ValueError('Invalid base64-encoded string')
    while len(text) % 4: text += '='
    out = []
    for i in range(0, len(text), 4):
        chunk = text[i:i + 4]; pad = chunk.count('='); value = 0
        for c in chunk:
            value = value << 6
            if c != '=': value |= alphabet.index(c)
        out.append(value >> 16 & 255)
        if pad < 2: out.append(value >> 8 & 255)
        if pad < 1: out.append(value & 255)
    return _byte_str(out)
_B32_ALPHABET = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567'
def _b32encode(data):
    bs = _byte_list(data); out = []; bits = 0; value = 0
    for b in bs:
        value = value << 8 | b; bits += 8
        while bits >= 5:
            bits -= 5; out.append(_B32_ALPHABET[value >> bits & 31])
    if bits: out.append(_B32_ALPHABET[value << 5 - bits & 31])
    while len(out) % 8: out.append('=')
    return ''.join(out)
def _b32decode(data, casefold=False):
    text = data if isinstance(data, str) else _byte_str(_byte_list(data))
    if casefold: text = text.upper()
    text = text.rstrip('='); out = []; bits = 0; value = 0
    for c in text:
        if c not in _B32_ALPHABET: raise ValueError('Incorrect padding')
        value = value << 5 | _B32_ALPHABET.index(c); bits += 5
        if bits >= 8:
            bits -= 8; out.append(value >> bits & 255)
    return _byte_str(out)
def _b16encode(data): return ''.join([_hex(b, 2).upper() for b in _byte_list(data)])
def _b16decode(data, casefold=False):
    text = data if isinstance(data, str) else _byte_str(_byte_list(data))
    if casefold: text = text.upper()
    if len(text) % 2: raise ValueError('Odd-length string')
    out = []
    for i in range(0, len(text), 2):
        try: out.append(int(text[i:i + 2], 16))
        except Exception: raise ValueError('Non-base16 digit found')
    return _byte_str(out)
def _hexlify(data, sep=None, bytes_per_sep=1):
    text = ''.join([_hex(b, 2) for b in _byte_list(data)])
    if sep is None: return text
    step = bytes_per_sep * 2; return sep.join([text[i:i + step] for i in range(0, len(text), step)])
_CRC_TABLE = None
def _crc32(data, value=0):
    global _CRC_TABLE
    if _CRC_TABLE is None:
        table = []
        for n in range(256):
            c = n
            for k in range(8): c = c >> 1 ^ 3988292384 if c & 1 else c >> 1
            table.append(c & 4294967295)
        _CRC_TABLE = table
    crc = (value ^ 4294967295) & 4294967295
    for b in _byte_list(data): crc = _CRC_TABLE[(crc ^ b) & 255] ^ crc >> 8
    return (crc ^ 4294967295) & 4294967295

# ---- hashlib (pure Python md5/sha1/sha224/sha256) ----
_MASK32 = 4294967295
def _rotr(x, n): return (x >> n | x << 32 - n) & _MASK32
def _rotl(x, n): return (x << n | x >> 32 - n) & _MASK32
_SHA256_K = [1116352408, 1899447441, 3049323471, 3921009573, 961987163, 1508970993, 2453635748, 2870763221,
    3624381080, 310598401, 607225278, 1426881987, 1925078388, 2162078206, 2614888103, 3248222580, 3835390401, \
    4022224774, 264347078, 604807628, 770255983, 1249150122, 1555081692, 1996064986, 2554220882, 2821834349, \
    2952996808, 3210313671, 3336571891, 3584528711, 113926993, 338241895, 666307205, 773529912, 1294757372, \
    1396182291, 1695183700, 1986661051, 2177026350, 2456956037, 2730485921, 2820302411, 3259730800, 3345764771, \
    3516065817, 3600352804, 4094571909, 275423344, 430227734, 506948616, 659060556, 883997877, 958139571, 1322822218, \
    1537002063, 1747873779, 1955562222, 2024104815, 2227730452, 2361852424, 2428436474, 2756734187, 3204031479, \
    3329325298]
_MD5_K = [3614090360, 3905402710, 606105819, 3250441966, 4118548399, 1200080426, 2821735955, 4249261313, 1770035416,
    2336552879, 4294925233, 2304563134, 1804603682, 4254626195, 2792965006, 1236535329, 4129170786, 3225465664, \
    643717713, 3921069994, 3593408605, 38016083, 3634488961, 3889429448, 568446438, 3275163606, 4107603335, \
    1163531501, 2850285829, 4243563512, 1735328473, 2368359562, 4294588738, 2272392833, 1839030562, 4259657740, \
    2763975236, 1272893353, 4139469664, 3200236656, 681279174, 3936430074, 3572445317, 76029189, 3654602809, \
    3873151461, 530742520, 3299628645, 4096336452, 1126891415, 2878612391, 4237533241, 1700485571, 2399980690, \
    4293915773, 2240044497, 1873313359, 4264355552, 2734768916, 1309151649, 4149444226, 3174756917, 718787259, \
    3951481745]
_MD5_S = [7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9,
    14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, \
    6, 10, 15, 21]
def _pad_be(bs):
    bit_len = len(bs) * 8; out = list(bs) + [128]
    while len(out) % 64 != 56: out.append(0)
    for shift in range(56, -1, -8): out.append(bit_len >> shift & 255)
    return out
def _sha256_digest(bs, initial):
    h = list(initial); data = _pad_be(bs)
    for block_start in range(0, len(data), 64):
        w = []
        for i in range(16):
            j = block_start + i * 4; w.append(data[j] << 24 | data[j + 1] << 16 | data[j + 2] << 8 | data[j + 3])
        for i in range(16, 64):
            s0 = _rotr(w[i - 15], 7) ^ _rotr(w[i - 15], 18) ^ w[i - 15] >> 3
            s1 = _rotr(w[i - 2], 17) ^ _rotr(w[i - 2], 19) ^ w[i - 2] >> 10
            w.append(w[i - 16] + s0 + w[i - 7] + s1 & _MASK32)
        a, b, c, d, e, f, g, hh = h
        for i in range(64):
            s1 = _rotr(e, 6) ^ _rotr(e, 11) ^ _rotr(e, 25); ch = e & f ^ ~e & _MASK32 & g
            temp1 = hh + s1 + ch + _SHA256_K[i] + w[i] & _MASK32; s0 = _rotr(a, 2) ^ _rotr(a, 13) ^ _rotr(a, 22)
            maj = a & b ^ a & c ^ b & c; temp2 = s0 + maj & _MASK32; hh = g; g = f; f = e; e = d + temp1 & _MASK32
            d = c; c = b; b = a; a = temp1 + temp2 & _MASK32
        h = [x + y & _MASK32 for x, y in zip(h, [a, b, c, d, e, f, g, hh])]
    out = []
    for value in h:
        for shift in (24, 16, 8, 0): out.append(value >> shift & 255)
    return out
def _sha1_digest(bs):
    h = [1732584193, 4023233417, 2562383102, 271733878, 3285377520]; data = _pad_be(bs)
    for block_start in range(0, len(data), 64):
        w = []
        for i in range(16):
            j = block_start + i * 4; w.append(data[j] << 24 | data[j + 1] << 16 | data[j + 2] << 8 | data[j + 3])
        for i in range(16, 80): w.append(_rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1))
        a, b, c, d, e = h
        for i in range(80):
            if i < 20:
                f = b & c | ~b & _MASK32 & d; k = 1518500249
            elif i < 40:
                f = b ^ c ^ d; k = 1859775393
            elif i < 60:
                f = b & c | b & d | c & d; k = 2400959708
            else:
                f = b ^ c ^ d; k = 3395469782
            temp = _rotl(a, 5) + f + e + k + w[i] & _MASK32; e = d; d = c; c = _rotl(b, 30); b = a; a = temp
        h = [x + y & _MASK32 for x, y in zip(h, [a, b, c, d, e])]
    out = []
    for value in h:
        for shift in (24, 16, 8, 0): out.append(value >> shift & 255)
    return out
def _md5_digest(bs):
    bit_len = len(bs) * 8; data = list(bs) + [128]
    while len(data) % 64 != 56: data.append(0)
    for shift in range(0, 64, 8): data.append(bit_len >> shift & 255)
    a0, b0, c0, d0 = (1732584193, 4023233417, 2562383102, 271733878)
    for block_start in range(0, len(data), 64):
        m = []
        for i in range(16):
            j = block_start + i * 4; m.append(data[j] | data[j + 1] << 8 | data[j + 2] << 16 | data[j + 3] << 24)
        a, b, c, d = (a0, b0, c0, d0)
        for i in range(64):
            if i < 16:
                f = b & c | ~b & _MASK32 & d; g = i
            elif i < 32:
                f = d & b | ~d & _MASK32 & c; g = (5 * i + 1) % 16
            elif i < 48:
                f = b ^ c ^ d; g = (3 * i + 5) % 16
            else:
                f = c ^ (b | ~d & _MASK32); g = 7 * i % 16
            f = f + a + _MD5_K[i] + m[g] & _MASK32; a = d; d = c; c = b; b = b + _rotl(f, _MD5_S[i]) & _MASK32
        a0 = a0 + a & _MASK32; b0 = b0 + b & _MASK32; c0 = c0 + c & _MASK32; d0 = d0 + d & _MASK32
    out = []
    for value in (a0, b0, c0, d0):
        for shift in (0, 8, 16, 24): out.append(value >> shift & 255)
    return out
_SHA256_INIT = [1779033703, 3144134277, 1013904242, 2773480762, 1359893119, 2600822924, 528734635, 1541459225]
_SHA224_INIT = [3238371032, 914150663, 812702999, 4144912697, 4290775857, 1750603025, 1694076839, 3204075428]
class _Hash(object):
    def __init__(self, name, data=None):
        self.name = name; self._data = []
        if name == 'md5': self.digest_size = 16
        elif name == 'sha1': self.digest_size = 20
        elif name == 'sha224': self.digest_size = 28
        else: self.digest_size = 32
        self.block_size = 64
        if data is not None: self.update(data)
    def update(self, data): self._data.extend(_byte_list(data))
    def _digest_bytes(self):
        if self.name == 'md5': return _md5_digest(self._data)
        if self.name == 'sha1': return _sha1_digest(self._data)
        if self.name == 'sha224': return _sha256_digest(self._data, _SHA224_INIT)[:28]
        return _sha256_digest(self._data, _SHA256_INIT)
    def digest(self): return _byte_str(self._digest_bytes())
    def hexdigest(self): return ''.join([_hex(b, 2) for b in self._digest_bytes()])
    def copy(self):
        other = _Hash(self.name); other._data = list(self._data); return other
    def __repr__(self): return '<' + self.name + ' HASH object>'
def _hash_new(name, data=None, **kw):
    normalized = str(name).lower().replace('-', '').replace('_', '')
    if normalized in ('md5', 'sha1', 'sha224', 'sha256'): return _Hash(normalized, data)
    if normalized in ('sha384', 'sha512', 'sha3224', 'sha3256', 'sha3384', 'sha3512', 'blake2b', 'blake2s',
        'shake128', 'shake256'):
        raise NotImplementedError('hashlib.' + str(name) + ' is not supported on SagamiOS')
    raise ValueError('unsupported hash type ' + repr(name))
def _hash_unsupported(name):
    def fail(*args, **kw): raise NotImplementedError('hashlib.' + name + ' is not supported on SagamiOS')
    return fail

# ---- enum (functional API; see header) ----
class _Auto(object):
    def __repr__(self): return 'auto()'
def _enum_auto(): return _Auto()
class _EnumMember(object):
    def __init__(self, enum_name, name, value):
        self._enum_name = enum_name; self.name = name; self.value = value
    def __repr__(self): return '<' + self._enum_name + '.' + self.name + ': ' + repr(self.value) + '>'
    def __str__(self): return self._enum_name + '.' + self.name
    def __eq__(self, other):
        return isinstance(other, _EnumMember) and self._enum_name == other._enum_name and (self.name == other.name)
    def __ne__(self, other): return not self.__eq__(other)
    def __hash__(self): return hash((self._enum_name, self.name))
    def __bool__(self): return True
class _IntEnumMember(_EnumMember):
    def __int__(self): return int(self.value)
    def __index__(self): return int(self.value)
    def __eq__(self, other):
        if isinstance(other, _EnumMember): return _EnumMember.__eq__(self, other)
        return self.value == other
    def __hash__(self): return hash(self.value)
    def __lt__(self, other): return int(self) < int(other)
    def __le__(self, other): return int(self) <= int(other)
    def __gt__(self, other): return int(self) > int(other)
    def __ge__(self, other): return int(self) >= int(other)
    def __add__(self, other): return int(self) + other
    __radd__ = __add__
    def __sub__(self, other): return int(self) - other
    def __rsub__(self, other): return other - int(self)
    def __or__(self, other): return int(self) | int(other)
    __ror__ = __or__
    def __and__(self, other): return int(self) & int(other)
    __rand__ = __and__
    def __xor__(self, other): return int(self) ^ int(other)
    __rxor__ = __xor__
class _EnumType(object):
    def __init__(self, name, members, member_cls, aliases=None):
        self.__name__ = name; self._name = name; self._members = members
        self._aliases = aliases if aliases is not None else {}; self._member_cls = member_cls
        for member in members: setattr(self, member.name, member)
        for alias_name in self._aliases.keys(): setattr(self, alias_name, self._aliases[alias_name])
    @property
    def __members__(self):
        out = {}
        for member in self._members: out[member.name] = member
        for alias_name in self._aliases.keys(): out[alias_name] = self._aliases[alias_name]
        return out
    def __call__(self, value):
        for member in self._members:
            if member.value == value: return member
        raise ValueError(repr(value) + ' is not a valid ' + self._name)
    def __getitem__(self, name):
        for member in self._members:
            if member.name == name: return member
        raise KeyError(repr(name))
    def __iter__(self): return iter(list(self._members))
    def __len__(self): return len(self._members)
    def __contains__(self, item): return item in self._members
    def __repr__(self): return '<enum ' + repr(self._name) + '>'
def _make_enum(name, names, member_cls, start=1):
    pairs = []
    if isinstance(names, str): names = names.replace(',', ' ').split()
    if isinstance(names, dict): pairs = [(k, names[k]) for k in names.keys()]
    else:
        next_value = start
        for item in _to_list(names):
            if isinstance(item, tuple) or isinstance(item, list):
                pairs.append((item[0], item[1]))
                if _is_int(item[1]): next_value = item[1] + 1
            else:
                pairs.append((item, next_value)); next_value += 1
    members = []; aliases = {}; seen_values = {}
    for (member_name, value) in pairs:
        if isinstance(value, _Auto): value = len(members) + start
        if value in seen_values:
            aliases[member_name] = seen_values[value]; continue
        member = member_cls(name, member_name, value); seen_values[value] = member; members.append(member)
    return _EnumType(name, members, member_cls, aliases)
class Enum(object):
    def __new__(cls, *args, **kw):
        if cls is Enum and len(args) >= 2 and isinstance(args[0], str):
            return _make_enum(args[0], args[1], _EnumMember, kw.get('start', 1))
        return object.__new__(cls)
    def __init__(self, value=None):
        if isinstance(value, _Auto): value = 1
        self._value = value; self._name = None; namespace = type(self).__dict__
        for key in namespace.keys():
            if key.startswith('_'): continue
            candidate = namespace[key]
            if callable(candidate) or isinstance(candidate, property): continue
            if candidate == value:
                self._name = key; break
    @property
    def name(self): return self._name
    @property
    def value(self): return self._value
    def __repr__(self): return '<' + type(self).__name__ + '.' + str(self._name) + ': ' + repr(self._value) + '>'
    def __str__(self): return type(self).__name__ + '.' + str(self._name)
    def __eq__(self, other):
        return isinstance(other, Enum) and type(self) is type(other) and (self._value == other._value)
    def __ne__(self, other): return not self.__eq__(other)
    def __hash__(self): return hash((type(self).__name__, self._value))
    def __bool__(self): return True
class IntEnum(Enum):
    def __new__(cls, *args, **kw):
        if cls is IntEnum and len(args) >= 2 and isinstance(args[0], str):
            return _make_enum(args[0], args[1], _IntEnumMember, kw.get('start', 1))
        return object.__new__(cls)
    def __int__(self): return int(self._value)
    def __index__(self): return int(self._value)
    def __eq__(self, other):
        if isinstance(other, Enum): return Enum.__eq__(self, other)
        return self._value == other
    def __hash__(self): return hash(self._value)
    def __lt__(self, other): return int(self) < int(other)
    def __le__(self, other): return int(self) <= int(other)
    def __gt__(self, other): return int(self) > int(other)
    def __ge__(self, other): return int(self) >= int(other)
    def __or__(self, other): return int(self) | int(other)
    __ror__ = __or__
    def __and__(self, other): return int(self) & int(other)
    __rand__ = __and__
class Flag(Enum):
    def __new__(cls, *args, **kw):
        if cls is Flag and len(args) >= 2 and isinstance(args[0], str):
            return _make_enum(args[0], args[1], _EnumMember, kw.get('start', 1))
        return object.__new__(cls)
class IntFlag(IntEnum):
    def __new__(cls, *args, **kw):
        if cls is IntFlag and len(args) >= 2 and isinstance(args[0], str):
            return _make_enum(args[0], args[1], _IntEnumMember, kw.get('start', 1))
        return object.__new__(cls)
def _enum_unique(cls):
    if isinstance(cls, _EnumType):
        if cls._aliases: raise ValueError('duplicate values found in ' + cls._name)
        values = [m.value for m in cls._members]
        if len(values) != len(set(values)): raise ValueError('duplicate values found in ' + cls._name)
        return cls
    seen = {}; namespace = cls.__dict__
    for key in namespace.keys():
        if key.startswith('_'): continue
        value = namespace[key]
        if callable(value) or isinstance(value, property): continue
        if value in seen: raise ValueError('duplicate values found in ' + cls.__name__ + ': ' + key)
        seen[value] = key
    return cls
class _EnumMeta(object): pass

# ---- dataclasses (see header) ----
class _Field(object):
    def __init__(self, default=None, default_factory=None, init=True, repr=True, compare=True, hash=None,
        metadata=None, kw_only=False):
        self.default = default; self.default_factory = default_factory; self.init = init; self.repr = repr
        self.compare = compare; self.hash = hash; self.metadata = metadata if metadata is not None else {}
        self.kw_only = kw_only; self.name = None; self.type = None
def _dc_field(default=None, default_factory=None, **kw): return _Field(default, default_factory, **kw)
_MISSING = object()
def _dc_fields_of(cls): return getattr(cls, '_dataclass_fields_', [])
def _dataclass(cls=None, **options):
    init = options.pop('init', True); make_repr = options.pop('repr', True); eq = options.pop('eq', True)
    order = options.pop('order', False); unsafe_hash = options.pop('unsafe_hash', False)
    frozen = options.pop('frozen', False)
    if options: raise TypeError('unsupported dataclass option: ' + list(options.keys())[0])
    def decorate(target):
        namespace = target.__dict__; specs = []
        for key in namespace.keys():
            if key.startswith('_'): continue
            value = namespace[key]
            if isinstance(value, _Field):
                spec = value; spec.name = key; specs.append(spec)
            elif callable(value) or isinstance(value, property) or isinstance(value, classmethod) or isinstance(value,
                staticmethod):
                continue
            else:
                spec = _Field(default=value); spec.name = key; specs.append(spec)
        target._dataclass_fields_ = specs; target._dataclass_frozen_ = frozen
        if init:
            def __init__(self, *args, **kwargs):
                positional = [s for s in specs if s.init]
                if len(args) > len(positional):
                    raise TypeError(target.__name__ + ' takes ' + str(len(positional)) + ' arguments')
                values = {}
                for i in range(len(args)): values[positional[i].name] = args[i]
                for spec in specs:
                    if spec.name in values: continue
                    if spec.name in kwargs: values[spec.name] = kwargs.pop(spec.name)
                    elif spec.default_factory is not None: values[spec.name] = spec.default_factory()
                    else: values[spec.name] = _copy_deep(spec.default)
                if kwargs: raise TypeError(target.__name__ + ' got unexpected keyword: ' + list(kwargs.keys())[0])
                for spec in specs: object.__setattr__(self, spec.name, values[spec.name])
                post = getattr(self, '__post_init__', None)
                if post is not None: post()
            target.__init__ = __init__
        if make_repr:
            def __repr__(self):
                parts = [s.name + '=' + repr(getattr(self, s.name)) for s in specs if s.repr]
                return target.__name__ + '(' + ', '.join(parts) + ')'
            target.__repr__ = __repr__
        if eq:
            def __eq__(self, other):
                if type(other) is not target: return False
                for s in specs:
                    if s.compare and getattr(self, s.name) != getattr(other, s.name): return False
                return True
            def __ne__(self, other):
                result = __eq__(self, other); return result if result is NotImplemented else not result
            target.__eq__ = __eq__; target.__ne__ = __ne__
        if order:
            def key_tuple(self): return tuple([getattr(self, s.name) for s in specs if s.compare])
            target.__lt__ = lambda self, other: key_tuple(self) < key_tuple(other)
            target.__le__ = lambda self, other: key_tuple(self) <= key_tuple(other)
            target.__gt__ = lambda self, other: key_tuple(self) > key_tuple(other)
            target.__ge__ = lambda self, other: key_tuple(self) >= key_tuple(other)
        if frozen:
            def __setattr__(self, name, value): raise AttributeError('cannot assign to field ' + repr(name))
            def __delattr__(self, name): raise AttributeError('cannot delete field ' + repr(name))
            target.__setattr__ = __setattr__; target.__delattr__ = __delattr__
        if unsafe_hash or frozen:
            def __hash__(self): return hash(tuple([getattr(self, s.name) for s in specs if s.compare]))
            target.__hash__ = __hash__
        return target
    if cls is not None: return decorate(cls)
    return decorate
def _dc_is_dataclass(obj):
    target = obj if isinstance(obj, type) else type(obj); return hasattr(target, '_dataclass_fields_')
def _dc_asdict(obj):
    if not _dc_is_dataclass(obj): raise TypeError('asdict() should be called on dataclass instances')
    out = {}
    for spec in _dc_fields_of(type(obj)):
        value = getattr(obj, spec.name)
        if _dc_is_dataclass(value): value = _dc_asdict(value)
        elif isinstance(value, list): value = [_dc_asdict(v) if _dc_is_dataclass(v) else _copy_deep(v) for v in value]
        elif isinstance(value, dict): value = dict(value)
        out[spec.name] = value
    return out
def _dc_astuple(obj):
    if not _dc_is_dataclass(obj): raise TypeError('astuple() should be called on dataclass instances')
    return tuple([getattr(obj, s.name) for s in _dc_fields_of(type(obj))])
def _dc_replace(obj, **changes):
    values = {}
    for spec in _dc_fields_of(type(obj)):
        if spec.init: values[spec.name] = changes.pop(spec.name) if spec.name in changes else getattr(obj, spec.name)
    if changes: raise ValueError('got unexpected field: ' + list(changes.keys())[0])
    return type(obj)(**values)

# ---- typing (dummy annotations) ----
class _TypingDummy(object):
    def __init__(self, name): self._name = name
    def __getitem__(self, item): return _TypingDummy(self._name + '[' + _typing_name(item) + ']')
    def __call__(self, *args, **kw): return args[0] if args else self
    def __or__(self, other): return _TypingDummy(self._name + ' | ' + _typing_name(other))
    def __ror__(self, other): return _TypingDummy(_typing_name(other) + ' | ' + self._name)
    def __repr__(self): return 'typing.' + self._name
    __str__ = __repr__
def _typing_name(item):
    if isinstance(item, tuple): return ', '.join([_typing_name(x) for x in item])
    return getattr(item, '__name__', None) or str(item)
class _Generic(object):
    def __class_getitem__(cls, item): return cls
class _Protocol(object):
    def __class_getitem__(cls, item): return cls
def _typing_typevar(name, *constraints, **kw): return _TypingDummy(name)
def _typing_newtype(name, typ):
    def create(value): return value
    try: create.__name__ = name
    except Exception: pass
    return create
def _typing_namedtuple(typename, fields=None, **kw):
    if fields is None:
        fields = list(kw.keys()); return namedtuple(typename, fields, defaults=[kw[k] for k in fields])
    names = [f[0] if isinstance(f, tuple) or isinstance(f, list) else f for f in _to_list(fields)]
    return namedtuple(typename, names)
def _typing_typeddict(typename, fields=None, **kw): return dict
def _typing_cast(typ, value): return value
def _typing_identity_decorator(obj=None, **kw):
    if obj is None: return lambda f: f
    return obj
def _typing_get_type_hints(obj, **kw): return {}

# ---- module table exposed to the parent wiring ----
_MODULES = {'json': {'dumps': _json_dumps, 'loads': _json_loads, 'dump': _json_dump, 'load': _json_load,
    'JSONEncoder': _JSONEncoder, 'JSONDecoder': _JSONDecoder, 'JSONDecodeError': ValueError}, 're': {'compile': \
    _re_compile, 'Pattern': _RePattern, 'Match': _ReMatch, 'search': lambda p, s, flags=0: _re_compile(p,
    flags).search(s), 'match': lambda p, s, flags=0: _re_compile(p, flags).match(s), 'fullmatch': lambda p, s, \
    flags=0: _re_compile(p, flags).fullmatch(s), 'findall': lambda p, s, flags=0: _re_compile(p,
    flags).findall(s), 'finditer': lambda p, s, flags=0: _re_compile(p, flags).finditer(s), 'sub': lambda p, r, s, \
    count=0, flags=0: _re_compile(p, flags).sub(r, s, count), 'subn': lambda p, r, s, count=0, flags=0: _re_compile(p,
    flags).subn(r, s, count), 'split': lambda p, s, maxsplit=0, flags=0: _re_compile(p, flags).split(s, maxsplit), \
    'escape': _re_escape, 'purge': lambda: _re_cache.clear(), 'error': ValueError, 'I': _RE_I, 'IGNORECASE': _RE_I, \
    'M': _RE_M, 'MULTILINE': _RE_M, 'S': _RE_S, 'DOTALL': _RE_S, 'X': _RE_X, 'VERBOSE': _RE_X, 'A': _RE_A, 'ASCII': \
    _RE_A, 'U': _RE_U, 'UNICODE': _RE_U, 'L': _RE_L, 'LOCALE': _RE_L, 'TEMPLATE': 1, 'NOFLAG': 0}, 'collections': \
    {'Counter': Counter, 'defaultdict': defaultdict, 'OrderedDict': OrderedDict, 'deque': deque,
    'namedtuple': namedtuple, 'ChainMap': ChainMap}, 'itertools': {'chain': _it_chain_obj, 'count': _it_count, \
    'cycle': _it_cycle, 'repeat': _it_repeat, 'islice': _it_islice, 'product': _it_product, 'permutations': \
    _it_permutations, 'combinations': lambda it, r: _it_combinations(it, r,
    False), 'combinations_with_replacement': lambda it, r: _it_combinations(it, r, True), 'accumulate': \
    _it_accumulate, 'groupby': _it_groupby, 'compress': _it_compress, 'dropwhile': _it_dropwhile, 'takewhile': \
    _it_takewhile, 'starmap': _it_starmap, 'zip_longest': _it_zip_longest, 'tee': _it_tee, 'pairwise': _it_pairwise, \
    'batched': _it_batched}, 'functools': {'partial': partial, 'reduce': _ft_reduce, 'wraps': _ft_wraps, \
    'update_wrapper': _ft_update_wrapper, 'lru_cache': _ft_lru_cache, 'cache': lambda f: _Cached(f,
    None), 'cmp_to_key': _ft_cmp_to_key, 'total_ordering': _ft_total_ordering, 'singledispatch': _ft_singledispatch, \
    'cached_property': _CachedProperty, 'WRAPPER_ASSIGNMENTS': ('__module__', '__name__',
    '__doc__'), 'WRAPPER_UPDATES': ('__dict__',)}, 'datetime': {'date': date, 'time': time, 'datetime': datetime, \
    'timedelta': timedelta, 'tzinfo': tzinfo, 'timezone': timezone, 'MINYEAR': 1, 'MAXYEAR': 9999}, 'pathlib': \
    {'Path': Path, 'PurePath': Path, 'PosixPath': Path, 'PurePosixPath': Path, 'WindowsPath': Path,
    'PureWindowsPath': Path}, 'csv': {'reader': _CsvReader, 'writer': _CsvWriter, 'DictReader': _CsvDictReader, \
    'DictWriter': _CsvDictWriter, 'QUOTE_MINIMAL': _CSV_QUOTE_MINIMAL, 'QUOTE_ALL': _CSV_QUOTE_ALL, \
    'QUOTE_NONNUMERIC': _CSV_QUOTE_NONNUMERIC, 'QUOTE_NONE': _CSV_QUOTE_NONE, 'Error': _CsvError, 'field_size_limit': \
    lambda *a: 131072, 'list_dialects': lambda: ['excel', 'excel-tab',
    'unix']}, 'urllib.parse': {'quote': _url_quote, 'unquote': _url_unquote, 'quote_plus': _url_quote_plus, \
    'unquote_plus': _url_unquote_plus, 'urlencode': _url_urlencode, 'parse_qs': _url_parse_qs, 'parse_qsl': \
    _url_parse_qsl, 'urlparse': _url_urlparse, 'urlunparse': _url_urlunparse, 'urljoin': _url_urljoin, 'ParseResult': \
    _ParseResult, 'SplitResult': _ParseResult, 'urlsplit': _url_urlparse, 'urlunsplit': lambda parts: \
    _url_urlunparse((parts[0], parts[1], parts[2], '', parts[3],
    parts[4]))}, 'urllib.request': {'Request': _UrlRequest, 'urlopen': _url_urlopen, 'urlretrieve': \
    _url_unsupported('urlretrieve'), 'build_opener': _url_unsupported('build_opener'), 'install_opener': \
    _url_unsupported('install_opener'), 'getproxies': lambda: {}}, 'urllib.error': {'URLError': OSError, 'HTTPError': \
    OSError, 'ContentTooShortError': OSError}, 'textwrap': {'wrap': _tw_wrap, 'fill': _tw_fill, 'shorten': \
    _tw_shorten, 'dedent': _tw_dedent, 'indent': _tw_indent, 'TextWrapper': _TextWrapper}, 'statistics': {'mean': \
    _stats_mean, 'fmean': _stats_mean, 'median': _stats_median, 'median_low': _stats_median_low, 'median_high': \
    _stats_median_high, 'mode': _stats_mode, 'multimode': _stats_multimode, 'pvariance': _stats_pvariance, \
    'variance': _stats_variance, 'pstdev': _stats_pstdev, 'stdev': _stats_stdev, 'harmonic_mean': _stats_harmonic, \
    'geometric_mean': _stats_geometric, 'quantiles': _stats_quantiles, 'StatisticsError': ValueError}, 'heapq': \
    {'heappush': _heap_push, 'heappop': _heap_pop, 'heapify': _heapify, 'heappushpop': _heap_pushpop,
    'heapreplace': _heap_replace, 'nlargest': _heap_nlargest, 'nsmallest': _heap_nsmallest, 'merge': _heap_merge}, \
    'bisect': {'bisect_left': _bisect_left, 'bisect_right': _bisect_right, 'bisect': _bisect_right,
    'insort_left': _insort_left, 'insort_right': _insort_right, 'insort': _insort_right}, 'base64': {'b64encode': \
    _b64encode, 'b64decode': _b64decode, 'standard_b64encode': lambda d: _b64encode(d), 'standard_b64decode': lambda \
    d: _b64decode(d), 'urlsafe_b64encode': lambda d: _b64encode(d, '-_'), 'urlsafe_b64decode': lambda d: _b64decode(d,
    '-_'), 'b32encode': _b32encode, 'b32decode': _b32decode, 'b16encode': _b16encode, 'b16decode': _b16decode, \
    'encodebytes': lambda d: _b64encode(d) \
    + '\n', 'decodebytes': _b64decode, 'a2b_base64': _b64decode, 'b2a_base64': _b64encode}, 'binascii': {'hexlify': \
    _hexlify, 'b2a_hex': _hexlify, 'unhexlify': _b16decode, 'a2b_hex': _b16decode, 'crc32': _crc32, 'Error': \
    ValueError}, 'hashlib': {'md5': lambda data=None, **kw: _Hash('md5',
    data), 'sha1': lambda data=None, **kw: _Hash('sha1', data), 'sha224': lambda data=None, **kw: _Hash('sha224', \
    data), 'sha256': lambda data=None, **kw: _Hash('sha256', data), 'sha384': _hash_unsupported('sha384'), 'sha512': \
    _hash_unsupported('sha512'), 'new': _hash_new, 'algorithms_guaranteed': {'md5', 'sha1', 'sha224',
    'sha256'}, 'algorithms_available': {'md5', 'sha1', 'sha224', 'sha256'}, 'pbkdf2_hmac': \
    _hash_unsupported('pbkdf2_hmac'), 'scrypt': _hash_unsupported('scrypt')}, 'copy': {'copy': _copy_shallow, \
    'deepcopy': _copy_deep, 'Error': Exception}, 'operator': {'add': lambda a, b: a \
    + b, 'sub': lambda a, b: a - b, 'mul': lambda a, b: a * b, 'truediv': lambda a, b: a / b, 'floordiv': lambda a, \
    b: a // b, 'mod': lambda a, b: a % b, 'pow': lambda a, b: a ** b, 'neg': lambda a: -a, 'pos': lambda a: +a, \
    'abs': lambda a: abs(a), 'not_': lambda a: not a, 'truth': lambda a: bool(a), 'lt': lambda a, b: a < b, 'le': \
    lambda a, b: a <= b, 'eq': lambda a, b: a == b, 'ne': lambda a, b: a != b, 'ge': lambda a, b: a >= b, 'gt': \
    lambda a, b: a > b, 'and_': lambda a, b: a & b, 'or_': lambda a, b: a | b, 'xor': lambda a, b: a ^ b, 'invert': \
    lambda a: ~a, 'inv': lambda a: ~a, 'lshift': lambda a, b: a << b, 'rshift': lambda a, b: a >> b, 'contains': \
    lambda a, b: b in a, 'countOf': lambda a, b: _to_list(a).count(b), 'indexOf': lambda a, b: _to_list(a).index(b), \
    'getitem': lambda a, b: a[b], 'setitem': lambda a, b, c: a.__setitem__(b,
    c), 'delitem': lambda a, b: a.__delitem__(b), 'is_': lambda a, b: a is b, 'is_not': lambda a, b: a is not b, \
    'concat': lambda a, b: a \
    + b, 'index': lambda a: a.__index__(), 'itemgetter': _op_itemgetter, 'attrgetter': _op_attrgetter, \
    'methodcaller': _op_methodcaller}, 'io': {'StringIO': _StringIO, 'BytesIO': _StringIO, 'IOBase': _IOBase, \
    'TextIOBase': _IOBase, 'BufferedIOBase': _IOBase, 'RawIOBase': _IOBase, 'SEEK_SET': 0, 'SEEK_CUR': 1, 'SEEK_END': \
    2, 'open': open, 'UnsupportedOperation': OSError, 'DEFAULT_BUFFER_SIZE': 8192}, 'enum': {'Enum': Enum, 'IntEnum': \
    IntEnum, 'Flag': Flag, 'IntFlag': IntFlag, 'auto': _enum_auto, 'unique': _enum_unique, 'EnumMeta': _EnumMeta, \
    'EnumType': _EnumMeta}, 'dataclasses': {'dataclass': _dataclass, 'field': _dc_field, 'Field': _Field, 'fields': \
    lambda cls: tuple(_dc_fields_of(cls if isinstance(cls,
    type) else type(cls))), 'asdict': _dc_asdict, 'astuple': _dc_astuple, 'replace': _dc_replace, 'is_dataclass': \
    _dc_is_dataclass, 'MISSING': _MISSING, 'FrozenInstanceError': AttributeError}, 'typing': {'Any': \
    _TypingDummy('Any'), 'List': _TypingDummy('List'), 'Dict': _TypingDummy('Dict'), 'Set': _TypingDummy('Set'), \
    'FrozenSet': _TypingDummy('FrozenSet'), 'Tuple': _TypingDummy('Tuple'), 'Optional': _TypingDummy('Optional'), \
    'Union': _TypingDummy('Union'), 'Callable': _TypingDummy('Callable'), 'Iterable': _TypingDummy('Iterable'), \
    'Iterator': _TypingDummy('Iterator'), 'Sequence': _TypingDummy('Sequence'), 'MutableSequence': \
    _TypingDummy('MutableSequence'), 'Mapping': _TypingDummy('Mapping'), 'MutableMapping': \
    _TypingDummy('MutableMapping'), 'Generator': _TypingDummy('Generator'), 'Awaitable': _TypingDummy('Awaitable'), \
    'Coroutine': _TypingDummy('Coroutine'), 'Type': _TypingDummy('Type'), 'ClassVar': _TypingDummy('ClassVar'), \
    'Final': _TypingDummy('Final'), 'Literal': _TypingDummy('Literal'), 'Annotated': _TypingDummy('Annotated'), \
    'Self': _TypingDummy('Self'), 'Never': _TypingDummy('Never'), 'NoReturn': _TypingDummy('NoReturn'), 'Generic': \
    _Generic, 'Protocol': _Protocol, 'TypeVar': _typing_typevar, 'ParamSpec': _typing_typevar, 'NewType': \
    _typing_newtype, 'NamedTuple': _typing_namedtuple, 'TypedDict': _typing_typeddict, 'cast': _typing_cast, \
    'TYPE_CHECKING': False, 'overload': _typing_identity_decorator, 'final': _typing_identity_decorator, \
    'runtime_checkable': _typing_identity_decorator, 'get_type_hints': _typing_get_type_hints, 'get_args': lambda x: \
    (), 'get_origin': lambda x: None}}
_MODULES['urllib'] = {'parse': _MODULES['urllib.parse'], 'request': _MODULES['urllib.request'],
    'error': _MODULES['urllib.error']}
