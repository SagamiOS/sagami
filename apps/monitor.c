#include "sagami_syscalls.h"

static int strlen_s(const char* s) {
    int len = 0;
    while (s[len] != '\0') len++;
    return len;
}

static void print(const char* s) {
    sagami_write(1, s, strlen_s(s));
}

static void printn(const char* s, int length) {
    sagami_write(1, s, length);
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

static void print_spaces(int count) {
    while (count-- > 0) {
        print(" ");
    }
}

static void print_memory_size(unsigned int kib) {
    if (kib >= 1024) {
        print_uint(kib / 1024);
        print("MiB");
    } else {
        print_uint(kib);
        print("KiB");
    }
}

static void print_uptime(unsigned int seconds) {
    unsigned int h = seconds / 3600;
    unsigned int m = (seconds % 3600) / 60;
    unsigned int s = seconds % 60;

    print_uint(h);
    print("h ");
    print_uint(m);
    print("m ");
    print_uint(s);
    print("s");
}

static void draw_monitor(void) {
    struct sagami_system_info sys;
    if (sagami_system_info(&sys) < 0) {
        print("Failed to fetch system info.\n");
        return;
    }

    // Clear Screen
    print("\f");
    print("\x1B[1;36m====================================================\x1B[0m\n");
    print("\x1B[1;36m*** SagamiOS System Resource Monitor (CUI) ***\x1B[0m\n");
    print("Uptime: ");
    print_uptime(sys.uptime_seconds);
    print(" | Date: ");
    print_uint(sys.year);
    print("/");
    print_uint(sys.month);
    print("/");
    print_uint(sys.day);
    print(" ");
    print_uint(sys.hour);
    print(":");
    if (sys.minute < 10) print("0");
    print_uint(sys.minute);
    print(":");
    if (sys.second < 10) print("0");
    print_uint(sys.second);
    print("\n");
    print("\x1B[1;36m====================================================\x1B[0m\n\n");

    // Memory Usage progress bar
    unsigned int total = sys.total_memory_kib;
    unsigned int used = sys.used_memory_kib;
    unsigned int percentage = total > 0 ? (used * 100) / total : 0;

    print("\x1B[1;33mMemory Usage:\x1B[0m ");
    print_memory_size(used);
    print(" / ");
    print_memory_size(total);
    print(" (");
    print_uint(percentage);
    print("%)\n");

    // Beautiful loading bar
    print("[");
    int blocks = percentage / 5; // 20 blocks total
    for (int i = 0; i < 20; ++i) {
        if (i < blocks) {
            print("\x1B[1;32m#\x1B[0m"); // green blocks
        } else {
            print(".");
        }
    }
    print("]\n\n");

    // Processes list
    print("\x1B[1;35mPID    STATE      MEMORY    NAME\x1B[0m\n");
    print("----------------------------------------------------\n");
    for (unsigned int i = 0; i < sys.process_count; ++i) {
        struct sagami_process_info proc;
        proc.index = i;
        if (sagami_process_info(&proc) < 0) {
            continue;
        }

        print_uint(proc.pid);
        print_spaces(proc.pid < 10 ? 6 : proc.pid < 100 ? 5 : 4);

        print(proc.state);
        print_spaces(11 - strlen_s(proc.state));

        print_memory_size(proc.memory_kib);
        print_spaces(proc.memory_kib < 1024 ? 6 : 4);

        print(proc.name);
        print("\n");
    }

    print("\n\nPress \x1B[1;31mQ\x1B[0m to quit. (Refreshing every second...)\n");
}

int main(void) {
    char buf[16];
    while (1) {
        draw_monitor();

        // Check if Q pressed using non-blocking read
        int bytes = sagami_read(0, buf, sizeof(buf));
        if (bytes > 0) {
            for (int i = 0; i < bytes; ++i) {
                if (buf[i] == 'q' || buf[i] == 'Q') {
                    print("\fExiting System Monitor...\n");
                    return 0;
                }
            }
        }

        sagami_sleep(1000);
    }
    return 0;
}
