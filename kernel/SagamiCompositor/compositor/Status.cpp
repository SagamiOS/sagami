#include "SagamiCompositor/compositor/Status.hpp"

namespace sagami::kernel::compositor {

const char* statusName(Status status) {
    switch (status) {
    case Status::Ok: return "ok";
    case Status::NotInitialized: return "not-initialized";
    case Status::InvalidArgument: return "invalid-argument";
    case Status::PoolExhausted: return "pool-exhausted";
    case Status::NotAllocated: return "not-allocated";
    case Status::BackendUnavailable: return "backend-unavailable";
    case Status::Unsupported: return "unsupported";
    }
    return "unknown";
}

} // namespace sagami::kernel::compositor
