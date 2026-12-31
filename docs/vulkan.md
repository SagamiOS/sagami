# Vulkan support

Status: **skeleton only, no driver.** There is no Vulkan ICD,
no loader, and no userland dynamic linking to load one with,
and no GPU is initialised. No 3D application runs on this.

## What exists

`kernel/src/SagamiVulkan.cpp` is a kernel-internal API with
Vulkan-shaped results, implementing only what can be answered
truthfully today:

- Instance-version enumeration succeeds and reports 1.0.0,
  the way a loader with no ICDs still answers
  `vkEnumerateInstanceVersion`.
- Instance creation fails with `VK_ERROR_INCOMPATIBLE_DRIVER`.
- Physical-device enumeration reports zero devices with the
  same error.

Faking the rest — a created instance, an enumerated device,
advertised features — would send applications down a path
that cannot work, so it is deliberately not done. The state
is logged at boot (`vulkan: not available ...`) and shown in
the `devices` list.

This is not a linkable Vulkan ABI: applications cannot call
it. It exists so the rest of the system (device reporting,
future ICD registration) has one honest place to ask.

## What a real stack needs, in order

1. **A GPU driver that initialises**: command submission,
   GPU memory management over a real aperture/GGTT, fences
   and interrupts, reset/recovery. Today Intel is at
   precondition checks plus an opt-in read-only probe
   (`docs/intel-gpu.md`) and NVIDIA is detection-only
   (`docs/nvidia-gpu.md`); neither can execute work.
2. **A shader compiler** for the target ISA, or a translation
   path whose licence allows it. This is the largest single
   piece and is per-generation.
3. **An ICD**: the driver-side Vulkan implementation
   (instance/device/queue/command-buffer semantics, memory
   types and heaps that reflect real pools — the
   `GpuMemory` allocator is the bookkeeping layer, but its
   device-local pool does not exist until step 1).
4. **A loader and userland plumbing**: dynamic linking or an
   equivalent way for applications to reach the ICD, plus
   window-system integration on top of BasicDisplay scanout.

Each step is claimed only when it is measured working, the
same rule as the rest of the GPU work. Until step 1 exists,
the honest Vulkan answer remains zero devices.
