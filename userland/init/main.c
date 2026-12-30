static inline long syscall3(int number, long arg0, long arg1, long arg2) {
    long result;
    register long r10 __asm__("r10") = arg1;
    __asm__ volatile(
        "syscall"
        : "=a"(result)
        : "a"(number), "b"(arg0), "r"(r10), "d"(arg2)
        : "rcx", "r11", "memory");
    return result;
}

static int write(int fd, const char* text, int length) {
    return (int)syscall3(2, fd, (long)text, length);
}

static int open(const char* path, int flags) {
    return (int)syscall3(6, (long)path, flags, 0);
}

static int close(int fd) {
    return (int)syscall3(7, fd, 0, 0);
}

static int read(int fd, char* buffer, int length) {
    return (int)syscall3(9, fd, (long)buffer, length);
}

static int poll_fd(int fd) {
    return (int)syscall3(4, fd, 0, 0);
}

static int socketpair(int out_fds[2]) {
    return (int)syscall3(10, (long)out_fds, 0, 0);
}

static int sendfd(int socket_fd, int fd_to_send) {
    return (int)syscall3(11, socket_fd, fd_to_send, 0);
}

static int recvfd(int socket_fd) {
    return (int)syscall3(12, socket_fd, 0, 0);
}

static int ftruncate(int fd, int size) {
    return (int)syscall3(13, fd, size, 0);
}

static int memfd_create(int size) {
    return (int)syscall3(8, size, 0, 0);
}

static void* mmap(void* address, int length, int fd) {
    return (void*)syscall3(3, (long)address, length, fd);
}

struct DisplayModeInfo {
    unsigned int width;
    unsigned int height;
    unsigned int pitch;
    unsigned int bpp;
    unsigned int framebuffer_size;
};

struct DisplayCommand {
    unsigned int type;
    unsigned int buffer_id;
};

struct DisplayEvent {
    unsigned int type;
    unsigned int sequence;
};

static void draw_display_test(int console) {
    int display = open("/dev/display0", 0);
    if (display < 0) {
        write(console, "open /dev/display0 failed\n", 26);
        return;
    }

    struct DisplayModeInfo mode;
    int read_count = read(display, (char*)&mode, sizeof(mode));
    if (read_count == (int)sizeof(mode)) {
        write(console, "display mode read\n", 18);
        unsigned int map_size = mode.framebuffer_size;
        unsigned int* pixels = (unsigned int*)mmap((void*)0x04020000L, map_size, display);
        if ((long)pixels >= 0) {
            for (unsigned int y = 0; y < 24 && y < mode.height; ++y) {
                for (unsigned int x = 0; x < 160 && x < mode.width; ++x) {
                    unsigned int index = (y * mode.pitch + x * 4) / 4;
                    pixels[index] = 0x00FF3366;
                }
            }
            write(console, "display mmap draw\n", 18);

            struct DisplayCommand command;
            command.type = 1;
            command.buffer_id = 0;
            write(display, (const char*)&command, sizeof(command));

            for (int attempt = 0; attempt < 100000; ++attempt) {
                if (poll_fd(display) & 1) {
                    struct DisplayEvent event;
                    int event_read = read(display, (char*)&event, sizeof(event));
                    if (event_read == (int)sizeof(event)) {
                        if (event.type == 1) {
                            write(console, "display vblank\n", 15);
                        } else if (event.type == 2) {
                            write(console, "display page flip complete\n", 27);
                            break;
                        }
                    }
                }
            }
        }
    }

    close(display);
}

static void input_device_test(int console) {
    int input = open("/dev/input/event0", 0);
    if (input < 0) {
        write(console, "open /dev/input/event0 failed\n", 30);
        return;
    }

    poll_fd(input);
    write(console, "input device open\n", 18);
    close(input);
}

int main(void) {
    static const char message[] = "hello from SagamiOS init\n";
    static const char mmap_message[] = "hello from mmap memory\n";
    int console = open("/dev/console", 0);
    if (console >= 0) {
        write(console, message, sizeof(message) - 1);
        int memfd = memfd_create(0);
        if (memfd >= 0) {
            ftruncate(memfd, 4096);
            char* shared = (char*)mmap((void*)0x04010000L, 4096, memfd);
            if ((long)shared >= 0) {
                for (int i = 0; i < (int)sizeof(mmap_message) - 1; ++i) {
                    shared[i] = mmap_message[i];
                }
                write(console, shared, sizeof(mmap_message) - 1);
            }
            int sockets[2];
            if (socketpair(sockets) == 0) {
                write(sockets[0], "socket hello\n", 13);
                if (poll_fd(sockets[1]) & 1) {
                    char buffer[32];
                    int read_count = read(sockets[1], buffer, 13);
                    if (read_count > 0) {
                        write(console, buffer, read_count);
                    }
                }
                sendfd(sockets[0], memfd);
                int received = recvfd(sockets[1]);
                if (received >= 0) {
                    write(console, "fd passed\n", 10);
                    close(received);
                }
                close(sockets[0]);
                close(sockets[1]);
            }
            close(memfd);
        }
        draw_display_test(console);
        input_device_test(console);
        close(console);
    } else {
        write(1, "open /dev/console failed\n", 25);
    }
    return 0;
}
