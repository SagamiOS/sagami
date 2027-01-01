# Sagami Compositor

The Sagami Compositor is the software compositing foundation
for Aero Glass-style translucent window frames: premultiplied
alpha surfaces, Source Over blending, backdrop blur, drop
shadows and tinted glass panels. It lives under
`kernel/SagamiCompositor/`, in the
`sagami::kernel::compositor` namespace, split by
responsibility:

```
kernel/SagamiCompositor/
  compositor/  Z-order stack, damage tracking, glass panels,
               status codes
  surface/     premultiplied surfaces, formats, surface pool
  blending/    Source Over layer compositing
  blur/        separable box/Gaussian blur (backdrop blur)
  shadow/      blurred-silhouette drop shadows
  backend/     backend availability and selection
  tests/       host unit tests
```

`kernel/include/sagami/kernel/SagamiCompositor.hpp` is the
umbrella header that includes every module header; including
a single module header (for example
`SagamiCompositor/blur/Blur.hpp`) also works. Shared internal
helpers (geometry intersection, pixel packing, premultiplied
arithmetic) live in `surface/SurfaceInternal.hpp`, with the
blur-radius clamp in `blur/BlurInternal.hpp`; neither is
public API.

**Current status, stated plainly:** this is a tested
foundation, not a finished desktop feature. The desktop does
not draw through the compositor yet; its existing alpha and
layered-rect shadow path is unchanged. Wiring the compositor
into the desktop render loop (per-window surfaces, glass
title bars, damage-driven recomposite) is the next step and
has not been done. Everything here runs on the CPU. No GPU
is initialised in SagamiOS, so there is no hardware
compositing, and nothing in this module claims otherwise.

## Surfaces and ownership

A `Surface` is a non-owning view over caller-owned 32bpp
pixels with an explicit stride. It never allocates and never
frees; the caller keeps the buffer alive while the view is in
use. Geometry is validated on creation (non-null, 1..16384
per axis, stride at least the width, no size overflow), and
stride padding is never touched.

Colour is premultiplied: each channel is already scaled by
alpha/255, so `r,g,b <= a` always holds and Source Over is a
plain `src + dst*(1-src.a)` per channel. Straight colour is
converted at the boundary with `premultiply()` /
`unpremultiply()`.

Pixel formats are named from the most significant byte of the
`uint32_t` value to the least: `ARGB8888` (`0xAARRGGBB`, the
canonical format), `BGRA8888`, `RGBA8888`, `ABGR8888`, and
the opaque `XRGB8888` / `BGRX8888`. Conversion between alpha
formats preserves premultiplied values exactly; conversion to
an X format unpremultiplies first so the visible colour
survives, and reading an X format yields alpha 255.

For scratch surfaces (blur, shadow, glass) the caller either
supplies its own buffer or checks one out of a `SurfacePool`:
fixed-size slots carved from one caller-provided backing
buffer (static storage or `kmalloc`). The pool itself never
allocates, which gives a hard memory bound and zero
fragmentation at the cost of flexibility — a surface larger
than a slot fails with `pool-exhausted` instead of allocating.
Handles are generation-tagged, so releasing a stale or
already-released handle is rejected (`not-allocated`) rather
than corrupting the pool, and `shutdown()` refuses while
slots are still checked out, making leaks visible instead of
silently reclaiming memory other code may still read. A
composite pass performs zero allocation.

## Blending and layer stacks

`compositeLayers()` draws up to 64 layers onto a destination
surface in Z order (ascending; ties keep array order, later
on top), clipped to the destination, an optional clip rect
and an optional per-layer clip. All intersection arithmetic
is 64-bit, so hostile coordinates near `INT32_MAX` clip to
nothing instead of wrapping. Each layer supports:

- **Pixel alpha** (premultiplied Source Over), or opaque
  treatment with pixel alpha ignored, matching layered-window
  semantics without `AC_SRC_ALPHA`.
- **Constant alpha** for the whole layer; zero skips the
  layer entirely.
- **Colour key**: pixels whose straight RGB equals the key
  are fully transparent (key alpha is ignored, and
  translucent key-coloured pixels are keyed too).

Optimisations: fully transparent layers and pixels are
skipped, opaque pixels take a direct-store path, and a
same-format opaque X-format layer copies whole rows.
Occlusion culling skips pixels under a structurally opaque
layer above (X format, or pixel alpha ignored, at constant
alpha 255 with no colour key), since that layer overwrites
them opaquely later in the same pass. `CompositeStats`
counts blended / copied / skipped / occluded pixels so the
fast paths are observable in tests. The host test also
benchmarks a 1024x768 backdrop plus a blurred glass panel
and a 50% layered panel and prints the host milliseconds
per frame; that is a host number, not a guest frame rate.

## Dirty regions

Damage tracking reuses the existing desktop `DirtyRegion`
(up to 24 rects, overlapping/touching rects coalesce, overflow
collapses to one bounding rect). Two findings from reusing
it: its clamp arithmetic is 32-bit, so the compositor
intersects damage rects with its bounds in 64-bit first and
only hands safe rects to `DirtyRegion::add()`; and its rects
are screen coordinates, so `compositeLayersDirty()` re-clips
each rect to the destination surface. `Compositor::composite()`
redraws only damaged rects and clears damage on success;
with no damage it is a no-op. The destination size must match
the compositor size. Statistics accumulate across dirty rects
(a layer drawn for two rects counts twice).

## Backdrop blur

`blurBoxRegion()` is a separable two-pass (horizontal, then
vertical) sliding-window box blur over a clipped region, in
premultiplied space so transparent pixels bleed no colour.
Edges replicate the border pixel instead of darkening.
Radius is clamped to 64; 1..4 iterations repeat the box.
`blurGaussianRegion()` is the Aero backdrop blur: separable
binomial (discrete Gaussian) weights C(2r, r+k), radius
clamped to 16, same premultiplied/edge rules. The caller
supplies a scratch surface at least as large as the region;
it must not alias the surface being blurred, and it must
carry alpha when the surface does. Neither is a match for
any vendor kernel. The Win32 runtime implements the same
model (premultiplied Gaussian-approximation backdrop blur,
colourisation, specular glass) in `win32_compositor.h` and
is verified on the QEMU screen; this kernel module is not
yet wired into the native desktop.

## Drop shadows

`generateShadowSurface()` renders a rounded-rect silhouette
at a peak alpha and blurs it (two box iterations), producing
a premultiplied shadow surface of window size plus twice the
blur radius. `compositeDropShadow()` generates and composites
it at a caller-chosen offset in one call, using caller-owned
shadow and scratch surfaces. The silhouette includes the area
under the window itself: under an opaque window that is
invisible, and under a translucent frame it darkens the
backdrop the way a real shadow behind glass would, but it is
not a frame-shaped shadow cut-out. The existing desktop
layered-rect shadow remains in use until desktop integration.

## Glass panels and title bars

`compositeGlassPanel()` copies the backdrop region into the
destination, Gaussian-blurs it, lifts its saturation
(`saturation_percent`, default 118), then blends a tint, a
vertical sheen and a diagonal specular reflection over it —
the visual core of Aero Glass. Backdrop and destination share
coordinates, and passing the same surface for both blurs in
place. `compositeTitleBarGlass()` adds the finishing lines:
a light highlight along the top edge and a darker border
along the bottom. Text and caption buttons are drawn by the
caller afterwards; the compositor knows nothing about window
chrome layout.

## Backends

`queryBackend()` reports availability honestly: the software
backend always works and is labelled not hardware
accelerated; the Intel and NVIDIA backends report
unavailable (GPU not initialised / detection only, no
compositor blitter to submit to). `selectBackend()` and
`Compositor::init()` honour a preferred backend only when it
is actually available and otherwise fall back to software,
with `backend()` saying which one is really in use. When a
GPU driver eventually initialises, it can register behind
this interface without changing callers — the same fallback
pattern as BasicRender and BasicDisplay (see `docs/gpu.md`).
Real Intel/NVIDIA hardware behaviour is unverified; QEMU has
no such device, so the correct QEMU result is the software
backend.

## Tests

`make test-host-compositor` runs the host unit tests in
`kernel/SagamiCompositor/tests/compositor_host_test.cpp`
for format
conversion, surface validation, the pool (exhaustion, double
release, stale handles, leak-refusing shutdown), blending
modes, colour key, Z-order, clipping, the opaque fast paths,
dirty-region damage, blur (including the premultiplied
invariant), shadows, glass/title-bar helpers and backend
selection. Passing proves the software logic, not GPU
hardware and not the desktop integration, neither of which
exists yet. `make test-host-gpu` is unaffected.
