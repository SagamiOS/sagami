#include "sagami/kernel/BootModule.hpp"
#include "sagami/kernel/Serial.hpp"
namespace sagami::kernel {
namespace {
uintptr_t g_wad_start = 0;
uint32_t g_wad_size = 0;
bool contains(const char* text, uint32_t length, const char* needle) {
    uint32_t needle_length = 0;
    while (needle[needle_length] != '\0') ++needle_length;
    if (needle_length > length) return false;
    for (uint32_t i = 0; i + needle_length <= length; ++i) {
        bool match = true;
        for (uint32_t j = 0; j < needle_length; ++j) {
            if (text[i + j] != needle[j]) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}
} // namespace
void initializeBootModules(const Multiboot2Info* info) {
    g_wad_start = 0;
    g_wad_size = 0;
    if (info == nullptr) return;
    const uintptr_t start = reinterpret_cast<uintptr_t>(info) + sizeof(Multiboot2Info);
    const uintptr_t end = reinterpret_cast<uintptr_t>(info) + info->total_size;
    for (uintptr_t scan = start; scan + sizeof(Multiboot2Tag) <= end;) {
        const auto* tag = reinterpret_cast<const Multiboot2Tag*>(scan);
        if (tag->type == kMultiboot2TagTypeEnd || tag->size < sizeof(Multiboot2Tag)) break;
        if (tag->type == kMultiboot2TagTypeModule &&
            tag->size >= sizeof(Multiboot2ModuleTag)) {
            const auto* module = reinterpret_cast<const Multiboot2ModuleTag*>(tag);
            const char* cmdline = reinterpret_cast<const char*>(scan + sizeof(Multiboot2ModuleTag));
            const uint32_t cmdline_length = tag->size - sizeof(Multiboot2ModuleTag);
            const bool is_wad = contains(cmdline, cmdline_length, "doom.wad");
            serialWrite("boot module: start=");
            serialWriteHex(module->mod_start);
            serialWrite(" size=");
            serialWriteHex(module->mod_end - module->mod_start);
            serialWrite(is_wad ? " (doom.wad)\n" : "\n");
            if (module->mod_end > module->mod_start &&
                (is_wad || g_wad_start == 0)) {
                g_wad_start = module->mod_start;
                g_wad_size = module->mod_end - module->mod_start;
                if (is_wad) break;
            }
        }
        scan += (tag->size + 7u) & ~static_cast<uintptr_t>(7);
    }
}
bool bootModuleWad(uintptr_t& start, uint32_t& size) {
    start = g_wad_start;
    size = g_wad_size;
    return g_wad_start != 0 && g_wad_size != 0;
}
} // namespace sagami::kernel
