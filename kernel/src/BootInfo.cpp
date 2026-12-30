#include "sagami/kernel/BootInfo.hpp"

namespace sagami::kernel {

bool findFramebufferInfo(const Multiboot2Info* info, FramebufferInfo& out) {
    if (info == nullptr) {
        return false;
    }
    const uintptr_t start = reinterpret_cast<uintptr_t>(info) + sizeof(Multiboot2Info);
    const uintptr_t end = reinterpret_cast<uintptr_t>(info) + info->total_size;
    for (uintptr_t scan = start; scan + sizeof(Multiboot2Tag) <= end;) {
        const auto* tag = reinterpret_cast<const Multiboot2Tag*>(scan);
        if (tag->type == kMultiboot2TagTypeEnd || tag->size < sizeof(Multiboot2Tag)) {
            break;
        }
        if (tag->type == kMultiboot2TagTypeFramebuffer &&
            tag->size >= sizeof(Multiboot2FramebufferTag)) {
            const auto* fb = reinterpret_cast<const Multiboot2FramebufferTag*>(tag);
            out = {
                .address = fb->framebuffer_addr,
                .pitch = fb->framebuffer_pitch,
                .width = fb->framebuffer_width,
                .height = fb->framebuffer_height,
                .bpp = fb->framebuffer_bpp,
                .type = fb->framebuffer_type,
                .red_pos = fb->color_info[0],
                .green_pos = fb->color_info[2],
                .blue_pos = fb->color_info[4],
                .red_mask = fb->color_info[1],
                .green_mask = fb->color_info[3],
                .blue_mask = fb->color_info[5],
            };
            // Only direct-colour modes the desktop can draw into are
            // reported; an indexed/text/odd-bpp mode falls through to
            // the caller's fallback instead of being drawn into.
            return framebufferInfoUsable(out);
        }
        scan += (tag->size + 7u) & ~static_cast<uintptr_t>(7);
    }
    return false;
}

} // namespace sagami::kernel
