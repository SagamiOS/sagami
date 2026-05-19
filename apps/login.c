#include "sagami_syscalls.h"

static int console_fd = -1;

static int strlen_s(const char* s) {
    const char* p = s;
    while (*p != '\0') {
        p++;
    }
    return (int)(p - s);
}

static void console_init(void) {
    console_fd = sagami_open("/dev/console", 0);
    if (console_fd < 0) {
        console_fd = 1; // fallback to stdout
    }
}

static void console_putchar(char c) {
    sagami_write(console_fd, &c, 1);
}

static void console_puts(const char *s) {
    sagami_write(console_fd, s, strlen_s(s));
}

static int console_getchar(void) {
    char c;
    while (sagami_read(console_fd, &c, 1) != 1) {
        /* spin */
    }
    return (unsigned char)c;
}

static int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *(unsigned char *)a - *(unsigned char *)b;
}

static int read_line(char *buf, int size) {
    int i = 0;
    while (i < size - 1) {
        int c = console_getchar();
        if (c == '\r' || c == '\n') {
            console_putchar('\n');
            buf[i] = '\0';
            return i;
        }
        if (c == '\b' || c == 127) { // backspace or delete
            if (i > 0) {
                i--;
                console_putchar('\b');
                console_putchar(' ');
                console_putchar('\b');
            }
            continue;
        }
        if (c >= 32 && c < 127) {
            if (i < size - 1) {
                buf[i] = c;
                i++;
                console_putchar(c);
            }
        }
    }
    buf[size - 1] = '\0';
    return size - 1;
}

static int read_password(char *buf, int size) {
    int i = 0;
    console_puts("Password: ");
    while (i < size - 1) {
        int c = console_getchar();
        if (c == '\r' || c == '\n') {
            console_putchar('\n');
            buf[i] = '\0';
            return i;
        }
        if (c == '\b' || c == 127) {
            if (i > 0) {
                i--;
                console_puts("\b \b");
            }
            continue;
        }
        if (c >= 32 && c < 127) {
            if (i < size - 1) {
                buf[i] = c;
                i++;
                console_puts("*");
            }
        }
    }
    buf[size - 1] = '\0';
    return size - 1;
}

int main(void) {
    console_init();

    console_puts("SagamiOS login\n");
    console_puts("Debug: login program started\n");

    char username[32];
    char password[32];

    while (1) {
        console_puts("login: ");
        if (read_line(username, sizeof(username)) <= 0) {
            continue;
        }

        int len = read_password(password, sizeof(password));
        if (len <= 0) {
            continue;
        }

        /* Simple hardcoded credentials */
        if (strcmp(username, "root") == 0 && strcmp(password, "0406") == 0) {
            console_puts("Login successful\n");
            return 0;
        } else {
            console_puts("Login incorrect\n");
        }
    }

    return 0;
}