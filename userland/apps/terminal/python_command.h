#pragma once
// `python` shell command: bridges the Python subset interpreter in
// userland/python/ to the terminal (stdin/stdout, ramfs files, cwd).
// Included after commands.h so print/resolve_path/read_whole_file and
// current_directory are available.

#include "../../lib/sagami_window.h"
#include "../../python/sagami_python.h"
#include "sagami/python_apps.h"

// Characters consumed while polling for Ctrl-C are replayed to the
// next read_line call instead of being lost.
static char python_pending[64];
static int python_pending_count;

static void python_write(void* ctx, const char* text, int length) {
    (void)ctx;
    printn(text, length);
}

static int python_read_char(void) {
    if (python_pending_count > 0) {
        char c = python_pending[0];
        for (int i = 1; i < python_pending_count; ++i) {
            python_pending[i - 1] = python_pending[i];
        }
        python_pending_count--;
        return (unsigned char)c;
    }
    char c;
    while (sagami_read(0, &c, 1) <= 0) {
        sagami_yield();
    }
    return (unsigned char)c;
}

static int python_read_line(void* ctx, char* buffer, int capacity) {
    (void)ctx;
    int length = 0;
    int esc_state = 0;
    while (1) {
        int c = python_read_char();
        if (esc_state == 1) {
            esc_state = c == '[' ? 2 : 0;
            continue;
        }
        if (esc_state == 2) {
            esc_state = 0;
            continue;
        }
        if (c == 0x1B) {
            esc_state = 1;
        } else if (c == '\n' || c == '\r') {
            print("\n");
            buffer[length] = '\0';
            return length;
        } else if (c == 4) { // Ctrl-D
            if (length == 0) return -1;
        } else if (c == 3) { // Ctrl-C abandons the line
            print("^C\n");
            buffer[0] = '\0';
            return 0;
        } else if (c == '\b' || c == 127) {
            if (length > 0) {
                length--;
                print("\b \b");
            }
        } else if (c == '\t') {
            // Indentation with spaces keeps the lexer simple.
            for (int i = 0; i < 4 && length + 1 < capacity; ++i) {
                buffer[length++] = ' ';
                print(" ");
            }
        } else if (c >= ' ' && c <= '~') {
            if (length + 1 < capacity) {
                buffer[length++] = (char)c;
                char ch = (char)c;
                printn(&ch, 1);
            }
        }
    }
}

static int python_file_open(void* ctx, const char* path, int mode) {
    (void)ctx;
    char resolved[128];
    resolve_path(path, resolved, sizeof(resolved));
    int flags = mode == 1 ? (0100 | 01000) : mode == 2 ? (0100 | 02000) : 0;
    return sagami_open(resolved, flags);
}

static int python_file_read(void* ctx, int handle, char* buffer, int capacity) {
    (void)ctx;
    // The kernel rejects single reads/writes over 4096 bytes.
    if (capacity > 2048) capacity = 2048;
    return sagami_read(handle, buffer, capacity);
}

static int python_file_write(void* ctx, int handle, const char* text, int length) {
    (void)ctx;
    int total = 0;
    while (total < length) {
        int chunk = length - total > 2048 ? 2048 : length - total;
        int written = sagami_write(handle, text + total, chunk);
        if (written <= 0) return total > 0 ? total : written;
        total += written;
    }
    return total;
}

static void python_file_close(void* ctx, int handle) {
    (void)ctx;
    sagami_close(handle);
}

static int python_poll_interrupt(void* ctx) {
    (void)ctx;
    char c;
    int count = sagami_read(0, &c, 1);
    if (count <= 0) return 0;
    if (c == 3) {
        print("^C\n");
        return 1;
    }
    if (python_pending_count < (int)sizeof(python_pending)) {
        python_pending[python_pending_count++] = c;
    }
    return 0;
}

static double python_now_seconds(void* ctx) {
    (void)ctx;
    return (double)sagami_clock_ms() / 1000.0;
}

static void python_sleep_ms(void* ctx, int milliseconds) {
    (void)ctx;
    if (milliseconds > 0) sagami_sleep(milliseconds);
}

static int python_file_remove(void* ctx, const char* path) {
    (void)ctx;
    char resolved[128];
    resolve_path(path, resolved, sizeof(resolved));
    return sagami_unlink(resolved);
}

static int python_file_mkdir(void* ctx, const char* path) {
    (void)ctx;
    char resolved[128];
    resolve_path(path, resolved, sizeof(resolved));
    return sagami_mkdir(resolved);
}

static int python_file_rename(void* ctx, const char* old_path,
                              const char* new_path) {
    (void)ctx;
    char resolved_old[128];
    char resolved_new[128];
    resolve_path(old_path, resolved_old, sizeof(resolved_old));
    resolve_path(new_path, resolved_new, sizeof(resolved_new));
    return sagami_rename(resolved_old, resolved_new);
}

static int python_file_type(void* ctx, const char* path) {
    (void)ctx;
    char resolved[128];
    resolve_path(path, resolved, sizeof(resolved));
    struct sagami_stat st;
    if (sagami_stat(resolved, &st) < 0) return 0;
    return st.type == 2 ? 2 : 1;
}

static int python_wall_clock(void* ctx, int* fields) {
    (void)ctx;
    struct sagami_system_info info;
    sagami_system_info(&info);
    if (info.year == 0) return -1;
    fields[0] = (int)info.year;
    fields[1] = (int)info.month;
    fields[2] = (int)info.day;
    fields[3] = (int)info.hour;
    fields[4] = (int)info.minute;
    fields[5] = (int)info.second;
    return 0;
}

static int python_list_dir(void* ctx, const char* path, char* buffer, int capacity) {
    (void)ctx;
    char resolved[128];
    resolve_path(path, resolved, sizeof(resolved));
    int pos = 0;
    struct sagami_dir_entry entry;
    int found = 0;
    for (int i = 0; i < 128; ++i) {
        if (sagami_readdir(resolved, i, &entry) < 0) break;
        found = 1;
        int length = strlen_s(entry.name);
        if (pos + length + 2 >= capacity) break;
        for (int k = 0; k <= length; ++k) buffer[pos++] = entry.name[k];
    }
    if (!found) {
        // Distinguish an empty directory from a missing one.
        struct sagami_stat st;
        if (sagami_stat(resolved, &st) < 0 || st.type != 2) return -1;
    }
    if (pos < capacity) buffer[pos] = '\0';
    return 0;
}

// GUI window backing the tkinter module: one client window presented
// through the desktop compositor (see userland/lib/sagami_window.h).
static sagami_window_t python_window;
static int python_window_open;

static int python_gui_open(void* ctx, int width, int height,
                           const char* title, unsigned int** pixels) {
    (void)ctx;
    if (python_window_open) {
        sagami_window_close(&python_window);
        python_window_open = 0;
    }
    if (sagami_window_open(&python_window, (unsigned int)width,
                           (unsigned int)height, title) != 0) {
        return -1;
    }
    python_window_open = 1;
    *pixels = python_window.pixels;
    return 0;
}

static int python_gui_present(void* ctx) {
    (void)ctx;
    if (!python_window_open) return -1;
    return sagami_window_present(&python_window);
}

static void python_gui_set_title(void* ctx, const char* title) {
    (void)ctx;
    if (python_window_open) sagami_window_set_title(&python_window, title);
}

static void python_gui_close(void* ctx) {
    (void)ctx;
    if (python_window_open) {
        sagami_window_close(&python_window);
        python_window_open = 0;
    }
}

static int python_gui_poll(void* ctx, struct PyGuiEvent* event) {
    (void)ctx;
    if (!python_window_open) return 0;
    struct sagami_window_event record;
    if (!sagami_window_poll_event(&python_window, &record)) return 0;
    event->type = (int)record.type;
    event->code = record.code;
    event->x = record.x;
    event->y = record.y;
    event->buttons = (int)record.buttons;
    return 1;
}

static struct PyPlatform python_platform = {
    .ctx = (void*)0,
    .write_text = python_write,
    .read_line = python_read_line,
    .file_open = python_file_open,
    .file_read = python_file_read,
    .file_write = python_file_write,
    .file_close = python_file_close,
    .poll_interrupt = python_poll_interrupt,
    .now_seconds = python_now_seconds,
    .sleep_ms = python_sleep_ms,
    .cwd = (const char*)0, // set from current_directory per invocation
    .list_dir = python_list_dir,
    .file_remove = python_file_remove,
    .file_mkdir = python_file_mkdir,
    .file_rename = python_file_rename,
    .file_type = python_file_type,
    .wall_clock = python_wall_clock,
    .gui_open = python_gui_open,
    .gui_present = python_gui_present,
    .gui_set_title = python_gui_set_title,
    .gui_close = python_gui_close,
    .gui_poll = python_gui_poll,
};

static const char* const python_demo_source =
    "print('hello from python on SagamiOS')\n"
    "total = 0\n"
    "for i in range(1, 11):\n"
    "    total += i\n"
    "print('sum 1..10 =', total)\n"
    "def fib(n):\n"
    "    return n if n < 2 else fib(n - 1) + fib(n - 2)\n"
    "print('fib:', [fib(i) for i in range(10)])\n"
    "words = 'sagami os python'.split()\n"
    "print([w.upper() for w in words])\n"
    "counts = {}\n"
    "for ch in 'banana':\n"
    "    counts[ch] = counts.get(ch, 0) + 1\n"
    "print(counts)\n"
    "n = 0\n"
    "while n < 5:\n"
    "    n += 1\n"
    "    if n % 2 == 0:\n"
    "        print(n, 'is even')\n";

static const char* const python_gui_demo_source =
    "import tkinter as tk\n"
    "from tkinter import messagebox\n"
    "class App(tk.Tk):\n"
    "    def __init__(self):\n"
    "        super().__init__()\n"
    "        self.title('Python GUI Demo')\n"
    "        self.geometry('460x400')\n"
    "        self.count = tk.IntVar(value=0)\n"
    "        self.name = tk.StringVar(value='SagamiOS')\n"
    "        menu = tk.Menu(self)\n"
    "        file_menu = tk.Menu(menu, tearoff=0)\n"
    "        file_menu.add_command(label='About', command=self.about)\n"
    "        file_menu.add_separator()\n"
    "        file_menu.add_command(label='Quit', command=self.destroy)\n"
    "        menu.add_cascade(label='File', menu=file_menu)\n"
    "        self.config(menu=menu)\n"
    "        tk.Label(self, text='tkinter on SagamiOS', font=('TkDefaultFont', 14)).pack(pady=12)\n"
    "        tk.Label(self, textvariable=self.count).pack()\n"
    "        tk.Button(self, text='Increment', command=self.increment, width=18).pack(pady=6)\n"
    "        tk.Entry(self, textvariable=self.name, width=24).pack(pady=6)\n"
    "        tk.Button(self, text='Greet', command=self.greet, width=18).pack(pady=6)\n"
    "        tk.Button(self, text='Open Window', command=self.open_window, width=18).pack(pady=6)\n"
    "        canvas = tk.Canvas(self, width=220, height=70, bg='white')\n"
    "        canvas.pack(pady=8)\n"
    "        canvas.create_polygon(10, 60, 50, 10, 90, 60, fill='blue', outline='navy')\n"
    "        canvas.create_oval(110, 10, 170, 60, fill='red', outline='maroon')\n"
    "        canvas.create_line(180, 60, 215, 15, fill='green', width=3)\n"
    "        tk.Button(self, text='Quit', command=self.destroy, width=18).pack(pady=6)\n"
    "    def increment(self):\n"
    "        self.count.set(self.count.get() + 1)\n"
    "    def greet(self):\n"
    "        messagebox.showinfo('Hello', 'Hello, ' + self.name.get() + '!')\n"
    "    def about(self):\n"
    "        messagebox.showinfo('About', 'class App(tk.Tk) on SagamiOS')\n"
    "    def open_window(self):\n"
    "        win = tk.Toplevel(self)\n"
    "        win.title('Toplevel')\n"
    "        win.geometry('240x140+120+90')\n"
    "        tk.Label(win, text='A real Toplevel window').pack(pady=16)\n"
    "        tk.Button(win, text='Close', command=win.destroy, width=14).pack()\n"
    "app = App()\n"
    "app.mainloop()\n";

// The user stack is only a few pages, far too small for a recursive
// tree-walking interpreter, so Python runs on its own static stack.
// The job description travels through globals because the trampoline
// calls a plain void function.
static unsigned char python_stack[512 * 1024] __attribute__((aligned(16)));
static int python_job_kind; // 0 REPL, 1 run source
static const char* python_job_source;
static const char* python_job_argv0;
static const char* const* python_job_extra_argv;
static int python_job_extra_argc;

static void python_job_run(void) {
    py_session_begin(&python_platform, python_job_argv0,
                     python_job_extra_argv, python_job_extra_argc);
    if (python_job_kind == 0) {
        py_run_repl(&python_platform);
    } else {
        py_run_source(python_job_source, 0);
    }
}

__attribute__((naked)) static void python_switch_stack(
    void (*fn)(void) __attribute__((unused)),
    void* stack_top __attribute__((unused))) {
    __asm__ volatile(
        "push %rbp\n"
        "push %rbx\n"
        "push %r12\n"
        "push %r13\n"
        "push %r14\n"
        "push %r15\n"
        "mov %rsp, %rax\n"
        "mov %rsi, %rsp\n"
        "push %rax\n"
        "sub $8, %rsp\n"
        "call *%rdi\n"
        "add $8, %rsp\n"
        "pop %rax\n"
        "mov %rax, %rsp\n"
        "pop %r15\n"
        "pop %r14\n"
        "pop %r13\n"
        "pop %r12\n"
        "pop %rbx\n"
        "pop %rbp\n"
        "ret\n");
}

static void python_run_job(int kind, const char* source, const char* argv0,
                           const char* const* extra_argv, int extra_argc) {
    python_job_kind = kind;
    python_job_source = source;
    python_job_argv0 = argv0;
    python_job_extra_argv = extra_argv;
    python_job_extra_argc = extra_argc;
    python_switch_stack(python_job_run,
                        python_stack + sizeof(python_stack));
}

static void command_python_usage(void) {
    print("usage: python                interactive REPL (exit() to leave)\n");
    print("       python script.py      run a script (e.g. /tmp/hello.py)\n");
    print("       python -c \"code\"      run a one-liner\n");
    print("       python --demo         run the built-in demo\n");
    print("       python --gui-demo     run the tkinter GUI demo\n");
    print("       python --pyqt-demo    run the PyQt GUI demo\n");
    print("       python --apps         list bundled tkinter apps\n");
    print("       python --app NAME     run a bundled app (notepad,\n");
    print("                             calculator, todo, clock, files)\n");
    print("       python --version      show version\n");
}

static void command_python(const char* args) {
    python_platform.cwd = current_directory;
    python_pending_count = 0;
    args = skip_spaces(args);

    if (*args == '\0') {
        python_run_job(0, (const char*)0, "", (const char* const*)0, 0);
        return;
    }
    if (streq(args, "--version") || streq(args, "-V")) {
        print("Python " SAGAMI_PYTHON_VERSION "\n");
        return;
    }
    if (streq(args, "--help") || streq(args, "-h")) {
        command_python_usage();
        return;
    }
    if (streq(args, "--gui-demo")) {
        python_run_job(1, python_gui_demo_source, "<gui-demo>",
                       (const char* const*)0, 0);
        return;
    }
    if (streq(args, "--pyqt-demo")) {
        for (int i = 0; i < sagami_python_app_count; ++i) {
            if (streq("pyqt", sagami_python_apps[i].name)) {
                python_run_job(1, sagami_python_apps[i].source,
                               sagami_python_apps[i].name,
                               (const char* const*)0, 0);
                return;
            }
        }
        return;
    }
    if (streq(args, "--apps")) {
        print("bundled tkinter apps (python --app NAME):\n");
        for (int i = 0; i < sagami_python_app_count; ++i) {
            print("  ");
            print(sagami_python_apps[i].name);
            print("  ");
            print(sagami_python_apps[i].label);
            print("\n");
        }
        return;
    }
    if (starts_with(args, "--app ") || streq(args, "--app")) {
        const char* name = skip_spaces(args + 5);
        for (int i = 0; i < sagami_python_app_count; ++i) {
            if (streq(name, sagami_python_apps[i].name)) {
                python_run_job(1, sagami_python_apps[i].source,
                               sagami_python_apps[i].name,
                               (const char* const*)0, 0);
                return;
            }
        }
        print("python: unknown app '");
        print(name);
        print("' (try python --apps)\n");
        return;
    }
    if (streq(args, "--demo")) {
        python_run_job(1, python_demo_source, "<demo>",
                       (const char* const*)0, 0);
        return;
    }
    if (starts_with(args, "-c ") || streq(args, "-c")) {
        const char* code = skip_spaces(args + 2);
        static char code_buffer[512];
        copy_text(code_buffer, code, sizeof(code_buffer));
        int length = strlen_s(code_buffer);
        if (length >= 2 &&
            ((code_buffer[0] == '"' && code_buffer[length - 1] == '"') ||
             (code_buffer[0] == '\'' && code_buffer[length - 1] == '\''))) {
            code_buffer[length - 1] = '\0';
            python_run_job(1, code_buffer + 1, "", (const char* const*)0, 0);
        } else {
            python_run_job(1, code_buffer, "", (const char* const*)0, 0);
        }
        return;
    }
    if (args[0] == '-') {
        print("python: unknown option\n");
        command_python_usage();
        return;
    }

    // python script.py [args...]
    char script[64];
    int i = 0;
    while (args[i] != '\0' && args[i] != ' ' && i + 1 < (int)sizeof(script)) {
        script[i] = args[i];
        ++i;
    }
    script[i] = '\0';
    static char extra_storage[8][64];
    const char* extra_argv[8];
    int extra_argc = 0;
    const char* rest = skip_spaces(args + i);
    while (*rest != '\0' && extra_argc < 8) {
        int j = 0;
        while (rest[j] != '\0' && rest[j] != ' ' && j + 1 < 64) {
            extra_storage[extra_argc][j] = rest[j];
            ++j;
        }
        extra_storage[extra_argc][j] = '\0';
        extra_argv[extra_argc] = extra_storage[extra_argc];
        extra_argc++;
        rest = skip_spaces(rest + j);
    }

    char path[128];
    resolve_path(script, path, sizeof(path));
    static char source[32768];
    // Read in chunks: the kernel rejects single reads over 4096 bytes,
    // which would make a large-capacity read look like an empty file.
    int length = -1;
    int fd = sagami_open(path, 0);
    if (fd >= 0) {
        length = 0;
        while (length < (int)sizeof(source) - 1) {
            int want = (int)sizeof(source) - 1 - length;
            if (want > 2048) want = 2048;
            int count = sagami_read(fd, source + length, want);
            if (count <= 0) break;
            length += count;
        }
        sagami_close(fd);
        source[length] = '\0';
    }
    if (length < 0) {
        print("python: can't open file '");
        print(script);
        print("': No such file or directory\n");
        return;
    }
    python_run_job(1, source, script, extra_argv, extra_argc);
}
