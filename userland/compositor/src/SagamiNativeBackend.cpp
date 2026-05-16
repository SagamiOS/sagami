#include "sagami/compositor/SagamiNativeBackend.hpp"

#ifdef __linux__
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace sagami::compositor {

bool SagamiNativeBackend::openDevices() {
#ifdef __linux__
    display_fd_ = ::open(abi::display_device, O_RDWR);
    input_fd_ = ::open(abi::input_device, O_RDONLY);
    if (display_fd_ < 0 || input_fd_ < 0) {
        closeDevices();
        return false;
    }

    if (::read(display_fd_, &mode_, sizeof(mode_)) != static_cast<ssize_t>(sizeof(mode_))) {
        closeDevices();
        return false;
    }

    framebuffer_ = static_cast<uint32_t*>(
        ::mmap(nullptr, mode_.framebuffer_size, PROT_READ | PROT_WRITE, MAP_SHARED, display_fd_, 0));
    if (framebuffer_ == MAP_FAILED) {
        framebuffer_ = nullptr;
        closeDevices();
        return false;
    }

    return true;
#else
    return false;
#endif
}

void SagamiNativeBackend::closeDevices() {
#ifdef __linux__
    if (framebuffer_ != nullptr) {
        ::munmap(framebuffer_, mode_.framebuffer_size);
        framebuffer_ = nullptr;
    }
    if (display_fd_ >= 0) {
        ::close(display_fd_);
        display_fd_ = -1;
    }
    if (input_fd_ >= 0) {
        ::close(input_fd_);
        input_fd_ = -1;
    }
#endif
}

bool SagamiNativeBackend::pollDisplay() {
#ifdef __linux__
    pollfd fd {
        .fd = display_fd_,
        .events = static_cast<short>(abi::poll_in),
        .revents = 0,
    };
    return ::poll(&fd, 1, 0) > 0 && (fd.revents & abi::poll_in) != 0;
#else
    return false;
#endif
}

bool SagamiNativeBackend::pageFlip() {
#ifdef __linux__
    struct DisplayCommand {
        uint32_t type;
        uint32_t buffer_id;
    };
    DisplayCommand command {
        .type = 1,
        .buffer_id = 0,
    };
    return ::write(display_fd_, &command, sizeof(command)) == static_cast<ssize_t>(sizeof(command));
#else
    return false;
#endif
}

bool SagamiNativeBackend::readInput(abi::InputEvent& event) {
#ifdef __linux__
    return ::read(input_fd_, &event, sizeof(event)) == static_cast<ssize_t>(sizeof(event));
#else
    (void)event;
    return false;
#endif
}

} // namespace sagami::compositor
