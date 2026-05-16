#include "sagami/compositor/SagamiNativeBackend.hpp"

#include <cstdio>

int main() {
    sagami::compositor::SagamiNativeBackend backend;
    if (!backend.openDevices()) {
        std::fprintf(stderr, "failed to open SagamiOS native devices\n");
        return 1;
    }

    const auto& mode = backend.mode();
    std::printf("display: %ux%u pitch=%u bpp=%u size=%u\n",
        mode.width,
        mode.height,
        mode.pitch,
        mode.bpp,
        mode.framebuffer_size);

    backend.pageFlip();
    backend.closeDevices();
    return 0;
}
