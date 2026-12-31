#include "sagami/kernel/SagamiVulkan.hpp"

#ifndef SAGAMI_HOST_TEST
#include "sagami/kernel/Serial.hpp"
#endif

namespace sagami::kernel {

SagamiVkResult sagamiVkEnumerateInstanceVersion(
    uint32_t& version_out) {
    version_out = kSagamiVkSkeletonVersion;
    return SagamiVkResult::Success;
}

SagamiVkResult sagamiVkCreateInstance() {
    // No ICD is registered and no GPU is initialised. A loader
    // in this state must not invent an instance.
    return SagamiVkResult::ErrorIncompatibleDriver;
}

SagamiVkResult sagamiVkEnumeratePhysicalDevices(
    uint32_t& count_out) {
    count_out = 0;
    return SagamiVkResult::ErrorIncompatibleDriver;
}

uint32_t sagamiVulkanPhysicalDeviceCount() {
    return 0;
}

const char* sagamiVulkanStatus() {
    return "not available (no Vulkan ICD, no GPU initialised, "
           "0 physical devices)";
}

void initializeSagamiVulkan() {
#ifndef SAGAMI_HOST_TEST
    serialWrite("vulkan: ");
    serialWrite(sagamiVulkanStatus());
    serialWrite("; instance creation returns "
                "VK_ERROR_INCOMPATIBLE_DRIVER\n");
#endif
}

} // namespace sagami::kernel
