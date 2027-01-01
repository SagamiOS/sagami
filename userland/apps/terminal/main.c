#include "sagami_syscalls.h"

__attribute__((noinline)) static int strlen_s(const char* s) {
    const volatile char* p = (const volatile char*)s;
    int len = 0;
    while (p[len] != '\0') {
        len++;
    }
    return len;
}

static void print(const char* s) {
    sagami_write(1, s, strlen_s(s));
}

static void printn(const char* s, int length) {
    sagami_write(1, s, length);
}

static void print_spaces(int count) {
    while (count-- > 0) {
        print(" ");
    }
}

static char current_directory[32] = "/";

static void print_uint(unsigned int value) {
    char digits[11];
    int count = 0;
    if (value == 0) {
        print("0");
        return;
    }
    while (value > 0 && count < (int)sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while (count > 0) {
        char c = digits[--count];
        printn(&c, 1);
    }
}

static int streq(const char* a, const char* b) {
    int i = 0;
    while (a[i] == b[i]) {
        if (a[i] == '\0') {
            return 1;
        }
        i++;
    }
    return 0;
}

static int starts_with(const char* text, const char* prefix) {
    int i = 0;
    while (prefix[i] != '\0') {
        if (text[i] != prefix[i]) {
            return 0;
        }
        i++;
    }
    return 1;
}

static void copy_text(char* dst, const char* src, int capacity) {
    int i = 0;
    while (i < capacity - 1 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static const char* skip_spaces(const char* s) {
    while (*s == ' ') {
        s++;
    }
    return s;
}

static void resolve_path(const char* input, char* out, int capacity) {
    input = skip_spaces(input);
    if (*input == '\0') {
        copy_text(out, current_directory, capacity);
        return;
    }
    if (*input == '/') {
        copy_text(out, input, capacity);
        return;
    }
    if (streq(current_directory, "/")) {
        copy_text(out, "/", capacity);
        int len = strlen_s(out);
        int i = 0;
        while (len + 1 < capacity && input[i] != '\0') {
            out[len++] = input[i++];
        }
        out[len] = '\0';
        return;
    }

    copy_text(out, current_directory, capacity);
    int len = strlen_s(out);
    if (len + 1 < capacity) {
        out[len++] = '/';
    }
    int i = 0;
    while (len + 1 < capacity && input[i] != '\0') {
        out[len++] = input[i++];
    }
    out[len] = '\0';
}

static void replace_input(char* input, int* input_len, const char* text) {
    while (*input_len > 0) {
        print("\b");
        (*input_len)--;
    }

    copy_text(input, text, 128);
    *input_len = strlen_s(input);
    print(input);
}

enum EditorKey {
    EditorKeyNone = 0,
    EditorKeyUp = 1000,
    EditorKeyDown,
    EditorKeyRight,
    EditorKeyLeft,
};

static const int editor_screen_rows = 16;
static const int editor_left_width = 52;

static void editor_print_line_number(int value) {
    if (value < 10) {
        print(" ");
    }
    print_uint((unsigned int)value);
}

static void editor_print_fit(const char* text, int width) {
    int length = strlen_s(text);
    int i = 0;
    while (i < width && i < length) {
        printn(&text[i], 1);
        i++;
    }
    while (i < width) {
        print(" ");
        i++;
    }
}

static int editor_keyword_at(const char* line, int pos, int length, const char* keyword) {
    int key_len = strlen_s(keyword);
    if (pos + key_len > length) {
        return 0;
    }
    if (pos > 0) {
        char before = line[pos - 1];
        if ((before >= 'a' && before <= 'z') || (before >= 'A' && before <= 'Z') || before == '_') {
            return 0;
        }
    }
    if (pos + key_len < length) {
        char after = line[pos + key_len];
        if ((after >= 'a' && after <= 'z') || (after >= 'A' && after <= 'Z') || after == '_') {
            return 0;
        }
    }
    for (int i = 0; i < key_len; ++i) {
        if (line[pos + i] != keyword[i]) {
            return 0;
        }
    }
    return key_len;
}

static int editor_keyword_len(const char* line, int pos, int length) {
    static const char* keywords[] = {
        "if", "else", "for", "while", "return", "int", "char", "void", "static", "const", "struct", "include"
    };
    for (int i = 0; i < (int)(sizeof(keywords) / sizeof(keywords[0])); ++i) {
        int key_len = editor_keyword_at(line, pos, length, keywords[i]);
        if (key_len > 0) {
            return key_len;
        }
    }
    return 0;
}

static void editor_clamp_cursor(int* cursor_row, int* cursor_col, int line_count, const int line_lengths[]) {
    if (*cursor_row < 0) {
        *cursor_row = 0;
    }
    if (*cursor_row >= line_count) {
        *cursor_row = line_count - 1;
    }
    if (*cursor_col < 0) {
        *cursor_col = 0;
    }
    if (*cursor_col > line_lengths[*cursor_row]) {
        *cursor_col = line_lengths[*cursor_row];
    }
}

static void editor_render(char lines[][80], int line_lengths[], int line_count, int cursor_row, int cursor_col, int top_row, int saved) {
    print("\x1B[?1049h\x1B[2J\x1B[H");
    print(" Code Editor  untitled.c");
    print(saved ? "                                      " : "  * modified                           ");
    print("Ctrl+S Save  Ctrl+Q Quit\n");
    print("----+----------------------------------------------------+-------------------------\n");

    for (int screen_row = 0; screen_row < editor_screen_rows; ++screen_row) {
        int line_index = top_row + screen_row;
        if (line_index >= line_count) {
            print("    |");
            editor_print_fit("", editor_left_width);
            print("|");
            if (screen_row == 1) {
                editor_print_fit("Buffer", 25);
            } else if (screen_row == 2) {
                editor_print_fit("untitled.c", 25);
            } else if (screen_row == 4) {
                editor_print_fit("Keys", 25);
            } else if (screen_row == 5) {
                editor_print_fit("^S save", 25);
            } else if (screen_row == 6) {
                editor_print_fit("^Q quit", 25);
            } else {
                editor_print_fit("", 25);
            }
            print("\n");
            continue;
        }

        print(line_index == cursor_row ? ">" : " ");
        editor_print_line_number(line_index + 1);
        print(" |");
        int printed = 0;
        int in_string = 0;
        for (int col = 0; col < line_lengths[line_index] && printed < editor_left_width; ++col) {
            if (line_index == cursor_row && col == cursor_col) {
                print("|");
                printed++;
                if (printed >= editor_left_width) {
                    break;
                }
            }
            if (!in_string && lines[line_index][col] == '/' && col + 1 < line_lengths[line_index] && lines[line_index][col + 1] == '/') {
                while (col < line_lengths[line_index] && printed < editor_left_width) {
                    if (line_index == cursor_row && col == cursor_col) {
                        print("|");
                        printed++;
                    }
                    printn(&lines[line_index][col], 1);
                    printed++;
                    col++;
                }
                break;
            }
            if (!in_string) {
                int key_len = editor_keyword_len(lines[line_index], col, line_lengths[line_index]);
                if (key_len > 0 && printed + key_len + 2 <= editor_left_width) {
                    print("[");
                    printed++;
                    for (int k = 0; k < key_len; ++k) {
                        printn(&lines[line_index][col + k], 1);
                        printed++;
                    }
                    print("]");
                    printed++;
                    col += key_len - 1;
                    continue;
                }
            }
            if (lines[line_index][col] == '"') {
                in_string = !in_string;
            }
            printn(&lines[line_index][col], 1);
            printed++;
        }
        if (line_index == cursor_row && cursor_col == line_lengths[line_index] && printed < editor_left_width) {
            print("|");
            printed++;
        }
        while (printed < editor_left_width) {
            print(" ");
            printed++;
        }
        print("|");
        if (screen_row == 0) {
            editor_print_fit("Outline", 25);
        } else if (screen_row == 1) {
            editor_print_fit("main buffer", 25);
        } else if (screen_row == 3) {
            editor_print_fit("Status", 25);
        } else if (screen_row == 4) {
            editor_print_fit(saved ? "saved" : "modified", 25);
        } else if (screen_row == 6) {
            editor_print_fit("Micro-like console UI", 25);
        } else {
            editor_print_fit("", 25);
        }
        print("\n");
    }

    print("----+----------------------------------------------------+-------------------------\n");
    print(saved ? " NORMAL " : " MODIFIED ");
    print(" untitled.c  ");
    print_uint((unsigned int)(cursor_row + 1));
    print(":");
    print_uint((unsigned int)(cursor_col + 1));
    print("  lines ");
    print_uint((unsigned int)line_count);
    print("  theme atom-dark");
    print("\n");
}

static char editor_read_char(void) {
    char c;
    while (sagami_read(0, &c, 1) <= 0) {
    }
    return c;
}

static int editor_read_key(void) {
    char c = editor_read_char();
    if (c != '\x1B') {
        return (unsigned char)c;
    }

    char seq[2];
    seq[0] = editor_read_char();
    if (seq[0] != '[') {
        return '\x1B';
    }
    seq[1] = editor_read_char();

    if (seq[1] == 'A') return EditorKeyUp;
    if (seq[1] == 'B') return EditorKeyDown;
    if (seq[1] == 'C') return EditorKeyRight;
    if (seq[1] == 'D') return EditorKeyLeft;
    return EditorKeyNone;
}

static void command_code_editor(void) {
    static char lines[64][80];
    static int line_lengths[64];
    int line_count = 1;
    int cursor_row = 0;
    int cursor_col = 0;
    int top_row = 0;
    int saved = 1;

    for (int row = 0; row < 64; ++row) {
        line_lengths[row] = 0;
        for (int col = 0; col < 80; ++col) {
            lines[row][col] = '\0';
        }
    }

    editor_render(lines, line_lengths, line_count, cursor_row, cursor_col, top_row, saved);
    while (1) {
        int key = editor_read_key();
        if (key == 17) {
            print("\x1B[2J\x1B[H\x1B[?1049l");
            print("Code Editor closed\n");
            return;
        }
        if (key == 19) {
            saved = 1;
        } else if (key == EditorKeyUp) {
            cursor_row--;
        } else if (key == EditorKeyDown) {
            cursor_row++;
        } else if (key == EditorKeyLeft) {
            if (cursor_col > 0) {
                cursor_col--;
            } else if (cursor_row > 0) {
                cursor_row--;
                cursor_col = line_lengths[cursor_row];
            }
        } else if (key == EditorKeyRight) {
            if (cursor_col < line_lengths[cursor_row]) {
                cursor_col++;
            } else if (cursor_row + 1 < line_count) {
                cursor_row++;
                cursor_col = 0;
            }
        } else if (key == '\n') {
            if (line_count < 64) {
                for (int row = line_count; row > cursor_row + 1; --row) {
                    line_lengths[row] = line_lengths[row - 1];
                    for (int col = 0; col < 80; ++col) {
                        lines[row][col] = lines[row - 1][col];
                    }
                }
                int new_length = line_lengths[cursor_row] - cursor_col;
                line_lengths[cursor_row + 1] = new_length;
                for (int col = 0; col < new_length; ++col) {
                    lines[cursor_row + 1][col] = lines[cursor_row][cursor_col + col];
                }
                for (int col = cursor_col; col < 80; ++col) {
                    lines[cursor_row][col] = '\0';
                }
                line_lengths[cursor_row] = cursor_col;
                line_count++;
                cursor_row++;
                cursor_col = 0;
                saved = 0;
            }
        } else if (key == '\b') {
            if (cursor_col > 0) {
                for (int col = cursor_col - 1; col < line_lengths[cursor_row] - 1; ++col) {
                    lines[cursor_row][col] = lines[cursor_row][col + 1];
                }
                line_lengths[cursor_row]--;
                lines[cursor_row][line_lengths[cursor_row]] = '\0';
                cursor_col--;
                saved = 0;
            } else if (cursor_row > 0) {
                int previous_length = line_lengths[cursor_row - 1];
                if (previous_length + line_lengths[cursor_row] < 79) {
                    for (int col = 0; col < line_lengths[cursor_row]; ++col) {
                        lines[cursor_row - 1][previous_length + col] = lines[cursor_row][col];
                    }
                    line_lengths[cursor_row - 1] += line_lengths[cursor_row];
                    for (int row = cursor_row; row < line_count - 1; ++row) {
                        line_lengths[row] = line_lengths[row + 1];
                        for (int col = 0; col < 80; ++col) {
                            lines[row][col] = lines[row + 1][col];
                        }
                    }
                    line_count--;
                    cursor_row--;
                    cursor_col = previous_length;
                    saved = 0;
                }
            }
        } else if (key >= ' ' && key <= '~') {
            if (line_lengths[cursor_row] < 79) {
                for (int col = line_lengths[cursor_row]; col > cursor_col; --col) {
                    lines[cursor_row][col] = lines[cursor_row][col - 1];
                }
                lines[cursor_row][cursor_col] = (char)key;
                line_lengths[cursor_row]++;
                cursor_col++;
                saved = 0;
            }
        }

        editor_clamp_cursor(&cursor_row, &cursor_col, line_count, line_lengths);
        if (cursor_row < top_row) {
            top_row = cursor_row;
        } else if (cursor_row >= top_row + editor_screen_rows) {
            top_row = cursor_row - editor_screen_rows + 1;
        }
        editor_render(lines, line_lengths, line_count, cursor_row, cursor_col, top_row, saved);
    }
}

static void command_help(void) {
    print("commands:\n");
    print("  cd path     change directory\n");
    print("  code        open Code Editor\n");
    print("  help        show this text\n");
    print("  clear       clear the terminal\n");
    print("  echo text   print text\n");
    print("  date        show current date and time\n");
    print("  uname       show system name\n");
    print("  pwd         show current directory\n");
    print("  ls          list root entries\n");
    print("  ls /dev     list devices\n");
    print("  cat path    show known virtual files\n");
    print("  sh path     run shell script\n");
    print("  python      Python REPL / python file.py / python -c code\n");
    print("  notepad     bundled tkinter Notepad (python --app notepad)\n");
    print("  calc        bundled tkinter Calculator\n");
    print("  todo        bundled tkinter Todo\n");
    print("  clock       bundled tkinter Clock / stopwatch / timer\n");
    print("  pyfiles     bundled tkinter file manager\n");
    print("  win32 [exe] run a 64-bit Win32 program (sample if no path)\n");
    print("  theme [path] select a .theme/.msstyles for win32 (none clears)\n");
    print("  cat /proc/audio show audio mixer status\n");
    print("  cat /proc/net show network/e1000 status\n");
    print("  stat path   show file metadata\n");
    print("  mem         show memory manager stats\n");
    print("  ps          list kernel process table\n");
    print("  kill pid    mark process killed\n");
    print("  wait pid    poll process exit status\n");
    print("  sleep ms    pause shell briefly\n");
    print("  free        show memory summary\n");
    print("  uptime      show uptime\n");
    print("  sysinfo     show system summary\n");
    print("  reboot      reboot the system\n");
    print("  shutdown    power off the system\n");
    print("  whoami      show current user\n");
    print("  hostname    show host name\n");
    print("  tr a-z A-Z text  change case\n");
    print("  uniq path   drop repeated adjacent lines\n");
    print("  sort path   sort lines of a file\n");
    print("  env         show environment\n");
    print("  cal         show this month calendar\n");
    print("  hexdump p   dump file as hex\n");
    print("  nproc       show processor count\n");
    print("  arch        show machine architecture\n");
    print("  id          show user and group ids\n");
    print("  df          show filesystem usage\n");
    print("  dirname p   strip last component\n");
    print("  basename p  strip directory part\n");
    print("  rev text    reverse text\n");
    print("  seq N       print 1..N\n");
    print("  grep pat path show matching lines\n");
    print("  wc path     count lines words bytes\n");
    print("  tail path   show last 10 lines\n");
    print("  head path   show first 10 lines\n");
    print("  cp src dst  copy file to /tmp\n");
    print("  mv old new  rename file in /tmp\n");
    print("  rm path     remove file in /tmp\n");
    print("  mkdir path  create directory in /tmp\n");
    print("  touch path  create empty file in /tmp\n");
}

static void command_ls(const char* args) {
    char path[64];
    resolve_path(args, path, sizeof(path));
    struct sagami_dir_entry entry;
    int found = 0;
    for (int i = 0; i < 64; ++i) {
        if (sagami_readdir(path, i, &entry) < 0) {
            break;
        }
        print(entry.name);
        if (entry.type == 2) {
            print("/");
        }
        print("\n");
        found = 1;
    }
    if (!found) {
        print("ls: no such directory\n");
    }
}

static void command_cat(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') {
        print("usage: cat path\n");
        return;
    }
    resolve_path(args, path, sizeof(path));
    if (starts_with(path, "/dev/input")) {
        print("cat: input events are binary\n");
        return;
    }

    int fd = sagami_open(path, 0);
    if (fd < 0) {
        print("cat: no such file\n");
        return;
    }

    char buffer[96];
    while (1) {
        int read = sagami_read(fd, buffer, sizeof(buffer));
        if (read <= 0) {
            break;
        }
        printn(buffer, read);
    }
    sagami_close(fd);
}

static void cpuid(unsigned int leaf, unsigned int* eax, unsigned int* ebx, unsigned int* ecx, unsigned int* edx) {
    __asm__ volatile(
        "cpuid"
        : "=a"(*eax), "=b"(*ebx), "=c"(*ecx), "=d"(*edx)
        : "a"(leaf), "c"(0));
}

static void get_cpu_name(char* out, int capacity) {
    unsigned int eax;
    unsigned int ebx;
    unsigned int ecx;
    unsigned int edx;
    cpuid(0x80000000u, &eax, &ebx, &ecx, &edx);
    if (eax >= 0x80000004u && capacity >= 49) {
        unsigned int* words = (unsigned int*)out;
        for (unsigned int leaf = 0; leaf < 3; ++leaf) {
            cpuid(0x80000002u + leaf, &words[leaf * 4], &words[leaf * 4 + 1], &words[leaf * 4 + 2], &words[leaf * 4 + 3]);
        }
        out[48] = '\0';
    } else {
        cpuid(0, &eax, &ebx, &ecx, &edx);
        unsigned int* words = (unsigned int*)out;
        words[0] = ebx;
        words[1] = edx;
        words[2] = ecx;
        out[12] = '\0';
    }

    while (*out == ' ') {
        for (int i = 0; i < capacity - 1; ++i) {
            out[i] = out[i + 1];
        }
    }

    for (int i = 0; i < capacity && out[i] != '\0'; ++i) {
        if (out[i] < 32 || out[i] > 126) {
            out[i] = ' ';
        }
    }
}

static void print_uptime(unsigned int seconds) {
    unsigned int hours = seconds / 3600;
    unsigned int minutes = (seconds / 60) % 60;
    unsigned int secs = seconds % 60;
    if (hours > 0) {
        print_uint(hours);
        print("h ");
    }
    if (hours > 0 || minutes > 0) {
        print_uint(minutes);
        print("m ");
    }
    print_uint(secs);
    print("s");
}

static void print_memory_size(unsigned int kib) {
    if (kib >= 1024u) {
        print_uint((kib + 512u) / 1024u);
        print("MiB");
    } else {
        print_uint(kib);
        print("KiB");
    }
}

static void print_2digits(unsigned int value) {
    char digits[2];
    digits[0] = (char)('0' + ((value / 10) % 10));
    digits[1] = (char)('0' + (value % 10));
    printn(digits, 2);
}

static void print_datetime(const struct sagami_system_info* info) {
    print_uint(info->year);
    print("-");
    print_2digits(info->month);
    print("-");
    print_2digits(info->day);
    print(" ");
    print_2digits(info->hour);
    print(":");
    print_2digits(info->minute);
    print(":");
    print_2digits(info->second);
}

static void print_sysinfo_prefix(const char* logo) {
    const int logo_column_width = 38;
    const int length = strlen_s(logo);
    print(logo);
    print_spaces(length < logo_column_width ? logo_column_width - length : 2);
}

static void command_date(void) {
    struct sagami_system_info info;
    info.uptime_seconds = 0;
    info.total_memory_kib = 0;
    info.used_memory_kib = 0;
    sagami_system_info(&info);
    print_datetime(&info);
    print("\n");
}

static void command_sysinfo(void) {
    struct sagami_system_info info;
    info.uptime_seconds = 0;
    info.total_memory_kib = 0;
    info.used_memory_kib = 0;
    sagami_system_info(&info);

    char cpu_name[49];
    get_cpu_name(cpu_name, sizeof(cpu_name));
    cpu_name[41] = '\0';

    print_sysinfo_prefix("        .://++++++++++++//:.");
    print("OS : Sagami OS 0.1\n");
    print_sysinfo_prefix("     .:/++++++++++++++++++++/:.");
    print("Kernel : Sagami-Kernel 0.1\n");
    print_sysinfo_prefix("   .:++++/:............:/++++:.");
    print("Uptime: ");
    print_uptime(info.uptime_seconds);
    print("\n");
    print_sysinfo_prefix("  :+++/`   .://////:.   `\\+++:");
    print("Packages: 0\n");
    print_sysinfo_prefix(" /+++/   .++++++++++++.   \\+++/");
    print("Shell: Sagami Shell 0.1\n");
    print_sysinfo_prefix(":+++:    ++++:.```````    :+++:");
    print("WM: Sagami Desktop\n");
    print_sysinfo_prefix("++++`    `:++++++++//:.    `++++");
    print("CPU : ");
    print(cpu_name);
    print("\n");
    print_sysinfo_prefix("++++`        `.-:/++++++:    `++++");
    print("RAM : ");
    if (info.total_memory_kib > 0) {
        print_memory_size(info.used_memory_kib);
        print(" / ");
        print_memory_size(info.total_memory_kib);
        print("\n");
    } else {
        print("unknown\n");
    }
    print_sysinfo_prefix(":+++:    ``````.:++++++    :+++:");
    print("\n");
    print_sysinfo_prefix(" \\+++/   .++++++++++++`   /+++/");
    print("\n");
    print_sysinfo_prefix("  :+++/`   `://////:.   `/+++:");
    print("\n");
    print_sysinfo_prefix("   `:++++/:............:/++++:`");
    print("\n");
    print_sysinfo_prefix("     `:/++++++++++++++++++++/:`");
    print("\n");
    print_sysinfo_prefix("        `-://++++++++++//:-`");
    print("\n");
}

static void command_mem(void) {
    struct sagami_system_info info;
    sagami_system_info(&info);
    print("memory:\n");
    print("  installed : ");
    print_memory_size(info.total_memory_kib);
    print("\n  allocated : ");
    print_memory_size(info.used_memory_kib);
    print("\n  page pool : ");
    print_uint(info.page_used);
    print(" used / ");
    print_uint(info.page_free);
    print(" free / ");
    print_uint(info.page_total);
    print(" total pages\n");
}

static void command_stat(const char* args) {
    char path[64];
    resolve_path(args, path, sizeof(path));
    struct sagami_stat st;
    if (sagami_stat(path, &st) < 0) {
        print("stat: no such file\n");
        return;
    }
    print("Path: ");
    print(path);
    print("\nType: ");
    if (st.type == 2) {
        print("directory");
    } else if (st.type == 3) {
        print("device");
    } else {
        print("file");
    }
    print("\nMode: ");
    print_uint(st.mode);
    print("\nSize: ");
    print_uint(st.size);
    print("\n");
}

static int parse_uint(const char* text) {
    int value = 0;
    text = skip_spaces(text);
    while (*text >= '0' && *text <= '9') {
        value = value * 10 + (*text - '0');
        text++;
    }
    return value;
}

static void command_kill(const char* args) {
    int pid = parse_uint(args);
    if (pid <= 0) {
        print("usage: kill pid\n");
        return;
    }
    if (sagami_kill(pid) < 0) {
        print("kill: no such process or protected\n");
        return;
    }
    print("killed ");
    print_uint((unsigned int)pid);
    print("\n");
}

static void command_wait(const char* args) {
    int pid = parse_uint(args);
    if (pid <= 0) {
        print("usage: wait pid\n");
        return;
    }
    int status = sagami_waitpid(pid);
    if (status < 0) {
        print("wait: process still running or missing\n");
        return;
    }
    print("exit status ");
    print_uint((unsigned int)status);
    print("\n");
}

static void command_sleep(const char* args) {
    int milliseconds = parse_uint(args);
    if (milliseconds <= 0) {
        milliseconds = 1000;
    }
    sagami_sleep(milliseconds);
}

static void command_free(void) {
    struct sagami_system_info info;
    sagami_system_info(&info);
    print("        total    used    free\n");
    print("mem     ");
    print_memory_size(info.total_memory_kib);
    print("   ");
    print_memory_size(info.used_memory_kib);
    print("   ");
    if (info.total_memory_kib > info.used_memory_kib) {
        print_memory_size(info.total_memory_kib - info.used_memory_kib);
    } else {
        print("0KiB");
    }
    print("\n");
    print("pages   ");
    print_uint(info.page_total);
    print("     ");
    print_uint(info.page_used);
    print("     ");
    print_uint(info.page_free);
    print("\n");
}

static void command_uptime(void) {
    struct sagami_system_info info;
    sagami_system_info(&info);
    print("up ");
    print_uptime(info.uptime_seconds);
    print("\n");
}

static void command_cd(const char* args) {
    char path[64];
    resolve_path(args, path, sizeof(path));
    struct sagami_stat st;
    if (sagami_stat(path, &st) >= 0 && st.type == 2) {
        copy_text(current_directory, path, sizeof(current_directory));
        return;
    }
    print("cd: no such directory\n");
}

#include "commands.h"
#include "python_command.h"
#include "win32_command.h"

static void run_command(const char* line);

static void command_sh(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') {
        print("usage: sh path\n");
        return;
    }
    resolve_path(args, path, sizeof(path));
    int fd = sagami_open(path, 0);
    if (fd < 0) {
        print("sh: cannot open script\n");
        return;
    }

    char line_buffer[128];
    int line_index = 0;
    char ch;
    while (sagami_read(fd, &ch, 1) > 0) {
        if (ch == '\n') {
            line_buffer[line_index] = '\0';
            run_command(line_buffer);
            line_index = 0;
        } else if (ch != '\r' && line_index < 127) {
            line_buffer[line_index++] = ch;
        }
    }
    if (line_index > 0) {
        line_buffer[line_index] = '\0';
        run_command(line_buffer);
    }
    sagami_close(fd);
}

static void command_ps(void) {
    struct sagami_system_info sys;
    sagami_system_info(&sys);
    print("PID   STATE     MEM     NAME\n");
    for (unsigned int i = 0; i < sys.process_count; ++i) {
        struct sagami_process_info process;
        process.index = i;
        if (sagami_process_info(&process) < 0) {
            continue;
        }
        print_uint(process.pid);
        print_spaces(process.pid < 10 ? 5 : process.pid < 100 ? 4 : 3);
        print(process.state);
        print_spaces(10 - strlen_s(process.state));
        print_memory_size(process.memory_kib);
        print_spaces(process.memory_kib < 1024 ? 5 : 3);
        print(process.name);
        print("\n");
    }
}

static void run_command(const char* line) {
    line = skip_spaces(line);
    if (*line == '\0') {
        return;
    }
    if (streq(line, "help")) {
        command_help();
    } else if (streq(line, "cd") || starts_with(line, "cd ")) {
        command_cd(line + 2);
    } else if (streq(line, "code")) {
        command_code_editor();
    } else if (streq(line, "clear")) {
        print("\f");
    } else if (streq(line, "echo") || starts_with(line, "echo ")) {
        const char* args = line + 4;
        args = skip_spaces(args);
        if (!echo_redirect(args)) {
            print(args);
            print("\n");
        }
    } else if (streq(line, "uname")) {
        print("sagamios 0.1 x86_64\n");
    } else if (streq(line, "date")) {
        command_date();
    } else if (streq(line, "pwd")) {
        print(current_directory);
        print("\n");
    } else if (streq(line, "whoami")) {
        print("root\n");
    } else if (streq(line, "stat") || starts_with(line, "stat ")) {
        command_stat(line + 4);
    } else if (streq(line, "mem")) {
        command_mem();
    } else if (streq(line, "free")) {
        command_free();
    } else if (streq(line, "uptime")) {
        command_uptime();
    } else if (streq(line, "ps")) {
        command_ps();
    } else if (streq(line, "kill") || starts_with(line, "kill ")) {
        command_kill(line + 4);
    } else if (streq(line, "wait") || starts_with(line, "wait ")) {
        command_wait(line + 4);
    } else if (streq(line, "sleep") || starts_with(line, "sleep ")) {
        command_sleep(line + 5);
    } else if (streq(line, "sysinfo")) {
        command_sysinfo();
    } else if (streq(line, "reboot")) {
        print("rebooting...\n");
        sagami_reboot();
    } else if (streq(line, "shutdown")) {
        print("shutting down...\n");
        sagami_shutdown();
    } else if (streq(line, "ls") || starts_with(line, "ls ")) {
        command_ls(line + 2);
    } else if (starts_with(line, "cat ")) {
        command_cat(line + 3);
    } else if (streq(line, "hostname")) {
        command_hostname();
    } else if (streq(line, "touch") || starts_with(line, "touch ")) {
        command_touch(line + 5);
    } else if (streq(line, "mkdir") || starts_with(line, "mkdir ")) {
        command_mkdir(line + 5);
    } else if (streq(line, "rm") || starts_with(line, "rm ")) {
        command_rm(line + 2);
    } else if (streq(line, "mv") || starts_with(line, "mv ")) {
        command_mv(line + 2);
    } else if (streq(line, "cp") || starts_with(line, "cp ")) {
        command_cp(line + 2);
    } else if (streq(line, "head") || starts_with(line, "head ")) {
        command_head(line + 4);
    } else if (streq(line, "tail") || starts_with(line, "tail ")) {
        command_tail(line + 4);
    } else if (streq(line, "wc") || starts_with(line, "wc ")) {
        command_wc(line + 2);
    } else if (streq(line, "grep") || starts_with(line, "grep ")) {
        command_grep(line + 4);
    } else if (streq(line, "seq") || starts_with(line, "seq ")) {
        command_seq(line + 3);
    } else if (streq(line, "rev") || starts_with(line, "rev ")) {
        command_rev(line + 3);
    } else if (streq(line, "basename") || starts_with(line, "basename ")) {
        command_basename(line + 8);
    } else if (streq(line, "dirname") || starts_with(line, "dirname ")) {
        command_dirname(line + 7);
    } else if (streq(line, "df")) {
        command_df();
    } else if (streq(line, "id")) {
        command_id();
    } else if (streq(line, "arch")) {
        command_arch();
    } else if (streq(line, "nproc")) {
        command_nproc();
    } else if (streq(line, "hexdump") || starts_with(line, "hexdump ")) {
        command_hexdump(line + 7);
    } else if (streq(line, "cal")) {
        command_cal();
    } else if (streq(line, "env")) {
        command_env();
    } else if (streq(line, "true")) {
        command_true();
    } else if (streq(line, "false")) {
        command_false();
    } else if (streq(line, "sort") || starts_with(line, "sort ")) {
        command_sort(line + 4);
    } else if (streq(line, "uniq") || starts_with(line, "uniq ")) {
        command_uniq(line + 4);
    } else if (streq(line, "tr") || starts_with(line, "tr ")) {
        command_tr(line + 2);
    } else if (streq(line, "sh") || starts_with(line, "sh ")) {
        command_sh(line + 2);
    } else if (streq(line, "notepad")) {
        command_python("--app notepad");
    } else if (streq(line, "calc") || streq(line, "calculator")) {
        command_python("--app calculator");
    } else if (streq(line, "todo")) {
        command_python("--app todo");
    } else if (streq(line, "clock")) {
        command_python("--app clock");
    } else if (streq(line, "pyfiles")) {
        command_python("--app files");
    } else if (streq(line, "win32") || starts_with(line, "win32 ")) {
        command_win32(line + 5);
    } else if (streq(line, "theme") || starts_with(line, "theme ")) {
        command_theme(line + 5);
    } else if (streq(line, "python") || starts_with(line, "python ") ||
               streq(line, "python3") || starts_with(line, "python3 ")) {
        command_python(line + (starts_with(line, "python3") ? 7 : 6));
    } else {
        print(line);
        print(": command not found\n");
    }
}

int main(void) {
    print("sagamios terminal 0.1\n");
    print("type help for commands\n");
    print("$ ");

    char input[128];
    int input_len = 0;
    char buffer[32];
    char history[8][128];
    int history_count = 0;
    int history_pos = 0;
    int esc_state = 0;

    while (1) {
        // Desktop icon / context-menu launch of a bundled tkinter
        // app. Polled only at the prompt, so it queues behind a
        // running program instead of injecting keystrokes into it.
        int launch = sagami_python_app_launch();
        if (launch >= 0 && launch < sagami_python_app_count) {
            print(sagami_python_apps[launch].name);
            print("\n");
            python_platform.cwd = current_directory;
            python_run_job(1, sagami_python_apps[launch].source,
                           sagami_python_apps[launch].name,
                           (const char* const*)0, 0);
            input_len = 0;
            print("$ ");
            continue;
        }
        int bytes = sagami_read(0, buffer, sizeof(buffer));
        if (bytes <= 0) {
            sagami_yield();
            continue;
        }

        for (int i = 0; i < bytes; ++i) {
            char c = buffer[i];
            if (esc_state == 1) {
                esc_state = c == '[' ? 2 : 0;
                continue;
            }
            if (esc_state == 2) {
                esc_state = 0;
                if (c == 'A' && history_count > 0) {
                    if (history_pos > 0) {
                        history_pos--;
                    }
                    replace_input(input, &input_len, history[history_pos]);
                } else if (c == 'B' && history_count > 0) {
                    if (history_pos + 1 < history_count) {
                        history_pos++;
                        replace_input(input, &input_len, history[history_pos]);
                    } else {
                        history_pos = history_count;
                        replace_input(input, &input_len, "");
                    }
                }
                continue;
            }
            if (c == '\x1B') {
                esc_state = 1;
            } else if (c == '\n') {
                print("\n");
                input[input_len] = '\0';
                if (input_len > 0) {
                    if (history_count < 8) {
                        copy_text(history[history_count], input, sizeof(history[history_count]));
                        history_count++;
                    } else {
                        for (int j = 0; j < 7; ++j) {
                            copy_text(history[j], history[j + 1], sizeof(history[j]));
                        }
                        copy_text(history[7], input, sizeof(history[7]));
                    }
                    history_pos = history_count;
                }
                run_command(input);
                input_len = 0;
                print("$ ");
            } else if (c == 3 || c == 21) {
                // Ctrl-C / Ctrl-U abandons the current input line.
                // Desktop icon launches rely on this to start from a
                // clean prompt.
                while (input_len > 0) {
                    input_len--;
                    print("\b \b");
                }
                if (c == 3) {
                    print("^C\n$ ");
                }
            } else if (c == '\b') {
                if (input_len > 0) {
                    input_len--;
                    print("\b");
                }
            } else if (c >= ' ' && c <= '~') {
                if (input_len < (int)sizeof(input) - 1) {
                    input[input_len++] = c;
                    printn(&c, 1);
                }
            }
        }
    }
}
