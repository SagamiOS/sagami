#pragma once

#include "SagamiOsAbi.hpp"

#include <cstdint>

namespace sagami::compositor {

class SagamiNativeBackend {
public:
    bool openDevices();
    void closeDevices();

    [[nodiscard]] bool valid() const { return display_fd_ >= 0 && input_fd_ >= 0; }
    [[nodiscard]] const abi::DisplayModeInfo& mode() const { return mode_; }
    [[nodiscard]] uint32_t* framebuffer() const { return framebuffer_; }

    bool pollDisplay();
    bool pageFlip();
    bool readInput(abi::InputEvent& event);

private:
    int display_fd_ = -1;
    int input_fd_ = -1;
    abi::DisplayModeInfo mode_ {};
    uint32_t* framebuffer_ = nullptr;
};

} // namespace sagami::compositor
