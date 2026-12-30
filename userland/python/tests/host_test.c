// Host-side test for the SagamiOS Python subset interpreter.
// Builds with the host C compiler and runs script cases, comparing
// captured output with the expected text (same output CPython gives
// for these programs). Run via run-host-test.sh.
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../sagami_python.h"

static char captured[65536];
static int captured_len;
static const char* input_lines[16];
static int input_count;
static int input_index;
static FILE* open_files[32];

static void host_write(void* ctx, const char* text, int length) {
    (void)ctx;
    if (captured_len + length < (int)sizeof(captured)) {
        memcpy(captured + captured_len, text, length);
        captured_len += length;
        captured[captured_len] = '\0';
    }
    fwrite(text, 1, length, stdout);
}

static int host_read_line(void* ctx, char* buffer, int capacity) {
    (void)ctx;
    if (input_index >= input_count) return -1;
    const char* line = input_lines[input_index++];
    int length = (int)strlen(line);
    if (length >= capacity) length = capacity - 1;
    memcpy(buffer, line, length);
    buffer[length] = '\0';
    return length;
}

static int host_file_open(void* ctx, const char* path, int mode) {
    (void)ctx;
    const char* fopen_mode = mode == 1 ? "w" : mode == 2 ? "a" : "r";
    FILE* file = fopen(path, fopen_mode);
    if (file == NULL) return -1;
    for (int i = 0; i < 32; ++i) {
        if (open_files[i] == NULL) {
            open_files[i] = file;
            return i;
        }
    }
    fclose(file);
    return -1;
}
static int host_file_read(void* ctx, int handle, char* buffer, int capacity) {
    (void)ctx;
    if (handle < 0 || handle >= 32 || open_files[handle] == NULL) return -1;
    return (int)fread(buffer, 1, capacity, open_files[handle]);
}
static int host_file_write(void* ctx, int handle, const char* text, int length) {
    (void)ctx;
    if (handle < 0 || handle >= 32 || open_files[handle] == NULL) return -1;
    return (int)fwrite(text, 1, length, open_files[handle]);
}
static void host_file_close(void* ctx, int handle) {
    (void)ctx;
    if (handle >= 0 && handle < 32 && open_files[handle] != NULL) {
        fclose(open_files[handle]);
        open_files[handle] = NULL;
    }
}
static int host_poll_interrupt(void* ctx) {
    (void)ctx;
    return 0;
}
static double host_now(void* ctx) {
    (void)ctx;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}
static void host_sleep(void* ctx, int milliseconds) {
    (void)ctx;
    struct timespec ts;
    ts.tv_sec = milliseconds / 1000;
    ts.tv_nsec = (milliseconds % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}
static int host_list_dir(void* ctx, const char* path, char* buffer, int capacity) {
    (void)ctx;
    DIR* dir = opendir(path);
    if (dir == NULL) return -1;
    int pos = 0;
    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        int length = (int)strlen(entry->d_name);
        if (pos + length + 2 >= capacity) break;
        memcpy(buffer + pos, entry->d_name, length + 1);
        pos += length + 1;
    }
    buffer[pos] = '\0';
    closedir(dir);
    return 0;
}

static int host_file_remove(void* ctx, const char* path) {
    (void)ctx;
    return remove(path);
}
static int host_file_mkdir(void* ctx, const char* path) {
    (void)ctx;
    return mkdir(path, 0755);
}
static int host_file_rename(void* ctx, const char* old_path,
                            const char* new_path) {
    (void)ctx;
    return rename(old_path, new_path);
}
static int host_file_type(void* ctx, const char* path) {
    (void)ctx;
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return S_ISDIR(st.st_mode) ? 2 : 1;
}
static int host_wall_clock(void* ctx, int* fields) {
    (void)ctx;
    fields[0] = 2026; fields[1] = 12; fields[2] = 30;
    fields[3] = 14; fields[4] = 5; fields[5] = 9;
    return 0;
}

// Fake GUI window for tkinter cases: records the frame and replays
// queued pointer/key events.
static unsigned int gui_pixels[1280 * 800];
static struct PyGuiEvent gui_events[128];
static int gui_event_count;
static int gui_event_index;
static char gui_title[64];
static int gui_open_count;

static int host_gui_open(void* ctx, int width, int height, const char* title,
                         unsigned int** pixels) {
    (void)ctx;
    (void)width;
    (void)height;
    *pixels = gui_pixels;
    strncpy(gui_title, title, sizeof(gui_title) - 1);
    gui_open_count++;
    return 0;
}
static int host_gui_present(void* ctx) { (void)ctx; return 0; }
static void host_gui_set_title(void* ctx, const char* title) {
    (void)ctx;
    strncpy(gui_title, title, sizeof(gui_title) - 1);
}
static void host_gui_close(void* ctx) { (void)ctx; }
static int host_gui_poll(void* ctx, struct PyGuiEvent* event) {
    (void)ctx;
    if (gui_event_index >= gui_event_count) return 0;
    *event = gui_events[gui_event_index++];
    return 1;
}
static void gui_click(int x, int y) {
    gui_events[gui_event_count++] = (struct PyGuiEvent){3, 0, x, y, 1};
    gui_events[gui_event_count++] = (struct PyGuiEvent){3, 0, x, y, 0};
}
static void gui_key(int code) {
    gui_events[gui_event_count++] = (struct PyGuiEvent){1, code, 0, 0, 0};
}

static struct PyPlatform platform = {
    .ctx = NULL,
    .write_text = host_write,
    .read_line = host_read_line,
    .file_open = host_file_open,
    .file_read = host_file_read,
    .file_write = host_file_write,
    .file_close = host_file_close,
    .poll_interrupt = host_poll_interrupt,
    .now_seconds = host_now,
    .sleep_ms = host_sleep,
    .cwd = "/tmp",
    .list_dir = host_list_dir,
    .file_remove = host_file_remove,
    .file_mkdir = host_file_mkdir,
    .file_rename = host_file_rename,
    .file_type = host_file_type,
    .wall_clock = host_wall_clock,
    .gui_open = host_gui_open,
    .gui_present = host_gui_present,
    .gui_set_title = host_gui_set_title,
    .gui_close = host_gui_close,
    .gui_poll = host_gui_poll,
};

static int failures;
static int checks;

static void run_case(const char* name, const char* source, const char* expected) {
    captured_len = 0;
    captured[0] = '\0';
    input_index = 0;
    gui_event_index = 0;
    py_session_begin(&platform, "test.py", NULL, 0);
    printf("--- %s ---\n", name);
    int result = py_run_source(source, 0);
    checks++;
    if (result != 0) {
        printf("FAIL %s: interpreter returned %d\n", name, result);
        failures++;
        return;
    }
    if (strcmp(captured, expected) != 0) {
        printf("FAIL %s:\n  expected: [%s]\n  actual:   [%s]\n", name, expected,
               captured);
        failures++;
    } else {
        printf("ok %s\n", name);
    }
}

static void run_error_case(const char* name, const char* source,
                           const char* expected_fragment) {
    captured_len = 0;
    captured[0] = '\0';
    input_index = 0;
    py_session_begin(&platform, "test.py", NULL, 0);
    printf("--- %s ---\n", name);
    int result = py_run_source(source, 0);
    checks++;
    if (result == 0 || strstr(captured, expected_fragment) == NULL) {
        printf("FAIL %s: result=%d output=[%s], wanted fragment [%s]\n", name,
               result, captured, expected_fragment);
        failures++;
    } else {
        printf("ok %s\n", name);
    }
}

int main(void) {
    run_case("hello and arithmetic",
             "print('hello, sagami')\n"
             "x = 6\n"
             "y = 7\n"
             "print(x * y, x + y, y - x, y / x, y // x, y % x, x ** 2)\n"
             "print(1 + 2 * 3, (1 + 2) * 3, -2 ** 2, 2 ** 3 ** 2)\n"
             "print(10 / 4, 1 / 3, 0.1 + 0.2)\n",
             "hello, sagami\n"
             "42 13 1 1.1666666666666667 1 1 36\n"
             "7 9 -4 512\n"
             "2.5 0.3333333333333333 0.30000000000000004\n");

    run_case("variables and strings",
             "name = 'Sagami'\n"
             "print(name.upper(), name.lower(), len(name))\n"
             "print(name[0], name[-1], name[1:4], name[::-1])\n"
             "print('ab' * 3, 'a' + 'b', f'{name} OS {1 + 1}')\n"
             "words = 'the quick brown fox'.split()\n"
             "print(words, '-'.join(words))\n"
             "print('  pad  '.strip(), 'hello'.replace('l', 'L'))\n"
             "print('abc'.startswith('a'), 'x' in 'xyz', '%s=%d' % ('n', 5))\n"
             "print('{} and {1} and {who}'.format('a', 'b', who='c'))\n",
             "SAGAMI sagami 6\n"
             "S i aga imagaS\n"
             "ababab ab Sagami OS 2\n"
             "['the', 'quick', 'brown', 'fox'] the-quick-brown-fox\n"
             "pad heLLo\n"
             "True True n=5\n"
             "a and b and c\n");

    run_case("if for while",
             "total = 0\n"
             "for i in range(1, 11):\n"
             "    if i % 2 == 0:\n"
             "        total += i\n"
             "    elif i == 5:\n"
             "        total += 100\n"
             "    else:\n"
             "        pass\n"
             "print(total)\n"
             "n = 0\n"
             "while n < 5:\n"
             "    n += 1\n"
             "    if n == 3:\n"
             "        continue\n"
             "    print(n, end=' ')\n"
             "print()\n"
             "for ch in 'abc':\n"
             "    print(ch, end='.')\n"
             "print()\n",
             "130\n"
             "1 2 4 5 \n"
             "a.b.c.\n");

    run_case("functions and recursion",
             "def fib(n):\n"
             "    if n < 2:\n"
             "        return n\n"
             "    return fib(n - 1) + fib(n - 2)\n"
             "print([fib(i) for i in range(10)])\n"
             "def greet(name, greeting='hello'):\n"
             "    return f'{greeting}, {name}!'\n"
             "print(greet('world'), greet('os', greeting='hi'))\n"
             "def total(*args, **kwargs):\n"
             "    return sum(args) + kwargs.get('bonus', 0)\n"
             "print(total(1, 2, 3, bonus=10))\n"
             "square = lambda x: x * x\n"
             "print(square(9), list(map(square, [1, 2, 3])))\n"
             "counter = 0\n"
             "def bump():\n"
             "    global counter\n"
             "    counter += 1\n"
             "bump(); bump()\n"
             "print(counter)\n",
             "[0, 1, 1, 2, 3, 5, 8, 13, 21, 34]\n"
             "hello, world! hi, os!\n"
             "16\n"
             "81 [1, 4, 9]\n"
             "2\n");

    run_case("lists dicts sets tuples",
             "xs = [3, 1, 4, 1, 5]\n"
             "xs.append(9)\n"
             "xs.sort()\n"
             "print(xs, xs.pop(), len(xs), sum(xs), min(xs), max(xs))\n"
             "print([x * x for x in xs if x > 2])\n"
             "print(sorted(['bb', 'a', 'ccc'], key=len))\n"
             "d = {'a': 1, 'b': 2}\n"
             "d['c'] = 3\n"
             "print(d, d.get('z', -1), list(d.keys()))\n"
             "for k, v in d.items():\n"
             "    print(k, v)\n"
             "print({1, 2, 2, 3}, {1, 2} | {2, 3}, {1, 2} & {2, 3})\n"
             "a, b = 1, 2\n"
             "a, b = b, a\n"
             "print(a, b)\n"
             "print(list(enumerate('ab')), list(zip([1, 2], 'xy')))\n",
             "[1, 1, 3, 4, 5] 9 5 14 1 5\n"
             "[9, 16, 25]\n"
             "['a', 'bb', 'ccc']\n"
             "{'a': 1, 'b': 2, 'c': 3} -1 ['a', 'b', 'c']\n"
             "a 1\n"
             "b 2\n"
             "c 3\n"
             "{1, 2, 3} {1, 2, 3} {2}\n"
             "2 1\n"
             "[(0, 'a'), (1, 'b')] [(1, 'x'), (2, 'y')]\n");

    run_case("comparisons and logic",
             "print(1 < 2 < 3, 3 <= 3, 'a' < 'b', [1, 2] == [1, 2])\n"
             "print(True and False, True or False, not False)\n"
             "print(0 or 'fallback', 5 and 6, None is None)\n"
             "x = 10\n"
             "print('big' if x > 5 else 'small')\n"
             "print(5 in [1, 5], 'k' in {'k': 1}, 9 not in range(5))\n",
             "True True True True\n"
             "False True True\n"
             "fallback 6 True\n"
             "big\n"
             "True True True\n");

    run_case("try except and modules",
             "import math\n"
             "print(math.sqrt(144), math.floor(3.7), math.ceil(3.2), math.pi > 3.14)\n"
             "print(math.gcd(12, 18), math.factorial(5))\n"
             "from math import sqrt\n"
             "print(sqrt(2) > 1.41)\n"
             "try:\n"
             "    x = 1 / 0\n"
             "except ZeroDivisionError as e:\n"
             "    print('caught', e)\n"
             "finally:\n"
             "    print('finally')\n"
             "import sys\n"
             "print(sys.platform, sys.argv[0])\n"
             "import random\n"
             "random.seed(42)\n"
             "print(1 <= random.randint(1, 6) <= 6)\n",
             "12.0 3 4 True\n"
             "6 120\n"
             "True\n"
             "caught ZeroDivisionError: float division by zero\n"
             "finally\n"
             "sagamios test.py\n"
             "True\n");

    run_case("conversions and misc builtins",
             "print(int('42'), int('ff', 16), float('2.5'), str(99), bool(0))\n"
             "print(abs(-3), round(2.5), round(3.5), round(3.14159, 2))\n"
             "print(chr(65), ord('A'), hex(255), bin(5), oct(8))\n"
             "print(type(1), type('s'), isinstance(1, int), isinstance('s', (int, str)))\n"
             "print(divmod(17, 5), pow(2, 10), pow(2, 10, 100))\n"
             "print(any([0, 1]), all([1, 2]), repr('a\\nb'))\n"
             "print(format(3.14159, '.2f'), f'{255:04x}', f'{42:>5}')\n",
             "42 255 2.5 99 False\n"
             "3 2 4 3.14\n"
             "A 65 0xff 0b101 0o10\n"
             "<class 'int'> <class 'str'> True True\n"
             "(3, 2) 1024 24\n"
             "True True 'a\\nb'\n"
             "3.14 00ff    42\n");

    input_lines[0] = "Sagami";
    input_lines[1] = "21";
    input_count = 2;
    run_case("input",
             "name = input('name? ')\n"
             "age = int(input('age? '))\n"
             "print(name, age + 1)\n",
             "name? age? Sagami 22\n");
    input_count = 0;

    run_case("file io",
             "f = open('/tmp/sagami_python_host_test.txt', 'w')\n"
             "f.write('line one\\nline two\\n')\n"
             "f.close()\n"
             "with open('/tmp/sagami_python_host_test.txt') as f:\n"
             "    print(f.read())\n"
             "with open('/tmp/sagami_python_host_test.txt') as f:\n"
             "    for line in f:\n"
             "        print(line.strip().upper())\n",
             "line one\nline two\n"
             "\n"
             "LINE ONE\nLINE TWO\n");

    run_case("nested loops and break else",
             "for i in range(3):\n"
             "    for j in range(3):\n"
             "        if i == j:\n"
             "            print(i, j)\n"
             "for i in range(5):\n"
             "    if i == 10:\n"
             "        break\n"
             "else:\n"
             "    print('no break')\n"
             "grid = [[r * 3 + c for c in range(3)] for r in range(3)]\n"
             "print(grid)\n",
             "0 0\n1 1\n2 2\n"
             "no break\n"
             "[[0, 1, 2], [3, 4, 5], [6, 7, 8]]\n");

    // tkinter: click the button, type into the entry, quit via after.
    gui_event_count = 0;
    gui_click(200, 48);          // Increment button
    gui_click(200, 48);          // again
    gui_click(200, 95);          // entry (focus)
    gui_key(23);                 // 'm' (Key ordinal: A=11)
    gui_key(7);                  // Return
    run_case("tkinter counter",
             "import tkinter as tk\n"
             "root = tk.Tk()\n"
             "root.title('Counter')\n"
             "root.geometry('400x300')\n"
             "count = tk.IntVar(value=0)\n"
             "tk.Label(root, textvariable=count).pack(pady=10)\n"
             "def inc():\n"
             "    count.set(count.get() + 1)\n"
             "    print('count', count.get())\n"
             "tk.Button(root, text='Increment', command=inc).pack()\n"
             "entry = tk.Entry(root)\n"
             "entry.insert(0, 'hello')\n"
             "entry.pack(pady=10)\n"
             "def on_return(event):\n"
             "    print('entry', entry.get(), event.keysym)\n"
             "entry.bind('<Return>', on_return)\n"
             "root.after(50, root.destroy)\n"
             "root.mainloop()\n"
             "print('done')\n",
             "count 1\ncount 2\nentry hellom Return\ndone\n");

    gui_event_count = 0;
    run_case("tkinter grid and widgets",
             "from tkinter import *\n"
             "root = Tk()\n"
             "root.geometry('400x300')\n"
             "Label(root, text='Name').grid(row=0, column=0, sticky='e')\n"
             "e = Entry(root)\n"
             "e.grid(row=0, column=1)\n"
             "e.insert(END, 'sagami')\n"
             "flag = IntVar(value=1)\n"
             "Checkbutton(root, text='On', variable=flag).grid(row=1, column=1)\n"
             "lb = Listbox(root, height=3)\n"
             "for item in ['a', 'b', 'c']:\n"
             "    lb.insert(END, item)\n"
             "lb.selection_set(1)\n"
             "lb.grid(row=2, column=1)\n"
             "cv = Canvas(root, width=100, height=50, bg='white')\n"
             "cv.create_rectangle(5, 5, 50, 40, fill='blue')\n"
             "cv.create_oval(55, 5, 95, 40, fill='red')\n"
             "cv.grid(row=3, column=1)\n"
             "sc = Scale(root, from_=0, to=10)\n"
             "sc.set(7)\n"
             "sc.grid(row=4, column=1)\n"
             "print(e.get(), flag.get(), lb.get(lb.curselection()[0]), sc.get())\n"
             "root.after(20, root.destroy)\n"
             "root.mainloop()\n"
             "print('grid done')\n",
             "sagami 1 b 7.0\ngrid done\n");

    gui_event_count = 0;
    gui_click(320, 196); // dialog OK button (400x300 frame, centered)
    run_case("tkinter messagebox",
             "import tkinter as tk\n"
             "from tkinter import messagebox\n"
             "root = tk.Tk()\n"
             "root.geometry('400x300')\n"
             "tk.Label(root, text='hi').pack()\n"
             "print(messagebox.showinfo('Title', 'hello'))\n"
             "root.destroy()\n",
             "ok\n");

    run_case("classes and inheritance",
             "class Animal:\n"
             "    kingdom = 'Animalia'\n"
             "    count = 0\n"
             "    def __init__(self, name, legs=4):\n"
             "        self.name = name\n"
             "        self.legs = legs\n"
             "        Animal.count += 1\n"
             "    def speak(self):\n"
             "        return self.name + ' makes a sound'\n"
             "    def __str__(self):\n"
             "        return 'Animal(' + self.name + ')'\n"
             "    def __repr__(self):\n"
             "        return '<Animal ' + repr(self.name) + '>'\n"
             "    @staticmethod\n"
             "    def describe():\n"
             "        return 'static'\n"
             "    @classmethod\n"
             "    def make(cls, name):\n"
             "        return cls(name)\n"
             "    @property\n"
             "    def label(self):\n"
             "        return self.name.upper()\n"
             "    @label.setter\n"
             "    def label(self, value):\n"
             "        self.name = value.lower()\n"
             "class Dog(Animal):\n"
             "    def __init__(self, name, good=True):\n"
             "        super().__init__(name)\n"
             "        self.good = good\n"
             "    def speak(self):\n"
             "        return super().speak() + ' (woof)'\n"
             "a = Animal('cat')\n"
             "d = Dog('rex')\n"
             "print(a, repr(a), [a], a.speak(), d.speak())\n"
             "print(a.kingdom, Dog.kingdom, Animal.count, a.label)\n"
             "a.label = 'MOG'\n"
             "print(a.name, a.label)\n"
             "print(Animal.describe(), a.describe(), Animal.make('pig').name)\n"
             "print(Dog.make('pup').speak())\n"
             "print(isinstance(d, Animal), isinstance(a, Dog), type(d).__name__)\n"
             "print(issubclass(Dog, Animal), isinstance(a, object))\n"
             "d.legs = 3\n"
             "print(d.legs, hasattr(Animal, 'legs'), getattr(d, 'missing', 'fallback'))\n"
             "setattr(d, 'toy', 'ball')\n"
             "print(d.toy, vars(d))\n"
             "print([c.__name__ for c in Dog.__mro__])\n",
             "Animal(cat) <Animal 'cat'> [<Animal 'cat'>] cat makes a sound "
             "rex makes a sound (woof)\n"
             "Animalia Animalia 2 CAT\n"
             "mog MOG\n"
             "static static pig\n"
             "pup makes a sound (woof)\n"
             "True False Dog\n"
             "True True\n"
             "3 False fallback\n"
             "ball {'name': 'rex', 'legs': 3, 'good': True, 'toy': 'ball'}\n"
             "['Dog', 'Animal', 'object']\n");

    run_case("class dunder methods",
             "class Vec:\n"
             "    def __init__(self, x, y):\n"
             "        self.x = x\n"
             "        self.y = y\n"
             "    def __add__(self, other):\n"
             "        return Vec(self.x + other.x, self.y + other.y)\n"
             "    def __eq__(self, other):\n"
             "        if not isinstance(other, Vec):\n"
             "            return NotImplemented\n"
             "        return self.x == other.x and self.y == other.y\n"
             "    def __lt__(self, other):\n"
             "        return self.x + self.y < other.x + other.y\n"
             "    def __len__(self):\n"
             "        return 2\n"
             "    def __bool__(self):\n"
             "        return self.x != 0 or self.y != 0\n"
             "    def __getitem__(self, i):\n"
             "        return (self.x, self.y)[i]\n"
             "    def __iter__(self):\n"
             "        return iter([self.x, self.y])\n"
             "    def __repr__(self):\n"
             "        return 'Vec(%d, %d)' % (self.x, self.y)\n"
             "v = Vec(1, 2) + Vec(3, 4)\n"
             "print(v, v == Vec(4, 6), v != Vec(0, 0), Vec(1, 1) < v)\n"
             "print(len(v), bool(Vec(0, 0)), v[1], list(v), sum(v), 4 in v)\n"
             "class Counter:\n"
             "    def __init__(self):\n"
             "        self.n = 0\n"
             "    def __call__(self, step=1):\n"
             "        self.n += step\n"
             "        return self.n\n"
             "c = Counter()\n"
             "print(c(), c(5), callable(c))\n"
             "it = iter([10, 20])\n"
             "print(next(it), next(it), next(it, -1))\n",
             "Vec(4, 6) True True True\n"
             "2 False 6 [4, 6] 10 True\n"
             "1 6 True\n"
             "10 20 -1\n");

    run_case("multiple inheritance and super",
             "class A:\n"
             "    def who(self):\n"
             "        return 'A'\n"
             "class B(A):\n"
             "    def who(self):\n"
             "        return 'B>' + super().who()\n"
             "class C(A):\n"
             "    def who(self):\n"
             "        return 'C>' + super().who()\n"
             "class D(B, C):\n"
             "    pass\n"
             "print(D().who(), super(B, D()).who())\n"
             "print([c.__name__ for c in D.__mro__])\n"
             "class MyError(Exception):\n"
             "    pass\n"
             "try:\n"
             "    raise MyError('boom')\n"
             "except MyError as e:\n"
             "    print('caught', e)\n"
             "Dyn = type('Dyn', (A,), {'greet': lambda self: 'hi'})\n"
             "print(Dyn().greet(), Dyn().who(), isinstance(Dyn(), A))\n"
             "def deco(cls):\n"
             "    cls.decorated = True\n"
             "    return cls\n"
             "@deco\n"
             "class Plain:\n"
             "    pass\n"
             "print(Plain.decorated)\n",
             "B>C>A C>A\n"
             "['D', 'B', 'C', 'A', 'object']\n"
             "caught MyError: boom\n"
             "hi A True\n"
             "True\n");

    // tkinter subclass: the App instance is the root window. Click
    // the Increment button twice (same layout as the counter case).
    gui_event_count = 0;
    gui_click(200, 48);
    gui_click(200, 48);
    run_case("tkinter Tk subclass",
             "import tkinter as tk\n"
             "class App(tk.Tk):\n"
             "    def __init__(self):\n"
             "        super().__init__()\n"
             "        self.title('Counter App')\n"
             "        self.geometry('400x300')\n"
             "        self.count = tk.IntVar(value=0)\n"
             "        tk.Label(self, textvariable=self.count).pack(pady=10)\n"
             "        tk.Button(self, text='Increment',"
             " command=self.increment).pack()\n"
             "        tk.Button(self, text='Quit', command=self.destroy).pack()\n"
             "        self.after(50, self.finish)\n"
             "    def increment(self):\n"
             "        self.count.set(self.count.get() + 1)\n"
             "        print('count', self.count.get())\n"
             "    def finish(self):\n"
             "        print('title', self.title(), isinstance(self, tk.Tk),"
             " type(self).__name__)\n"
             "        self.destroy()\n"
             "app = App()\n"
             "print('created', app.title())\n"
             "app.mainloop()\n"
             "print('done')\n",
             "created Counter App\n"
             "count 1\ncount 2\n"
             "title Counter App True App\n"
             "done\n");

    gui_event_count = 0;
    run_case("tkinter Frame subclass",
             "import tkinter as tk\n"
             "class Panel(tk.Frame):\n"
             "    def __init__(self, parent, text):\n"
             "        super().__init__(parent, bg='white')\n"
             "        self.text = text\n"
             "        tk.Label(self, text=text).pack()\n"
             "    def describe(self):\n"
             "        return 'panel ' + self.text\n"
             "class App(tk.Tk):\n"
             "    def __init__(self):\n"
             "        tk.Tk.__init__(self)\n"
             "        self.title('Second')\n"
             "        self.geometry('400x300')\n"
             "        self.panel = Panel(self, 'hello')\n"
             "        self.panel.pack(fill='both', expand=True)\n"
             "        print(self.panel.describe(),"
             " isinstance(self.panel, tk.Frame))\n"
             "        self.after(30, self.destroy)\n"
             "App().mainloop()\n"
             "print('done')\n",
             "panel hello True\ndone\n");


    gui_event_count = 0;
    run_case("PyQt6 main window and signals",
             "import sys\n"
             "from PyQt6.QtCore import Qt, QTimer, pyqtSignal, QObject\n"
             "from PyQt6.QtWidgets import (QApplication, QMainWindow, QWidget,\n"
             "    QVBoxLayout, QHBoxLayout, QLabel, QPushButton, QLineEdit,\n"
             "    QCheckBox, QListWidget, QComboBox, QSpinBox, QSlider,\n"
             "    QProgressBar, QMessageBox)\n"
             "class Counter(QObject):\n"
             "    changed = pyqtSignal(int)\n"
             "    def __init__(self):\n"
             "        super().__init__()\n"
             "        self.value = 0\n"
             "    def bump(self):\n"
             "        self.value += 1\n"
             "        self.changed.emit(self.value)\n"
             "app = QApplication(sys.argv)\n"
             "window = QMainWindow()\n"
             "window.setWindowTitle('PyQt Counter')\n"
             "window.resize(480, 360)\n"
             "central = QWidget(window)\n"
             "layout = QVBoxLayout(central)\n"
             "label = QLabel('Count: 0', central)\n"
             "label.setAlignment(Qt.AlignmentFlag.AlignCenter)\n"
             "layout.addWidget(label)\n"
             "edit = QLineEdit('sagami', central)\n"
             "layout.addWidget(edit)\n"
             "counter = Counter()\n"
             "counter.changed.connect(lambda v: label.setText('Count: %d' % v))\n"
             "button = QPushButton('Increment', central)\n"
             "button.clicked.connect(counter.bump)\n"
             "layout.addWidget(button)\n"
             "check = QCheckBox('Enabled', central)\n"
             "check.setChecked(True)\n"
             "layout.addWidget(check)\n"
             "items = QListWidget(central)\n"
             "items.addItems(['alpha', 'beta'])\n"
             "items.setCurrentRow(1)\n"
             "layout.addWidget(items)\n"
             "combo = QComboBox(central)\n"
             "combo.addItems(['one', 'two'])\n"
             "combo.setCurrentIndex(1)\n"
             "layout.addWidget(combo)\n"
             "spin = QSpinBox(central)\n"
             "spin.setRange(0, 10)\n"
             "spin.setValue(7)\n"
             "layout.addWidget(spin)\n"
             "bar = QProgressBar(central)\n"
             "bar.setValue(40)\n"
             "layout.addWidget(bar)\n"
             "window.setCentralWidget(central)\n"
             "window.menuBar().addMenu('File').addAction('Quit', app.quit)\n"
             "window.statusBar().showMessage('ready')\n"
             "window.show()\n"
             "button.click()\n"
             "button.click()\n"
             "print(label.text(), edit.text(), check.isChecked())\n"
             "print(items.currentItem().text(), combo.currentText(), spin.value(), bar.value())\n"
             "print(window.windowTitle(), QMessageBox.StandardButton.Ok == 1024)\n"
             "QTimer.singleShot(30, app.quit)\n"
             "print('exec', app.exec())\n",
             "Count: 2 sagami True\n"
             "beta two 7 40\n"
             "PyQt Counter True\n"
             "exec 0\n");

    gui_event_count = 0;
    run_case("PyQt button states",
             "import sys\n"
             "from PyQt6.QtWidgets import (QApplication, QWidget,\n"
             "    QVBoxLayout, QPushButton, QToolButton)\n"
             "app = QApplication(sys.argv)\n"
             "window = QWidget()\n"
             "layout = QVBoxLayout(window)\n"
             "button = QPushButton('Push', window)\n"
             "button.setCheckable(True)\n"
             "button.setDefault(True)\n"
             "layout.addWidget(button)\n"
             "tool = QToolButton(window)\n"
             "tool.setText('Tool')\n"
             "layout.addWidget(tool)\n"
             "window.show()\n"
             "print(button.isDefault(), tool.isFlat(), button.isChecked())\n"
             "button.click()\n"
             "print(button.isChecked())\n"
             "button.setDown(True)\n"
             "print(button.isDown())\n"
             "button.setEnabled(False)\n"
             "print(button.isEnabled())\n"
             "hint = button.sizeHint()\n"
             "print(hint.width(), hint.height())\n",
             "True True False\n"
             "True\n"
             "True\n"
             "False\n"
             "80 25\n");

    gui_event_count = 0;
    run_case("PyQt5 imports enums and dialog",
             "import sys\n"
             "from PyQt5.QtCore import Qt, QTimer, PYQT_VERSION_STR\n"
             "from PyQt5.QtWidgets import *\n"
             "app = QApplication(sys.argv)\n"
             "window = QWidget()\n"
             "window.setWindowTitle('PyQt5')\n"
             "layout = QGridLayout(window)\n"
             "layout.addWidget(QLabel('Name'), 0, 0)\n"
             "edit = QLineEdit('qt5')\n"
             "layout.addWidget(edit, 0, 1)\n"
             "form = QFormLayout()\n"
             "form.addRow('City', QLineEdit('Sagami'))\n"
             "layout.addLayout(form, 1, 0, 1, 2)\n"
             "table = QTableWidget(1, 2)\n"
             "table.setHorizontalHeaderLabels(['A', 'B'])\n"
             "table.setItem(0, 0, QTableWidgetItem('cell'))\n"
             "layout.addWidget(table, 2, 0, 1, 2)\n"
             "tabs = QTabWidget()\n"
             "tabs.addTab(QLabel('first'), 'One')\n"
             "tabs.addTab(QLabel('second'), 'Two')\n"
             "tabs.setCurrentIndex(1)\n"
             "layout.addWidget(tabs, 3, 0, 1, 2)\n"
             "window.show()\n"
             "print(PYQT_VERSION_STR, Qt.AlignCenter == 132, edit.text())\n"
             "print(table.item(0, 0).text(), tabs.currentIndex(), tabs.tabText(1))\n"
             "dialog = QDialog(window)\n"
             "dialog.setWindowTitle('Dialog')\n"
             "QTimer.singleShot(30, dialog.accept)\n"
             "print('dialog', dialog.exec())\n"
             "QTimer.singleShot(30, app.quit)\n"
             "print('exec_', app.exec_())\n",
             "5.15.0 True qt5\n"
             "cell 1 Two\n"
             "dialog 1\n"
             "exec_ 0\n");

    run_case("os mutation and wall clock",
             "import os, time\n"
             "f = open('/tmp/sagami-host-test.txt', 'w')\n"
             "f.write('x')\n"
             "f.close()\n"
             "os.rename('/tmp/sagami-host-test.txt',"
             " '/tmp/sagami-host-test2.txt')\n"
             "print(os.path.exists('/tmp/sagami-host-test2.txt'))\n"
             "os.remove('/tmp/sagami-host-test2.txt')\n"
             "print(os.path.exists('/tmp/sagami-host-test2.txt'))\n"
             "print(time.strftime('%Y-%m-%d %H:%M:%S'))\n"
             "print(time.localtime()[:6])\n"
             "print(os.path.isdir('/tmp'), os.path.isfile('/tmp'))\n",
             "True\nFalse\n2026-12-30 14:05:09\n"
             "(2026, 12, 30, 14, 5, 9)\nTrue False\n");


    run_case("stdlib shim modules",
             "import json, re, hashlib, base64\n"
             "from collections import Counter, deque\n"
             "from itertools import permutations, accumulate\n"
             "from datetime import date, timedelta\n"
             "from pathlib import Path\n"
             "import urllib.parse\n"
             "print(json.dumps({'a': [1, 2]}, sort_keys=True))\n"
             "print(json.loads('{\"x\": true}')['x'])\n"
             "print(re.findall(r'\\d+', 'a12b3'))\n"
             "print(Counter('banana').most_common(1))\n"
             "print(list(accumulate([1, 2, 3])))\n"
             "print((date(2026, 12, 30) + timedelta(days=2)).isoformat())\n"
             "print(Path('/tmp/x.txt').suffix, Path('/tmp') / 'y')\n"
             "print(urllib.parse.quote('a b'), hashlib.sha256('abc').hexdigest()[:8])\n"
             "print(base64.b64encode('hi'))\n",
             "{\"a\": [1, 2]}\nTrue\n['12', '3']\n[('a', 3)]\n"
             "[1, 3, 6]\n2027-01-01\n.txt /tmp/y\n"
             "a%20b ba7816bf\naGk=\n");

    gui_event_count = 0;
    run_case("PyQt stylesheet selectors",
             "import sys\n"
             "from PyQt6.QtWidgets import QApplication, QWidget, QPushButton\n"
             "app = QApplication(sys.argv)\n"
             "app.setStyleSheet('QPushButton { color: #111111; }'\n"
             "                 'QPushButton#ok:hover { color: #222222; }')\n"
             "window = QWidget()\n"
             "button = QPushButton('OK', window)\n"
             "button.setObjectName('ok')\n"
             "print(button._style_props.get('color'))\n"
             "button.setStyleSheet('background-color: #333333;'\n"
             "                      ' border-radius: 6px; padding: 4px')\n"
             "print(button._style_props.get('background-color'),\n"
             "      button._style_props.get('border-radius'))\n",
             "#111111\n#333333 6px\n");

    gui_event_count = 0;
    run_case("pygame and customtkinter shims",
             "import pygame\n"
             "pygame.init()\n"
             "screen = pygame.display.set_mode((320, 240))\n"
             "screen.fill((10, 20, 30))\n"
             "pygame.draw.rect(screen, (255, 0, 0), (10, 10, 50, 30))\n"
             "pygame.event.post(pygame.event.Event(pygame.KEYDOWN, key=pygame.K_a))\n"
             "events = pygame.event.get()\n"
             "print(len(events), events[0].type == pygame.KEYDOWN)\n"
             "pygame.display.flip()\n"
             "pygame.quit()\n"
             "import customtkinter as ctk\n"
             "root = ctk.CTk()\n"
             "label = ctk.CTkLabel(root, text='hi')\n"
             "label.pack()\n"
             "root.update()\n"
             "print(label.cget('text'))\n"
             "root.destroy()\n",
             "1 True\nhi\n");

    run_case("except OSError catches FileNotFoundError",
             "try:\n"
             "    open('/tmp/sagami-no-such-file-xyz.txt')\n"
             "except OSError:\n"
             "    print('caught')\n",
             "caught\n");

    run_error_case("name error", "print(undefined_name)\n",
                   "NameError: name 'undefined_name' is not defined");
    run_error_case("index error", "xs = [1]\nprint(xs[5])\n",
                   "IndexError: index out of range");
    run_error_case("key error", "d = {}\nprint(d['x'])\n", "KeyError: 'x'");
    run_error_case("type error", "print(1 + 'a')\n", "TypeError");
    run_error_case("syntax error", "def broken(:\n", "SyntaxError");
    run_error_case("attribute error",
                   "class Foo:\n    pass\nprint(Foo().missing)\n",
                   "AttributeError: 'Foo' object has no attribute 'missing'");
    run_error_case("class takes no arguments",
                   "class Foo:\n    pass\nFoo(1)\n",
                   "TypeError: Foo() takes no arguments");
    run_error_case("module not found", "import nonexistent_module_xyz\n",
                   "ModuleNotFoundError");

    // REPL echo behaviour.
    captured_len = 0;
    captured[0] = '\0';
    py_session_begin(&platform, "", NULL, 0);
    printf("--- repl echo ---\n");
    checks++;
    int repl_result = py_run_source("1 + 2\nx = 5\nx * 3\nprint(x)\nNone\n", 1);
    if (repl_result != 0 || strcmp(captured, "3\n15\n5\n") != 0) {
        printf("FAIL repl echo: result=%d output=[%s]\n", repl_result, captured);
        failures++;
    } else {
        printf("ok repl echo\n");
    }

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
