#pragma once

// Sagami Compositor: the software compositing foundation for
// Aero Glass-style translucent window frames.
//
// This header is the umbrella include; the implementation is
// split by responsibility under kernel/SagamiCompositor/:
//   compositor/ - Z-order layer stack + dirty-region damage,
//                 glass title-bar / panel helpers, status codes
//   surface/    - non-owning premultiplied-alpha pixel views and
//                 a fixed-slot pool over caller-provided memory
//   blending/   - Source Over with pixel alpha, constant alpha
//                 and colour key, plus pixel-format conversion
//   blur/       - separable two-pass box blur (backdrop blur)
//   shadow/     - blurred-silhouette drop shadows
//   backend/    - which compositor backends actually exist
//   tests/      - host unit tests (make test-host-compositor)
//
// Everything here is CPU software compositing. No GPU is
// initialised in SagamiOS, so the Intel/NVIDIA backends report
// themselves unavailable and selection falls back to software;
// nothing in this module claims hardware acceleration. The
// desktop does not draw through this module yet: it is the
// tested foundation a later desktop integration can build on,
// and the existing desktop shadow/alpha path is unchanged.
//
// Ownership rules (kernel-safe, no hidden allocation):
//   * Surface is a view. It never allocates and never frees;
//     the caller owns the pixel buffer and must keep it alive
//     for as long as the view is used.
//   * SurfacePool carves fixed-size slots out of one backing
//     buffer the caller provides (static storage or kmalloc).
//     The pool never allocates either. acquire() hands out a
//     generation-tagged handle; release() with a stale or
//     already-released handle is rejected, so double frees
//     cannot corrupt the pool. shutdown() refuses while slots
//     are still checked out, which makes leaks visible instead
//     of silently reclaiming memory other code may still read.
//   * Scratch surfaces for blur/shadow/glass are caller-owned
//     too, so a composite pass performs zero allocation.

#include "SagamiCompositor/backend/Backend.hpp"
#include "SagamiCompositor/blending/Blending.hpp"
#include "SagamiCompositor/blur/Blur.hpp"
#include "SagamiCompositor/compositor/Compositor.hpp"
#include "SagamiCompositor/compositor/Glass.hpp"
#include "SagamiCompositor/compositor/Status.hpp"
#include "SagamiCompositor/shadow/Shadow.hpp"
#include "SagamiCompositor/surface/Surface.hpp"
#include "SagamiCompositor/surface/SurfacePool.hpp"
