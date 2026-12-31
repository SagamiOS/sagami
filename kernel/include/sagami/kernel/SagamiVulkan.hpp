#pragma once

#include <stdint.h>

namespace sagami::kernel {

// Vulkan support: an honest skeleton, not a driver.
//
// There is no Vulkan ICD, no loader, and no userland dynamic
// linking to load one with, and no GPU is initialised. Faking
// success here (a created instance, an enumerated device,
// advertised features) would send applications down a path
// that cannot work, so this module implements exactly the
// part that can be answered truthfully:
//
// - Instance-version enumeration reports the skeleton's
//   version (1.0.0), the way a loader with no ICDs still
//   answers vkEnumerateInstanceVersion.
// - Instance creation fails with VK_ERROR_INCOMPATIBLE_DRIVER.
// - Physical-device enumeration reports zero devices and the
//   same error; there is no device to enumerate.
//
// This is a kernel-internal API with Vulkan-shaped results,
// not a linkable Vulkan ABI: applications cannot call it, and
// no 3D application runs on it. The design for a real stack
// (loader, ICD registration, what a driver must provide) is
// in docs/vulkan.md. When a GPU driver initialises, its ICD
// registers here and enumeration starts telling a different,
// equally measured, truth.

enum class SagamiVkResult : int32_t {
    Success = 0,
    ErrorInitializationFailed = -3,
    ErrorIncompatibleDriver = -9,
};

// VK_MAKE_API_VERSION(0, 1, 0, 0).
constexpr uint32_t kSagamiVkSkeletonVersion = (1u << 22);

SagamiVkResult sagamiVkEnumerateInstanceVersion(
    uint32_t& version_out);
// Always ErrorIncompatibleDriver today; see header comment.
SagamiVkResult sagamiVkCreateInstance();
// Zero devices, ErrorIncompatibleDriver. `count_out` is set
// even on failure so callers never read an uninitialised count.
SagamiVkResult sagamiVkEnumeratePhysicalDevices(
    uint32_t& count_out);

[[nodiscard]] uint32_t sagamiVulkanPhysicalDeviceCount();
[[nodiscard]] const char* sagamiVulkanStatus();

// Log the Vulkan state once at hardware initialisation.
void initializeSagamiVulkan();

} // namespace sagami::kernel
