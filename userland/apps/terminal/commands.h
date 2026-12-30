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

static void command_hostname(void) {
    char buffer[64];
    if (read_whole_file("/etc/hostname", buffer, sizeof(buffer)) > 0) {
        print(buffer);
    } else {
        print("sagamios\n");
    }
}
