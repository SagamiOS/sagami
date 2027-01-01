#pragma once

// Blur: separable box and Gaussian blur over a clipped region,
// in premultiplied space (backdrop blur for glass panels).

#include "SagamiCompositor/surface/Surface.hpp"

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// blur: separable box blur over a region
// ----------------------------------------------------------------

static constexpr uint32_t max_blur_radius = 64;
static constexpr uint32_t max_blur_iterations = 4;

// Two-pass (horizontal then vertical) sliding-window box blur
// of a clipped region, in premultiplied space so transparent
// pixels do not bleed colour. Edges replicate the border
// pixel instead of darkening toward transparent. radius is
// clamped to max_blur_radius; iterations (1..4) repeat the
// box, approximating a Gaussian. scratch must be valid and at
// least as large as the clipped region; its format may differ.
// Radius 0 is a successful no-op. This is an approximation of
// Aero's backdrop blur, not a match for any vendor kernel.
[[nodiscard]] Status blurBoxRegion(Surface& surface, Rect rect,
                                   uint32_t radius,
                                   uint32_t iterations,
                                   Surface& scratch);

// Separable binomial (discrete Gaussian) blur: weights are the
// binomial coefficients C(2r, r+k), normalised, applied
// horizontally then vertically in premultiplied space with
// edge replication. radius is clamped to 16 (the coefficient
// table bound); iterations repeat the kernel. This is the
// backdrop blur Aero glass uses; blurBoxRegion remains for
// shadow silhouettes where a box profile is fine.
[[nodiscard]] Status blurGaussianRegion(Surface& surface, Rect rect,
                                        uint32_t radius,
                                        uint32_t iterations,
                                        Surface& scratch);

} // namespace sagami::kernel::compositor
