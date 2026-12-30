#include "sagami/kernel/InputQueue.hpp"

namespace sagami::kernel {

namespace {
InputQueue g_input_queue;
InputQueue g_user_input_queue;
}

bool InputQueue::push(const InputEvent& event) {
    const uint32_t next = (write_ + 1) % capacity;
    if (next == read_) {
        return false;
    }

    events_[write_] = event;
    write_ = next;
    return true;
}

bool InputQueue::pop(InputEvent& event) {
    if (read_ == write_) {
        return false;
    }

    event = events_[read_];
    read_ = (read_ + 1) % capacity;
    return true;
}

bool InputQueue::hasEvents() const {
    return read_ != write_;
}

InputQueue& inputQueue() {
    return g_input_queue;
}

InputQueue& userInputQueue() {
    return g_user_input_queue;
}

} // namespace sagami::kernel
