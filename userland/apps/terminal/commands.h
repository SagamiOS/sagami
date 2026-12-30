#pragma once
// Extra shell commands, split out of main.c to keep files short.
// Included after the print/path helpers, so they are available here.

static int read_whole_file(const char* path, char* buffer, int capacity) {
    int fd = sagami_open(path, 0);
    if (fd < 0) return -1;
    int total = 0;
    while (total < capacity - 1) {
        int count = sagami_read(fd, buffer + total, capacity - 1 - total);
        if (count <= 0) break;
        total += count;
    }
    sagami_close(fd);
    buffer[total] = '\0';
    return total;
}

__attribute__((unused)) static void split_two_args(const char* args, char* first, int first_cap, char* second, int second_cap) {
    args = skip_spaces(args);
    int i = 0;
    while (args[i] != '\0' && args[i] != ' ' && i + 1 < first_cap) {
        first[i] = args[i];
        ++i;
    }
    first[i] = '\0';
    while (args[i] == ' ') ++i;
    copy_text(second, args + i, second_cap);
}

static int echo_redirect(const char* args) {
    // Returns 1 when args contain "> path" or ">> path" and were handled.
    int length = strlen_s(args);
    for (int i = 0; i < length; ++i) {
        if (args[i] != '>') continue;
        int append = (i + 1 < length && args[i + 1] == '>');
        const char* path_text = skip_spaces(args + i + (append ? 2 : 1));
        if (*path_text == '\0') { print("echo: missing redirect target\n"); return 1; }
        char path[64];
        resolve_path(path_text, path, sizeof(path));
        int fd = sagami_open(path, 0100 | (append ? 02000 : 01000));
        if (fd < 0) { print("echo: cannot open redirect target (writable: /tmp)\n"); return 1; }
        int text_end = i;
        while (text_end > 0 && args[text_end - 1] == ' ') --text_end;
        sagami_write(fd, args, text_end);
        sagami_write(fd, "\n", 1);
        sagami_close(fd);
        return 1;
    }
    return 0;
}

static void command_hostname(void) {
    char buffer[64];
    if (read_whole_file("/etc/hostname", buffer, sizeof(buffer)) > 0) {
        print(buffer);
    } else {
        print("sagamios\n");
    }
}

static void command_touch(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: touch path\n"); return; }
    resolve_path(args, path, sizeof(path));
    int fd = sagami_open(path, 0100); // O_CREAT
    if (fd < 0) { print("touch: cannot create (writable: /tmp)\n"); return; }
    sagami_close(fd);
}

static void command_mkdir(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: mkdir path\n"); return; }
    resolve_path(args, path, sizeof(path));
    if (sagami_mkdir(path) < 0) print("mkdir: cannot create directory\n");
}

static void command_rm(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: rm path\n"); return; }
    resolve_path(args, path, sizeof(path));
    if (sagami_unlink(path) < 0) print("rm: cannot remove\n");
}

static void command_mv(const char* args) {
    char first[64];
    char second[64];
    char old_path[64];
    char new_path[64];
    split_two_args(args, first, sizeof(first), second, sizeof(second));
    if (first[0] == '\0' || second[0] == '\0') { print("usage: mv old new\n"); return; }
    resolve_path(first, old_path, sizeof(old_path));
    resolve_path(second, new_path, sizeof(new_path));
    if (sagami_rename(old_path, new_path) < 0) print("mv: cannot rename\n");
}

static void command_cp(const char* args) {
    char first[64]; char second[64]; char src[64]; char dst[64];
    split_two_args(args, first, sizeof(first), second, sizeof(second));
    if (first[0] == '\0' || second[0] == '\0') { print("usage: cp src dst\n"); return; }
    resolve_path(first, src, sizeof(src));
    resolve_path(second, dst, sizeof(dst));
    static char buffer[4096];
    int length = read_whole_file(src, buffer, sizeof(buffer));
    if (length < 0) { print("cp: cannot read source\n"); return; }
    int fd = sagami_open(dst, 0100 | 01000);
    if (fd < 0) { print("cp: cannot create destination (writable: /tmp)\n"); return; }
    int written = sagami_write(fd, buffer, length);
    sagami_close(fd);
    if (written < length) print("cp: short write\n");
}

static void command_head(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: head path\n"); return; }
    resolve_path(args, path, sizeof(path));
    static char buffer[4096];
    int length = read_whole_file(path, buffer, sizeof(buffer));
    if (length < 0) { print("head: no such file\n"); return; }
    int lines = 0;
    for (int i = 0; i < length && lines < 10; ++i) {
        printn(&buffer[i], 1);
        if (buffer[i] == '\n') ++lines;
    }
}

static void command_tail(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: tail path\n"); return; }
    resolve_path(args, path, sizeof(path));
    static char buffer[4096];
    int length = read_whole_file(path, buffer, sizeof(buffer));
    if (length < 0) { print("tail: no such file\n"); return; }
    int lines = 0;
    int start = length;
    while (start > 0 && lines <= 10) {
        --start;
        if (buffer[start] == '\n') ++lines;
    }
    if (lines > 10) ++start;
    printn(buffer + start, length - start);
}

static void command_wc(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: wc path\n"); return; }
    resolve_path(args, path, sizeof(path));
    static char buffer[4096];
    int length = read_whole_file(path, buffer, sizeof(buffer));
    if (length < 0) { print("wc: no such file\n"); return; }
    int lines = 0; int words = 0; int in_word = 0;
    for (int i = 0; i < length; ++i) {
        if (buffer[i] == '\n') ++lines;
        int space = buffer[i] == ' ' || buffer[i] == '\n' || buffer[i] == '\t';
        if (!space && !in_word) ++words;
        in_word = !space;
    }
    print_uint((unsigned int)lines); print(" ");
    print_uint((unsigned int)words); print(" ");
    print_uint((unsigned int)length); print(" ");
    print(path); print("\n");
}

static void command_grep(const char* args) {
    char pattern[64]; char name[64]; char path[64];
    split_two_args(args, pattern, sizeof(pattern), name, sizeof(name));
    if (pattern[0] == '\0' || name[0] == '\0') { print("usage: grep pattern path\n"); return; }
    resolve_path(name, path, sizeof(path));
    static char buffer[4096];
    int length = read_whole_file(path, buffer, sizeof(buffer));
    if (length < 0) { print("grep: no such file\n"); return; }
    int pattern_len = strlen_s(pattern);
    int line_start = 0;
    for (int i = 0; i <= length; ++i) {
        if (i == length || buffer[i] == '\n') {
            int matched = 0;
            for (int j = line_start; j + pattern_len <= i && !matched; ++j) {
                int equal = 1;
                for (int k = 0; k < pattern_len; ++k) {
                    if (buffer[j + k] != pattern[k]) equal = 0;
                }
                matched = equal;
            }
            if (matched) {
                printn(buffer + line_start, i - line_start);
                print("\n");
            }
            line_start = i + 1;
        }
    }
}

static void command_seq(const char* args) {
    int last = parse_uint(args);
    if (last <= 0 || last > 1000) { print("usage: seq N (1-1000)\n"); return; }
    for (int i = 1; i <= last; ++i) {
        print_uint((unsigned int)i);
        print("\n");
    }
}

static void command_rev(const char* args) {
    args = skip_spaces(args);
    int length = strlen_s(args);
    for (int i = length - 1; i >= 0; --i) printn(&args[i], 1);
    print("\n");
}

static void command_basename(const char* args) {
    args = skip_spaces(args);
    const char* base = args;
    for (int i = 0; args[i] != '\0'; ++i) {
        if (args[i] == '/' && args[i + 1] != '\0') base = args + i + 1;
    }
    print(base);
    print("\n");
}

static void command_dirname(const char* args) {
    args = skip_spaces(args);
    int last_slash = -1;
    for (int i = 0; args[i] != '\0'; ++i) {
        if (args[i] == '/') last_slash = i;
    }
    if (last_slash < 0) { print(".\n"); return; }
    if (last_slash == 0) { print("/\n"); return; }
    printn(args, last_slash);
    print("\n");
}

static void command_df(void) {
    struct sagami_system_info info;
    sagami_system_info(&info);
    print("Filesystem     1K-blocks    Used Available Use% Mounted on\n");
    print("rootfs           ");
    print_uint(info.total_memory_kib);
    print("   ");
    print_uint(info.used_memory_kib);
    print("   ");
    print_uint(info.total_memory_kib > info.used_memory_kib ? info.total_memory_kib - info.used_memory_kib : 0);
    print("   - / (memory)\n");
    print("tmpfs                256       0       256   0% /tmp\n");
}

static void command_id(void) {
    print("uid=");
    print_uint((unsigned int)sagami_getuid());
    print("(root) gid=");
    print_uint((unsigned int)sagami_getgid());
    print("(root) groups=0(root),10(wheel)\n");
}

static void command_arch(void) {
    print("x86_64\n");
}

static void command_nproc(void) {
    char buffer[256];
    int length = read_whole_file("/proc/cpuinfo", buffer, sizeof(buffer));
    int count = 0;
    if (length > 0) {
        for (int i = 0; i + 9 < length; ++i) {
            if (starts_with(buffer + i, "processor")) ++count;
        }
    }
    print_uint((unsigned int)(count > 0 ? count : 1));
    print("\n");
}

static void command_hexdump(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: hexdump path\n"); return; }
    resolve_path(args, path, sizeof(path));
    static char buffer[1024];
    int length = read_whole_file(path, buffer, sizeof(buffer));
    if (length < 0) { print("hexdump: no such file\n"); return; }
    const char* hex = "0123456789abcdef";
    for (int offset = 0; offset < length; offset += 16) {
        print_uint((unsigned int)offset);
        print(": ");
        for (int i = 0; i < 16 && offset + i < length; ++i) {
            unsigned char byte = (unsigned char)buffer[offset + i];
            char pair[3] = {hex[byte >> 4], hex[byte & 15], ' '};
            printn(pair, 3);
        }
        print("\n");
    }
}

static void command_cal(void) {
    struct sagami_system_info info;
    sagami_system_info(&info);
    static const int days_in_month[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int year = info.year;
    int month = info.month;
    int days = days_in_month[month - 1];
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) days = 29;
    // Zeller-like weekday for the 1st (Sakamoto).
    static const int offset[12] = {0,3,2,5,0,3,5,1,4,6,2,4};
    int y = month < 3 ? year - 1 : year;
    int weekday = (y + y/4 - y/100 + y/400 + offset[month-1] + 1) % 7;
    print_uint((unsigned int)year); print("-"); print_2digits((unsigned int)month); print("\n");
    print("Su Mo Tu We Th Fr Sa\n");
    for (int i = 0; i < weekday; ++i) print("   ");
    for (int day = 1; day <= days; ++day) {
        if (day < 10) print(" ");
        print_uint((unsigned int)day);
        print(" ");
        if ((weekday + day) % 7 == 0) print("\n");
    }
    print("\n");
}

static void command_env(void) {
    print("USER=root\nHOME=/root\nSHELL=/bin/sh\nPATH=/bin:/usr/bin\nTERM=sagami\nHOSTNAME=sagamios\nPWD=");
    print(current_directory);
    print("\n");
}

static void command_true(void) {
}

static void command_false(void) {
    print("false\n");
}

static void command_sort(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: sort path\n"); return; }
    resolve_path(args, path, sizeof(path));
    static char buffer[4096];
    int length = read_whole_file(path, buffer, sizeof(buffer));
    if (length < 0) { print("sort: no such file\n"); return; }
    const char* lines[128]; int lens[128]; int count = 0;
    int start = 0;
    for (int i = 0; i <= length && count < 128; ++i) {
        if (i == length || buffer[i] == '\n') {
            if (i > start || i < length) { lines[count] = buffer + start; lens[count] = i - start; ++count; }
            start = i + 1;
        }
    }
    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            int cmp = 0;
            int min = lens[i] < lens[j] ? lens[i] : lens[j];
            for (int k = 0; k < min && cmp == 0; ++k) cmp = lines[i][k] - lines[j][k];
            if (cmp == 0) cmp = lens[i] - lens[j];
            if (cmp > 0) {
                const char* tmp = lines[i]; lines[i] = lines[j]; lines[j] = tmp;
                int t = lens[i]; lens[i] = lens[j]; lens[j] = t;
            }
        }
    }
    for (int i = 0; i < count; ++i) { printn(lines[i], lens[i]); print("\n"); }
}

static void command_uniq(const char* args) {
    char path[64];
    args = skip_spaces(args);
    if (*args == '\0') { print("usage: uniq path\n"); return; }
    resolve_path(args, path, sizeof(path));
    static char buffer[4096];
    int length = read_whole_file(path, buffer, sizeof(buffer));
    if (length < 0) { print("uniq: no such file\n"); return; }
    int start = 0; int prev_start = -1; int prev_len = 0;
    for (int i = 0; i <= length; ++i) {
        if (i == length || buffer[i] == '\n') {
            int len = i - start;
            int same = prev_start >= 0 && len == prev_len;
            for (int k = 0; same && k < len; ++k) {
                if (buffer[start + k] != buffer[prev_start + k]) same = 0;
            }
            if (!same && (len > 0 || i < length)) { printn(buffer + start, len); print("\n"); }
            prev_start = start; prev_len = len;
            start = i + 1;
        }
    }
}

static void command_tr(const char* args) {
    // tr a-z A-Z text  /  tr A-Z a-z text
    char mode[8]; char text[128];
    split_two_args(args, mode, sizeof(mode), text, sizeof(text));
    int upper = streq(mode, "a-z");
    int lower = streq(mode, "A-Z");
    if ((!upper && !lower) || text[0] == '\0') { print("usage: tr a-z A-Z text\n"); return; }
    for (int i = 0; text[i] != '\0'; ++i) {
        char c = text[i];
        if (upper && c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (lower && c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        printn(&c, 1);
    }
    print("\n");
}
