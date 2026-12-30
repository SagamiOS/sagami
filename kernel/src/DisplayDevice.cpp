#include "sagami/kernel/DisplayDevice.hpp"

#include "sagami/kernel/File.hpp"
#include "sagami/kernel/MemoryObject.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Socket.hpp"

namespace sagami::kernel {

namespace {

DisplayModeInfo g_mode;
MemoryObject g_framebuffer_object;
File g_display_file;
bool g_initialized = false;
bool g_mode_pending = true;
bool g_page_flip_pending = false;
uint32_t g_sequence = 0;
uintptr_t g_frontbuffer_address = 0;

// Client window frame storage, allocated once at the maximum size so
// the compositor's pointer never moves between submissions.
constexpr uint32_t kClientFrameMaxWidth = 1280;
constexpr uint32_t kClientFrameMaxHeight = 800;
uint32_t* g_client_pixels = nullptr;
uint32_t g_client_width = 0;
uint32_t g_client_height = 0;
uint32_t g_client_sequence = 0;
bool g_client_active = false;
bool g_client_raw_chrome = false;
char g_client_title[64] = "DOOM";

constexpr uint32_t kEventCapacity = 32;
DisplayEvent g_events[kEventCapacity];
uint32_t g_event_read = 0;
uint32_t g_event_write = 0;
uint32_t g_event_count = 0;

bool pushEvent(DisplayEvent event) {
    if (g_event_count >= kEventCapacity) {
        return false;
    }

    g_events[g_event_write] = event;
    g_event_write = (g_event_write + 1) % kEventCapacity;
    ++g_event_count;
    return true;
}

bool popEvent(DisplayEvent& event) {
    if (g_event_count == 0) {
        return false;
    }

    event = g_events[g_event_read];
    g_event_read = (g_event_read + 1) % kEventCapacity;
    --g_event_count;
    return true;
}

void copyToFrontbuffer(MemoryObject& source, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    if (g_frontbuffer_address == 0) {
        return;
    }

    if (width == 0 || height == 0 || x >= g_mode.width || y >= g_mode.height) {
        x = 0;
        y = 0;
        width = g_mode.width;
        height = g_mode.height;
    }
    if (x + width > g_mode.width) {
        width = g_mode.width - x;
    }
    if (y + height > g_mode.height) {
        height = g_mode.height - y;
    }

    auto* destination = reinterpret_cast<uint8_t*>(g_frontbuffer_address);
    auto* source_base = reinterpret_cast<uint8_t*>(source.pages[0]);

    if (x == 0 && y == 0 && width == g_mode.width && height == g_mode.height) {
        const uint32_t copy_size = source.size < g_mode.framebuffer_size ? source.size : g_mode.framebuffer_size;
        for (uint32_t i = 0; i < copy_size; ++i) {
            destination[i] = source_base[i];
        }
        return;
    }

    for (uint32_t row = 0; row < height; ++row) {
        const uint32_t byte_offset = (y + row) * g_mode.pitch + x * 4;
        const uint32_t row_bytes = width * 4;
        for (uint32_t byte = 0; byte < row_bytes; ++byte) {
            destination[byte_offset + byte] = source_base[byte_offset + byte];
        }
    }
}

bool storeClientFrame(MemoryObject& source, uint32_t width, uint32_t height) {
    if (width == 0 || height == 0 || width > kClientFrameMaxWidth ||
        height > kClientFrameMaxHeight) {
        return false;
    }
    const uint32_t byte_size = width * height * 4;
    if (byte_size > source.size) {
        return false;
    }
    if (g_client_pixels == nullptr) {
        const uint32_t frames =
            (kClientFrameMaxWidth * kClientFrameMaxHeight * 4 + kPageSize - 1) /
            kPageSize;
        const uintptr_t memory = allocateFrames(frames);
        if (memory == 0) {
            return false;
        }
        g_client_pixels = reinterpret_cast<uint32_t*>(memory);
    }
    // The source pages are not necessarily physically contiguous, so
    // copy page by page instead of treating pages[0] as a flat buffer.
    auto* destination = reinterpret_cast<uint8_t*>(g_client_pixels);
    uint32_t copied = 0;
    for (uint32_t page = 0; copied < byte_size && page < source.page_count;
         ++page) {
        const auto* source_page =
            reinterpret_cast<const uint8_t*>(source.pages[page]);
        const uint32_t chunk =
            byte_size - copied < kPageSize ? byte_size - copied : kPageSize;
        for (uint32_t i = 0; i < chunk; ++i) {
            destination[copied + i] = source_page[i];
        }
        copied += chunk;
    }
    if (copied < byte_size) {
        return false;
    }
    g_client_width = width;
    g_client_height = height;
    g_client_active = true;
    ++g_client_sequence;
    return true;
}

uint32_t alignUp(uint32_t value) {
    return (value + kPageSize - 1) & ~(kPageSize - 1);
}

int32_t displayRead(File&, char* buffer, uint32_t length) {
    if (g_mode_pending) {
        if (length < sizeof(DisplayModeInfo)) {
            return -22;
        }

        auto* out = reinterpret_cast<DisplayModeInfo*>(buffer);
        *out = g_mode;
        g_mode_pending = false;
        return static_cast<int32_t>(sizeof(DisplayModeInfo));
    }

    if (length < sizeof(DisplayEvent)) {
        return -22;
    }

    DisplayEvent event;
    if (!popEvent(event)) {
        return -11; // EAGAIN
    }

    auto* out = reinterpret_cast<DisplayEvent*>(buffer);
    *out = event;
    return static_cast<int32_t>(sizeof(DisplayEvent));
}

int32_t displayWrite(File&, const char* buffer, uint32_t length) {
    if (length < sizeof(DisplayCommand)) {
        return -22;
    }

    const auto* command = reinterpret_cast<const DisplayCommand*>(buffer);
    if (command->type == static_cast<uint32_t>(DisplayCommandType::PageFlip)) {
        File* file = kernelFdTable().get(command->buffer_fd);
        if (file != nullptr) {
            MemoryObject* object = memoryObjectFromFile(*file);
            if (object != nullptr) {
                copyToFrontbuffer(*object, command->x, command->y, command->width, command->height);
            }
        }
        g_page_flip_pending = true;
        return static_cast<int32_t>(sizeof(DisplayCommand));
    }

    if (command->type ==
        static_cast<uint32_t>(DisplayCommandType::WindowFrame)) {
        File* file = kernelFdTable().get(command->buffer_fd);
        MemoryObject* object =
            file != nullptr ? memoryObjectFromFile(*file) : nullptr;
        if (object == nullptr ||
            !storeClientFrame(*object, command->width, command->height)) {
            return -22;
        }
        return static_cast<int32_t>(sizeof(DisplayCommand));
    }

    if (command->type ==
        static_cast<uint32_t>(DisplayCommandType::WindowTitle)) {
        const uint32_t available = length - sizeof(DisplayCommand);
        uint32_t title_length = command->width;
        if (title_length > available) {
            title_length = available;
        }
        if (title_length >= sizeof(g_client_title)) {
            title_length = sizeof(g_client_title) - 1;
        }
        const char* text = buffer + sizeof(DisplayCommand);
        for (uint32_t i = 0; i < title_length; ++i) {
            const char c = text[i];
            g_client_title[i] = c >= ' ' && c <= '~' ? c : '?';
        }
        g_client_title[title_length] = '\0';
        ++g_client_sequence;
        return static_cast<int32_t>(length);
    }

    if (command->type ==
        static_cast<uint32_t>(DisplayCommandType::WindowChrome)) {
        g_client_raw_chrome = command->width != 0;
        ++g_client_sequence;
        return static_cast<int32_t>(sizeof(DisplayCommand));
    }

    if (command->type ==
        static_cast<uint32_t>(DisplayCommandType::WindowClose)) {
        g_client_active = false;
        g_client_raw_chrome = false;
        g_client_width = 0;
        g_client_height = 0;
        ++g_client_sequence;
        return static_cast<int32_t>(sizeof(DisplayCommand));
    }

    return -22;
}

uint32_t displayPoll(File&) {
    uint32_t events = kPollOut;
    if (g_mode_pending || g_event_count > 0) {
        events |= kPollIn;
    }
    return events;
}

const FileOps g_display_ops {
    .read = displayRead,
    .write = displayWrite,
    .poll = displayPoll,
};

} // namespace

void initializeDisplayDevice(const FramebufferInfo& info) {
    g_mode = {
        .width = info.width,
        .height = info.height,
        .pitch = info.pitch,
        .bpp = info.bpp,
        .framebuffer_size = alignUp(info.pitch * info.height),
    };

    g_framebuffer_object = {};
    g_framebuffer_object.size = g_mode.framebuffer_size;
    g_framebuffer_object.page_count = g_mode.framebuffer_size / kPageSize;
    if (g_framebuffer_object.page_count > MemoryObject::max_pages) {
        g_framebuffer_object.page_count = MemoryObject::max_pages;
        g_framebuffer_object.size = MemoryObject::max_pages * kPageSize;
    }
    g_framebuffer_object.refs = 1;

    // Keep the full 64-bit address: a GOP framebuffer can sit
    // above 4 GiB on machines with more RAM than that.
    const uintptr_t framebuffer_address = static_cast<uintptr_t>(info.address);
    setFramebufferIdentityMapping(framebuffer_address, g_mode.framebuffer_size);
    g_frontbuffer_address = framebuffer_address;
    for (uint32_t i = 0; i < g_framebuffer_object.page_count; ++i) {
        g_framebuffer_object.pages[i] = framebuffer_address + i * kPageSize;
    }

    g_display_file = {};
    g_display_file.ops = &g_display_ops;
    g_display_file.private_data = &g_framebuffer_object;
    g_mode_pending = true;
    g_event_read = 0;
    g_event_write = 0;
    g_event_count = 0;
    g_sequence = 0;
    g_page_flip_pending = false;
    g_initialized = true;
}

File* displayDeviceFile() {
    return g_initialized ? &g_display_file : nullptr;
}

void displayDeviceOnVBlank() {
    if (!g_initialized) {
        return;
    }

    ++g_sequence;
    pushEvent({
        .type = static_cast<uint32_t>(DisplayEventType::VBlank),
        .sequence = g_sequence,
    });

    if (g_page_flip_pending) {
        g_page_flip_pending = false;
        pushEvent({
            .type = static_cast<uint32_t>(DisplayEventType::PageFlipComplete),
            .sequence = g_sequence,
        });
    }
}

bool displayClientFrame(DisplayClientFrame& frame) {
    if (!g_client_active || g_client_pixels == nullptr ||
        g_client_sequence == 0) {
        return false;
    }
    frame.pixels = g_client_pixels;
    frame.width = g_client_width;
    frame.height = g_client_height;
    frame.sequence = g_client_sequence;
    return true;
}

uint32_t displayClientFrameSequence() {
    return g_client_sequence;
}

bool displayClientActive() {
    return g_client_active;
}

const char* displayClientTitle() {
    return g_client_title;
}

bool displayClientRawChrome() {
    return g_client_raw_chrome;
}

} // namespace sagami::kernel
