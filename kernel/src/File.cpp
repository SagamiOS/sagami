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

namespace {
volatile int32_t g_pending_python_app = -1;
} // namespace

void requestPythonAppLaunch(int32_t index) {
    g_pending_python_app = index;
}

int32_t consumePythonAppLaunch() {
    const int32_t index = g_pending_python_app;
    g_pending_python_app = -1;
    return index;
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

int32_t FileDescriptorTable::installAt(uint32_t fd, File* file) {
    if (fd >= max_files || file == nullptr) {
        return -9; // EBADF
    }
    if (files_[fd] == file) {
        return static_cast<int32_t>(fd);
    }
    if (files_[fd] != nullptr) {
        close(fd);
    }
    files_[fd] = file;
    return static_cast<int32_t>(fd);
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

    files_[fd] = nullptr;
    if (file->ref_count > 1) {
        --file->ref_count;
        return 0;
    }
    if (file->ops != nullptr && file->ops->close != nullptr) {
        const int32_t result = file->ops->close(*file);
        if (result < 0) {
            return result;
        }
    }
    file->ref_count = 1; // ready for the slot's next open
    return 0;
}

File* FileDescriptorTable::duplicate(uint32_t fd) {
    File* file = get(fd);
    if (file != nullptr) ++file->ref_count;
    return file;
}

namespace {

struct PipeBuffer {
    char data[4096] {};
    uint32_t read_pos = 0;
    uint32_t write_pos = 0;
    uint32_t count = 0;
    bool read_open = false;
    bool write_open = false;
    bool used = false;
    File read_file;
    File write_file;
};
PipeBuffer g_pipes[8];

int32_t pipeRead(File& file, char* buffer, uint32_t length) {
    auto* pipe = static_cast<PipeBuffer*>(file.private_data);
    if (pipe == nullptr) return -14;
    uint32_t count = 0;
    while (count < length && pipe->count > 0) {
        buffer[count++] = pipe->data[pipe->read_pos];
        pipe->read_pos = (pipe->read_pos + 1) % sizeof(pipe->data);
        --pipe->count;
    }
    return static_cast<int32_t>(count);
}
int32_t pipeWrite(File& file, const char* buffer, uint32_t length) {
    auto* pipe = static_cast<PipeBuffer*>(file.private_data);
    if (pipe == nullptr) return -14;
    if (!pipe->read_open) return -32; // EPIPE
    uint32_t count = 0;
    while (count < length && pipe->count < sizeof(pipe->data)) {
        pipe->data[pipe->write_pos] = buffer[count++];
        pipe->write_pos = (pipe->write_pos + 1) % sizeof(pipe->data);
        ++pipe->count;
    }
    if (count == 0 && length > 0) return -11; // EAGAIN: full
    return static_cast<int32_t>(count);
}
uint32_t pipeReadPoll(File& file) {
    auto* pipe = static_cast<PipeBuffer*>(file.private_data);
    return pipe != nullptr && pipe->count > 0 ? 1u : 0u;
}
uint32_t pipeWritePoll(File& file) {
    auto* pipe = static_cast<PipeBuffer*>(file.private_data);
    return pipe != nullptr && pipe->count < sizeof(pipe->data) ? 2u : 0u;
}
int32_t pipeReadClose(File& file) {
    auto* pipe = static_cast<PipeBuffer*>(file.private_data);
    if (pipe != nullptr) {
        pipe->read_open = false;
        if (!pipe->write_open) pipe->used = false;
    }
    return 0;
}
int32_t pipeWriteClose(File& file) {
    auto* pipe = static_cast<PipeBuffer*>(file.private_data);
    if (pipe != nullptr) {
        pipe->write_open = false;
        if (!pipe->read_open) pipe->used = false;
    }
    return 0;
}
const FileOps g_pipe_read_ops {.read = pipeRead, .poll = pipeReadPoll, .close = pipeReadClose};
const FileOps g_pipe_write_ops {.write = pipeWrite, .poll = pipeWritePoll, .close = pipeWriteClose};

} // namespace

bool createPipe(File*& read_end, File*& write_end) {
    for (auto& pipe : g_pipes) {
        if (!pipe.used) {
            pipe = {};
            pipe.used = true;
            pipe.read_open = true;
            pipe.write_open = true;
            pipe.read_file.ops = &g_pipe_read_ops;
            pipe.read_file.private_data = &pipe;
            pipe.read_file.close_on_close = true;
            pipe.write_file.ops = &g_pipe_write_ops;
            pipe.write_file.private_data = &pipe;
            pipe.write_file.close_on_close = true;
            read_end = &pipe.read_file;
            write_end = &pipe.write_file;
            return true;
        }
    }
    return false;
}

FileDescriptorTable& kernelFdTable() {
    UserProcess* current = currentProcess();
    if (current != nullptr) {
        return current->fd_table;
    }
    return g_kernel_fd_table;
}

} // namespace sagami::kernel
