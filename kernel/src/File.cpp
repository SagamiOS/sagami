#include "sagami/kernel/File.hpp"

#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/UserProcess.hpp"

namespace sagami::kernel {

namespace {

char g_stdin_buffer[256];
volatile uint32_t g_stdin_read = 0;
volatile uint32_t g_stdin_write = 0;

int32_t consoleRead(File&, char* buffer, uint32_t length) {
    uint32_t count = 0;
    while (count < length && g_stdin_read != g_stdin_write) {
        buffer[count++] = g_stdin_buffer[g_stdin_read % 256];
        g_stdin_read = g_stdin_read + 1;
    }
    return static_cast<int32_t>(count);
}

int32_t consoleWrite(File&, const char* buffer, uint32_t length) {
    if (g_desktop) {
        g_desktop->writeTerminal(buffer, length);
    }
    for (uint32_t i = 0; i < length; ++i) {
        char chunk[2] {buffer[i], '\0'};
        serialWrite(chunk);
    }
    return static_cast<int32_t>(length);
}

int32_t consoleClose(File&) {
    return 0;
}

const FileOps g_console_ops {
    .read = consoleRead,
    .write = consoleWrite,
    .close = consoleClose,
};

File g_stdin {
    .ops = &g_console_ops,
};

File g_stdout {
    .ops = &g_console_ops,
};

File g_stderr {
    .ops = &g_console_ops,
};

FileDescriptorTable g_kernel_fd_table;

} // namespace

void pushStdin(char c) {
    g_stdin_buffer[g_stdin_write % 256] = c;
    g_stdin_write = g_stdin_write + 1;
}

void FileDescriptorTable::initializeStandardFiles() {
    files_[0] = &g_stdin;
    files_[1] = &g_stdout;
    files_[2] = &g_stderr;
}

int32_t FileDescriptorTable::install(File* file) {
    for (uint32_t i = 0; i < max_files; ++i) {
        if (files_[i] == nullptr) {
            files_[i] = file;
            return static_cast<int32_t>(i);
        }
    }
    return -24; // EMFILE
}

File* FileDescriptorTable::get(uint32_t fd) {
    if (fd >= max_files) {
        return nullptr;
    }
    return files_[fd];
}

int32_t FileDescriptorTable::close(uint32_t fd) {
    File* file = get(fd);
    if (file == nullptr) {
        return -9; // EBADF
    }

    if (file->ops != nullptr && file->ops->close != nullptr) {
        const int32_t result = file->ops->close(*file);
        if (result < 0) {
            return result;
        }
    }

    files_[fd] = nullptr;
    return 0;
}

File* FileDescriptorTable::duplicate(uint32_t fd) {
    return get(fd);
}

FileDescriptorTable& kernelFdTable() {
    UserProcess* current = currentProcess();
    if (current != nullptr) {
        return current->fd_table;
    }
    return g_kernel_fd_table;
}

} // namespace sagami::kernel
