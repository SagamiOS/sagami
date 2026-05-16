#include "sagami_syscalls.h"

static int strlen_s(const char* s) {
    int len = 0;
    while (s[len] != '\0') {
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
    print("  sysinfo     show system summary\n");
    print("  reboot      reboot the system\n");
    print("  shutdown    power off the system\n");
    print("  whoami      show current user\n");
}

static void command_ls(const char* args) {
    args = skip_spaces(args);
    if (*args == '\0' || streq(args, "/")) {
        print("dev\n");
        print("etc\n");
        print("home\n");
        print("proc\n");
        return;
    }
    if (streq(args, "/dev")) {
        print("console\n");
        print("display0\n");
        print("input\n");
        return;
    }
    if (streq(args, "/dev/input")) {
        print("event0\n");
        return;
    }
    print("ls: no such directory\n");
}

static void command_cat(const char* args) {
    args = skip_spaces(args);
    if (*args == '\0') {
        print("usage: cat path\n");
        return;
    }
    if (streq(args, "/etc/motd")) {
        print("welcome to sagamios\n");
        return;
    }
    if (streq(args, "/proc/version")) {
        print("sagamios kernel shell preview\n");
        return;
    }
    if (streq(args, "/dev/console")) {
        print("cat: /dev/console is write only\n");
        return;
    }
    if (starts_with(args, "/dev/input")) {
        print("cat: input events are binary\n");
        return;
    }
    print("cat: no such file\n");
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
    const unsigned int gib = 1024u * 1024u;
    const unsigned int rounded_gib = (kib + gib / 2u) / gib;
    if (rounded_gib > 0 && kib >= rounded_gib * gib - 64u * 1024u && kib <= rounded_gib * gib + 64u * 1024u) {
        print_uint(rounded_gib);
        print(" GB");
    } else if (kib >= 1024u) {
        print_uint(kib / 1024u);
        print(" MB");
    } else {
        print_uint(kib);
        print(" KB");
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

static void run_command(const char* line) {
    line = skip_spaces(line);
    if (*line == '\0') {
        return;
    }
    if (streq(line, "help")) {
        command_help();
    } else if (streq(line, "code")) {
        command_code_editor();
    } else if (streq(line, "clear")) {
        print("\f");
    } else if (streq(line, "echo") || starts_with(line, "echo ")) {
        const char* args = line + 4;
        args = skip_spaces(args);
        print(args);
        print("\n");
    } else if (streq(line, "uname")) {
        print("sagamios 0.1 i386\n");
    } else if (streq(line, "date")) {
        command_date();
    } else if (streq(line, "pwd")) {
        print("/\n");
    } else if (streq(line, "whoami")) {
        print("root\n");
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
        int bytes = sagami_read(0, buffer, sizeof(buffer));
        if (bytes <= 0) {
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
