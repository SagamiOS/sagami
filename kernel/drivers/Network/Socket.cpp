#include "sagami/kernel/Socket.hpp"

#include "sagami/kernel/MemoryObject.hpp"

namespace sagami::kernel {

namespace {

constexpr uint32_t kMaxSockets = 16;
constexpr uint32_t kBufferSize = 512;
constexpr uint32_t kFdQueueSize = 8;

struct Socket {
    char buffer[kBufferSize] {};
    uint32_t read = 0;
    uint32_t write = 0;
    uint32_t count = 0;
    uint32_t fd_queue[kFdQueueSize] {};
    uint32_t fd_read = 0;
    uint32_t fd_write = 0;
    uint32_t fd_count = 0;
    Socket* peer = nullptr;
};

Socket g_sockets[kMaxSockets];
File g_socket_files[kMaxSockets];
bool g_used[kMaxSockets] {};

Socket* socketFromFile(File& file) {
    return static_cast<Socket*>(file.private_data);
}

int32_t socketRead(File& file, char* buffer, uint32_t length) {
    Socket* socket = socketFromFile(file);
    if (socket == nullptr) {
        return -9;
    }

    uint32_t copied = 0;
    while (copied < length && socket->count > 0) {
        buffer[copied++] = socket->buffer[socket->read];
        socket->read = (socket->read + 1) % kBufferSize;
        --socket->count;
    }
    return static_cast<int32_t>(copied);
}

int32_t socketWrite(File& file, const char* buffer, uint32_t length) {
    Socket* socket = socketFromFile(file);
    if (socket == nullptr || socket->peer == nullptr) {
        return -9;
    }

    Socket* peer = socket->peer;
    uint32_t copied = 0;
    while (copied < length && peer->count < kBufferSize) {
        peer->buffer[peer->write] = buffer[copied++];
        peer->write = (peer->write + 1) % kBufferSize;
        ++peer->count;
    }
    return static_cast<int32_t>(copied);
}

uint32_t socketPoll(File& file) {
    Socket* socket = socketFromFile(file);
    if (socket == nullptr) {
        return 0;
    }

    uint32_t events = kPollOut;
    if (socket->count > 0 || socket->fd_count > 0) {
        events |= kPollIn;
    }
    return events;
}

int32_t socketClose(File& file) {
    Socket* socket = socketFromFile(file);
    if (socket == nullptr) {
        return 0;
    }

    for (uint32_t i = 0; i < kMaxSockets; ++i) {
        if (&g_sockets[i] == socket) {
            g_used[i] = false;
            if (socket->peer != nullptr) {
                socket->peer->peer = nullptr;
            }
            g_sockets[i] = {};
            g_socket_files[i] = {};
            return 0;
        }
    }
    return 0;
}

const FileOps g_socket_ops {
    .read = socketRead,
    .write = socketWrite,
    .poll = socketPoll,
    .close = socketClose,
};

int32_t allocateSocket(Socket** out_socket, File** out_file) {
    for (uint32_t i = 0; i < kMaxSockets; ++i) {
        if (g_used[i]) {
            continue;
        }
        g_used[i] = true;
        g_sockets[i] = {};
        g_socket_files[i] = {};
        g_socket_files[i].ops = &g_socket_ops;
        g_socket_files[i].private_data = &g_sockets[i];
        *out_socket = &g_sockets[i];
        *out_file = &g_socket_files[i];
        return 0;
    }
    return -24;
}

} // namespace

SocketPairResult createSocketPair() {
    Socket* a = nullptr;
    Socket* b = nullptr;
    File* file_a = nullptr;
    File* file_b = nullptr;

    if (allocateSocket(&a, &file_a) < 0 || allocateSocket(&b, &file_b) < 0) {
        return {};
    }

    a->peer = b;
    b->peer = a;

    const int32_t fd0 = kernelFdTable().install(file_a);
    const int32_t fd1 = kernelFdTable().install(file_b);
    return {fd0, fd1};
}

int32_t socketSendFd(uint32_t socket_fd, uint32_t fd_to_send) {
    File* file = kernelFdTable().get(socket_fd);
    File* sent = kernelFdTable().duplicate(fd_to_send);
    if (file == nullptr || sent == nullptr) {
        return -9;
    }

    Socket* socket = socketFromFile(*file);
    if (socket == nullptr || socket->peer == nullptr || socket->peer->fd_count >= kFdQueueSize) {
        return -22;
    }

    Socket* peer = socket->peer;
    peer->fd_queue[peer->fd_write] = fd_to_send;
    peer->fd_write = (peer->fd_write + 1) % kFdQueueSize;
    ++peer->fd_count;
    return 0;
}

int32_t socketRecvFd(uint32_t socket_fd) {
    File* file = kernelFdTable().get(socket_fd);
    if (file == nullptr) {
        return -9;
    }

    Socket* socket = socketFromFile(*file);
    if (socket == nullptr || socket->fd_count == 0) {
        return -11; // EAGAIN
    }

    const uint32_t original_fd = socket->fd_queue[socket->fd_read];
    socket->fd_read = (socket->fd_read + 1) % kFdQueueSize;
    --socket->fd_count;

    File* original = kernelFdTable().duplicate(original_fd);
    if (original == nullptr) {
        return -9;
    }
    retainMemoryObjectFile(*original);
    return kernelFdTable().install(original);
}

} // namespace sagami::kernel
