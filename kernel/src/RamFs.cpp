#include "sagami/kernel/RamFs.hpp"

namespace sagami::kernel {
namespace {

constexpr uint32_t kMaxNodes = 64;
constexpr uint32_t kMaxPath = 64;
constexpr uint32_t kMaxFileSize = 4096;
constexpr uint32_t kOpenCreate = 0100;
constexpr uint32_t kOpenTrunc = 01000;
constexpr uint32_t kOpenAppend = 02000;

struct Node {
    char path[kMaxPath] {};
    bool used = false;
    bool is_dir = false;
    uint8_t data[kMaxFileSize] {};
    uint32_t size = 0;
};

Node g_nodes[kMaxNodes];
bool g_initialized = false;

bool strEq(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) return false;
    for (uint32_t i = 0;; ++i) {
        if (a[i] != b[i]) return false;
        if (a[i] == '\0') return true;
    }
}
uint32_t strLen(const char* s) {
    uint32_t n = 0;
    while (s != nullptr && s[n] != '\0') ++n;
    return n;
}
bool copyPath(char* out, const char* in) {
    const uint32_t len = strLen(in);
    if (len == 0 || len >= kMaxPath) return false;
    for (uint32_t i = 0; i <= len; ++i) out[i] = in[i];
    // Strip a trailing slash except for the mount root itself.
    if (len > 4 && out[len - 1] == '/') out[len - 1] = '\0';
    return true;
}
void ensureInit() {
    if (g_initialized) return;
    g_initialized = true;
    g_nodes[0].used = true;
    g_nodes[0].is_dir = true;
    copyPath(g_nodes[0].path, "/tmp");
}
int32_t findNode(const char* path) {
    ensureInit();
    char normalized[kMaxPath] {};
    if (!copyPath(normalized, path)) return -1;
    for (uint32_t i = 0; i < kMaxNodes; ++i) {
        if (g_nodes[i].used && strEq(g_nodes[i].path, normalized)) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}
int32_t parentNode(const char* path) {
    char normalized[kMaxPath] {};
    if (!copyPath(normalized, path)) return -1;
    uint32_t len = strLen(normalized);
    while (len > 0 && normalized[len - 1] != '/') --len;
    if (len <= 1) return -1;
    normalized[len - 1] = '\0';
    if (normalized[0] == '\0') return -1;
    return findNode(normalized);
}
int32_t allocateNode(const char* path, bool is_dir) {
    ensureInit();
    if (findNode(path) >= 0) return -17; // EEXIST
    const int32_t parent = parentNode(path);
    if (parent < 0 || !g_nodes[parent].is_dir) return -2; // ENOENT
    for (uint32_t i = 0; i < kMaxNodes; ++i) {
        if (!g_nodes[i].used) {
            g_nodes[i] = {};
            g_nodes[i].used = true;
            g_nodes[i].is_dir = is_dir;
            if (!copyPath(g_nodes[i].path, path)) return -36; // ENAMETOOLONG
            return static_cast<int32_t>(i);
        }
    }
    return -28; // ENOSPC
}

struct OpenSlot {
    File file;
    int32_t node = -1;
    uint32_t offset = 0;
    uint32_t flags = 0;
    bool used = false;
};
constexpr uint32_t kMaxOpen = 16;
OpenSlot g_open[kMaxOpen];

int32_t ramRead(File& file, char* buffer, uint32_t length) {
    auto* slot = static_cast<OpenSlot*>(file.private_data);
    if (slot == nullptr || slot->node < 0) return -14;
    Node& node = g_nodes[slot->node];
    if (node.is_dir) return -21; // EISDIR
    uint32_t count = 0;
    while (count < length && slot->offset < node.size) {
        buffer[count++] = static_cast<char>(node.data[slot->offset++]);
    }
    return static_cast<int32_t>(count);
}
int32_t ramWrite(File& file, const char* buffer, uint32_t length) {
    auto* slot = static_cast<OpenSlot*>(file.private_data);
    if (slot == nullptr || slot->node < 0) return -14;
    Node& node = g_nodes[slot->node];
    if (node.is_dir) return -21;
    if ((slot->flags & kOpenAppend) != 0) slot->offset = node.size;
    uint32_t count = 0;
    while (count < length && slot->offset < kMaxFileSize) {
        node.data[slot->offset++] = static_cast<uint8_t>(buffer[count++]);
        if (slot->offset > node.size) node.size = slot->offset;
    }
    if (count == 0 && length > 0) return -28;
    return static_cast<int32_t>(count);
}
int32_t ramTruncate(File& file, uint32_t size) {
    auto* slot = static_cast<OpenSlot*>(file.private_data);
    if (slot == nullptr || slot->node < 0) return -14;
    Node& node = g_nodes[slot->node];
    if (node.is_dir) return -21;
    if (size > kMaxFileSize) return -22;
    for (uint32_t i = node.size; i < size; ++i) node.data[i] = 0;
    node.size = size;
    if (slot->offset > size) slot->offset = size;
    return 0;
}
int32_t ramClose(File& file) {
    auto* slot = static_cast<OpenSlot*>(file.private_data);
    if (slot != nullptr) slot->used = false;
    return 0;
}
uint32_t ramPoll(File& file) {
    auto* slot = static_cast<OpenSlot*>(file.private_data);
    if (slot == nullptr || slot->node < 0) return 0;
    uint32_t events = 2; // POLLOUT
    if (slot->offset < g_nodes[slot->node].size) events |= 1; // POLLIN
    return events;
}
int32_t ramSeek(File& file, int32_t offset, uint32_t whence) {
    auto* slot = static_cast<OpenSlot*>(file.private_data);
    if (slot == nullptr || slot->node < 0) return -14;
    int64_t base = 0;
    if (whence == 1) base = slot->offset;
    else if (whence == 2) base = g_nodes[slot->node].size;
    else if (whence != 0) return -22;
    const int64_t target = base + offset;
    if (target < 0 || target > static_cast<int64_t>(kMaxFileSize)) return -22;
    slot->offset = static_cast<uint32_t>(target);
    return static_cast<int32_t>(slot->offset);
}
const FileOps g_ram_ops {
    .read = ramRead,
    .write = ramWrite,
    .poll = ramPoll,
    .truncate = ramTruncate,
    .close = ramClose,
    .seek = ramSeek,
};

} // namespace

File* ramfsOpen(const char* path, uint32_t flags) {
    ensureInit();
    int32_t index = findNode(path);
    if (index < 0) {
        if ((flags & kOpenCreate) == 0) return nullptr;
        index = allocateNode(path, false);
        if (index < 0) return nullptr;
    }
    if (g_nodes[index].is_dir) return nullptr;
    if ((flags & kOpenTrunc) != 0) g_nodes[index].size = 0;
    for (auto& slot : g_open) {
        if (!slot.used) {
            slot = {};
            slot.used = true;
            slot.node = index;
            slot.flags = flags;
            slot.offset = (flags & kOpenAppend) != 0 ? g_nodes[index].size : 0;
            slot.file.ops = &g_ram_ops;
            slot.file.private_data = &slot;
            slot.file.close_on_close = true;
            return &slot.file;
        }
    }
    return nullptr;
}

bool ramfsStat(const char* path, VfsStat& out) {
    const int32_t index = findNode(path);
    if (index < 0) return false;
    out = {};
    out.type = g_nodes[index].is_dir ? VfsNodeType::Directory : VfsNodeType::File;
    out.size = g_nodes[index].size;
    out.mode = g_nodes[index].is_dir ? 0755 : 0644;
    return true;
}

bool ramfsReadDir(const char* path, uint32_t index, VfsDirEntry& out) {
    ensureInit();
    char dir[kMaxPath] {};
    if (!copyPath(dir, path)) return false;
    const int32_t dir_index = findNode(dir);
    if (dir_index < 0 || !g_nodes[dir_index].is_dir) return false;
    const uint32_t dir_len = strLen(dir);
    uint32_t seen = 0;
    for (uint32_t i = 0; i < kMaxNodes; ++i) {
        if (!g_nodes[i].used || static_cast<int32_t>(i) == dir_index) continue;
        const char* candidate = g_nodes[i].path;
        bool prefix = true;
        for (uint32_t j = 0; j < dir_len; ++j) {
            if (candidate[j] != dir[j]) { prefix = false; break; }
        }
        if (!prefix || candidate[dir_len] != '/') continue;
        const char* base = candidate + dir_len + 1;
        if (base[0] == '\0') continue;
        bool nested = false;
        for (uint32_t j = 0; base[j] != '\0'; ++j) {
            if (base[j] == '/') nested = true;
        }
        if (nested) continue;
        if (seen++ != index) continue;
        out = {};
        uint32_t j = 0;
        for (; j + 1 < sizeof(out.name) && base[j] != '\0'; ++j) out.name[j] = base[j];
        out.name[j] = '\0';
        out.type = g_nodes[i].is_dir ? VfsNodeType::Directory : VfsNodeType::File;
        out.size = g_nodes[i].size;
        return true;
    }
    return false;
}

int32_t ramfsMkdir(const char* path) {
    const int32_t index = allocateNode(path, true);
    return index < 0 ? index : 0;
}

int32_t ramfsUnlink(const char* path) {
    const int32_t index = findNode(path);
    if (index < 0) return -2;
    if (index == 0) return -13; // EACCES: mount root
    if (g_nodes[index].is_dir) {
        // Refuse to remove a non-empty directory.
        VfsDirEntry entry;
        if (ramfsReadDir(path, 0, entry)) return -39; // ENOTEMPTY
    }
    for (auto& slot : g_open) {
        if (slot.used && slot.node == index) return -16; // EBUSY
    }
    g_nodes[index] = {};
    return 0;
}

int32_t ramfsRename(const char* old_path, const char* new_path) {
    const int32_t index = findNode(old_path);
    if (index < 0) return -2;
    if (index == 0) return -13;
    if (findNode(new_path) >= 0) return -17;
    const int32_t parent = parentNode(new_path);
    if (parent < 0 || !g_nodes[parent].is_dir) return -2;
    char normalized[kMaxPath] {};
    if (!copyPath(normalized, new_path)) return -36;
    // Renaming a directory moves its children by prefix rewrite.
    char old_normalized[kMaxPath] {};
    copyPath(old_normalized, old_path);
    const uint32_t old_len = strLen(old_normalized);
    for (uint32_t i = 0; i < kMaxNodes; ++i) {
        if (!g_nodes[i].used) continue;
        char* candidate = g_nodes[i].path;
        bool prefix = true;
        for (uint32_t j = 0; j < old_len; ++j) {
            if (candidate[j] != old_normalized[j]) { prefix = false; break; }
        }
        if (!prefix) continue;
        if (candidate[old_len] != '\0' && candidate[old_len] != '/') continue;
        char rewritten[kMaxPath] {};
        uint32_t pos = 0;
        for (; normalized[pos] != '\0' && pos + 1 < kMaxPath; ++pos) rewritten[pos] = normalized[pos];
        for (uint32_t j = old_len; candidate[j] != '\0' && pos + 1 < kMaxPath; ++j) {
            rewritten[pos++] = candidate[j];
        }
        rewritten[pos] = '\0';
        for (uint32_t j = 0; j <= pos; ++j) candidate[j] = rewritten[j];
    }
    return 0;
}

uint32_t ramfsUsedBytes() {
    ensureInit();
    uint32_t total = 0;
    for (const auto& node : g_nodes) {
        if (node.used) total += node.size;
    }
    return total;
}

uint32_t ramfsNodeCount() {
    ensureInit();
    uint32_t total = 0;
    for (const auto& node : g_nodes) {
        if (node.used) ++total;
    }
    return total;
}

} // namespace sagami::kernel
