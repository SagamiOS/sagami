#include "sagami/compositor/WlrootsCompositor.hpp"

int main() {
    sagami::compositor::WlrootsCompositor compositor;
    if (!compositor.initialize()) {
        return 1;
    }

    return compositor.run();
}
