#pragma once

#include "sagami/kernel/File.hpp"

#include <stdint.h>

namespace sagami::kernel {

constexpr uint32_t kPollIn = 1 << 0;
constexpr uint32_t kPollOut = 1 << 1;

struct SocketPairResult {
    int32_t fd0 = -1;
    int32_t fd1 = -1;
};

SocketPairResult createSocketPair();
int32_t socketSendFd(uint32_t socket_fd, uint32_t fd_to_send);
int32_t socketRecvFd(uint32_t socket_fd);

} // namespace sagami::kernel
