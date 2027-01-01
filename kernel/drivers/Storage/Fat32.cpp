#include "sagami/kernel/Fat32.hpp"
#include "sagami/kernel/Ata.hpp"
#include "sagami/kernel/Memory.hpp"

namespace sagami::kernel {

namespace {

struct Fat32Bpb {
    uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t num_fats;
    uint32_t total_sectors;
    uint32_t sectors_per_fat;
    uint32_t root_cluster;
} g_bpb;

struct FatDirEntry {
    char name[11];
    uint8_t attr;
    uint8_t lcase;
    uint8_t crt_time_tenth;
    uint16_t wrt_time_created;
    uint16_t wrt_date_created;
    uint16_t lst_acc_date;
    uint16_t fst_clus_hi;
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t fst_clus_lo;
    uint32_t file_size;
} __attribute__((packed));

// One-sector read cache. Streaming a megabyte file through
// 4 KiB reads re-walks the cluster chain and the directory on
// every call; without a cache each FAT step is an ATA sector
// read and loading a theme takes minutes in QEMU. FAT entries
// and directory entries are sequential, so one cached sector
// turns nearly all of those into hits.
uint32_t g_cached_sector = 0xFFFFFFFFu;
uint8_t g_cached_data[512];
bool cachedReadSector(uint32_t sector, uint8_t* buffer) {
    if (sector == g_cached_sector) {
        memcpy(buffer, g_cached_data, 512);
        return true;
    }
    if (!ataReadSector(sector, buffer)) return false;
    memcpy(g_cached_data, buffer, 512);
    g_cached_sector = sector;
    return true;
}

uint32_t clusterToSector(uint32_t cluster) {
    const uint32_t data_start = g_bpb.reserved_sectors + (g_bpb.num_fats * g_bpb.sectors_per_fat);
    return data_start + (cluster - 2) * g_bpb.sectors_per_cluster;
}

uint32_t readFatEntry(uint32_t cluster) {
    const uint32_t fat_offset = cluster * 4;
    const uint32_t sector = g_bpb.reserved_sectors + (fat_offset / g_bpb.bytes_per_sector);
    const uint32_t offset = fat_offset % g_bpb.bytes_per_sector;

    uint8_t buffer[512];
    if (!cachedReadSector(sector, buffer)) {
        return 0x0FFFFFFF;
    }
    return *reinterpret_cast<uint32_t*>(&buffer[offset]) & 0x0FFFFFFF;
}

bool localStringEquals(const char* lhs, const char* rhs) {
    if (lhs == nullptr || rhs == nullptr) return false;
    for (uint32_t i = 0;; ++i) {
        if (lhs[i] != rhs[i]) return false;
        if (lhs[i] == '\0') return true;
    }
}

void cleanFatName(const char fat_name[11], char* out, bool is_dir) {
    uint32_t len = 0;
    for (int i = 0; i < 8; ++i) {
        if (fat_name[i] != ' ') {
            out[len++] = static_cast<char>(fat_name[i] >= 'A' && fat_name[i] <= 'Z' ? fat_name[i] + ('a' - 'A') : fat_name[i]);
        }
    }
    if (!is_dir && fat_name[8] != ' ') {
        out[len++] = '.';
        for (int i = 8; i < 11; ++i) {
            if (fat_name[i] != ' ') {
                out[len++] = static_cast<char>(fat_name[i] >= 'A' && fat_name[i] <= 'Z' ? fat_name[i] + ('a' - 'A') : fat_name[i]);
            }
        }
    }
    out[len] = '\0';
}

bool matchName(const char fat_name[11], const char* target, bool is_dir) {
    char clean[13];
    cleanFatName(fat_name, clean, is_dir);
    return localStringEquals(clean, target);
}

char lowerAscii(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}

bool equalsIgnoreCase(const char* lhs, const char* rhs) {
    for (uint32_t i = 0;; ++i) {
        if (lowerAscii(lhs[i]) != lowerAscii(rhs[i])) return false;
        if (lhs[i] == '\0') return true;
    }
}

// Long-file-name (VFAT) entries precede the 8.3 entry they name.
// Without them a file copied as aero.msstyles is only reachable
// under its truncated 8.3 alias (aero.mss), which breaks paths
// written in .theme files and by users. Accumulate the UTF-16
// name (ASCII range; other code points become '?') and match it
// case-insensitively, as Windows does.
struct LfnAccumulator {
    char name[128] {};
    bool active = false;

    void reset() {
        name[0] = '\0';
        active = false;
    }
    void add(const uint8_t* entry) {
        const uint8_t seq = entry[0] & 0x1F;
        if (seq == 0 || seq > 20) {
            reset();
            return;
        }
        if (entry[0] & 0x40) reset(); // last (first on disk) chunk
        active = true;
        const uint32_t base = (seq - 1) * 13;
        const uint8_t offsets[13] = {1, 3, 5, 7, 9, 14, 16,
                                     18, 20, 22, 24, 28, 30};
        for (uint32_t i = 0; i < 13; ++i) {
            const uint32_t pos = base + i;
            if (pos + 1 >= sizeof(name)) break;
            const uint16_t ch = static_cast<uint16_t>(
                entry[offsets[i]] | (entry[offsets[i] + 1] << 8));
            if (ch == 0x0000) {
                name[pos] = '\0';
            } else if (ch == 0xFFFF) {
                if (name[pos] == '\0' && pos > 0 &&
                    name[pos - 1] != '\0') {
                    // padding after the terminator: keep the NUL
                }
            } else {
                name[pos] = ch < 0x80 ? static_cast<char>(ch) : '?';
                name[pos + 1] = '\0';
            }
        }
    }
};

bool findPath(const char* path, uint32_t& out_cluster, bool& out_is_dir, uint32_t& out_size) {
    if (path == nullptr || path[0] != '/') {
        return false;
    }

    out_cluster = g_bpb.root_cluster;
    out_is_dir = true;
    out_size = 0;

    if (localStringEquals(path, "/") || localStringEquals(path, "")) {
        return true;
    }

    const char* p = path + 1;
    char segment[64];
    while (*p != '\0') {
        uint32_t seg_len = 0;
        while (*p != '\0' && *p != '/' && seg_len < sizeof(segment) - 1) {
            segment[seg_len++] = *p++;
        }
        segment[seg_len] = '\0';

        if (*p == '/') p++;

        bool found = false;
        uint32_t cluster = out_cluster;
        uint8_t buffer[512];
        LfnAccumulator lfn;

        while (cluster < 0x0FFFFFF8) {
            const uint32_t sector = clusterToSector(cluster);
            for (uint32_t s = 0; s < g_bpb.sectors_per_cluster; ++s) {
                if (!cachedReadSector(sector + s, buffer)) return false;
                auto* entries = reinterpret_cast<FatDirEntry*>(buffer);
                for (uint32_t i = 0; i < 512 / sizeof(FatDirEntry); ++i) {
                    const FatDirEntry& entry = entries[i];
                    if (entry.name[0] == 0x00) {
                        break;
                    }
                    if (entry.name[0] == static_cast<char>(0xE5)) {
                        lfn.reset();
                        continue;
                    }
                    if (entry.attr == 0x0F) {
                        lfn.add(reinterpret_cast<const uint8_t*>(&entry));
                        continue;
                    }
                    if (entry.attr & 0x08) {
                        lfn.reset();
                        continue;
                    }

                    const bool entry_is_dir = (entry.attr & 0x10) != 0;
                    const bool name_matches =
                        matchName(entry.name, segment, entry_is_dir) ||
                        (lfn.active &&
                         equalsIgnoreCase(lfn.name, segment));
                    lfn.reset();
                    if (name_matches) {
                        out_cluster = (static_cast<uint32_t>(entry.fst_clus_hi) << 16) | entry.fst_clus_lo;
                        out_is_dir = entry_is_dir;
                        out_size = entry.file_size;
                        found = true;
                        break;
                    }
                }
                if (found) break;
            }
            if (found) break;
            cluster = readFatEntry(cluster);
        }

        if (!found) {
            return false;
        }
    }

    return true;
}

} // namespace

void initializeFat32() {
    initializeAta();

    uint8_t bpb_sector[512];
    if (!cachedReadSector(0, bpb_sector)) {
        return;
    }

    g_bpb.bytes_per_sector = *reinterpret_cast<uint16_t*>(&bpb_sector[11]);
    g_bpb.sectors_per_cluster = bpb_sector[13];
    g_bpb.reserved_sectors = *reinterpret_cast<uint16_t*>(&bpb_sector[14]);
    g_bpb.num_fats = bpb_sector[16];
    g_bpb.total_sectors = *reinterpret_cast<uint32_t*>(&bpb_sector[32]);
    g_bpb.sectors_per_fat = *reinterpret_cast<uint32_t*>(&bpb_sector[36]);
    g_bpb.root_cluster = *reinterpret_cast<uint32_t*>(&bpb_sector[44]);
}

bool fat32Stat(const char* path, bool& out_exists, bool& out_is_dir, uint32_t& out_size) {
    uint32_t cluster = 0;
    out_exists = findPath(path, cluster, out_is_dir, out_size);
    return out_exists;
}

bool fat32ReadDir(const char* path, uint32_t index, char* out_name, bool& out_is_dir, uint32_t& out_size) {
    uint32_t cluster = 0;
    bool is_dir = false;
    uint32_t size = 0;

    if (!findPath(path, cluster, is_dir, size) || !is_dir) {
        return false;
    }

    uint32_t current_index = 0;
    uint8_t buffer[512];
    LfnAccumulator lfn;

    while (cluster < 0x0FFFFFF8) {
        const uint32_t sector = clusterToSector(cluster);
        for (uint32_t s = 0; s < g_bpb.sectors_per_cluster; ++s) {
            if (!cachedReadSector(sector + s, buffer)) return false;
            auto* entries = reinterpret_cast<FatDirEntry*>(buffer);
            for (uint32_t i = 0; i < 512 / sizeof(FatDirEntry); ++i) {
                const FatDirEntry& entry = entries[i];
                if (entry.name[0] == 0x00) {
                    return false;
                }
                if (entry.name[0] == static_cast<char>(0xE5)) {
                    lfn.reset();
                    continue;
                }
                if (entry.attr == 0x0F) {
                    lfn.add(reinterpret_cast<const uint8_t*>(&entry));
                    continue;
                }
                if (entry.attr & 0x08) {
                    lfn.reset();
                    continue;
                }

                // Skip "." and ".."
                char clean[13];
                cleanFatName(entry.name, clean, (entry.attr & 0x10) != 0);
                if (localStringEquals(clean, ".") || localStringEquals(clean, "..")) {
                    lfn.reset();
                    continue;
                }

                if (current_index == index) {
                    out_is_dir = (entry.attr & 0x10) != 0;
                    out_size = entry.file_size;
                    if (lfn.active && lfn.name[0] != '\0') {
                        // Callers pass a 32-byte name buffer.
                        uint32_t n = 0;
                        while (n + 1 < 32 && lfn.name[n] != '\0') {
                            out_name[n] = lfn.name[n];
                            ++n;
                        }
                        out_name[n] = '\0';
                    } else {
                        cleanFatName(entry.name, out_name, out_is_dir);
                    }
                    return true;
                }
                lfn.reset();
                current_index++;
            }
        }
        cluster = readFatEntry(cluster);
    }

    return false;
}

bool fat32ReadFileAt(const char* path, uint32_t offset, char* buffer,
                     uint32_t max_size, uint32_t& out_size) {
    uint32_t cluster = 0;
    bool is_dir = false;
    uint32_t file_size = 0;
    out_size = 0;

    if (!findPath(path, cluster, is_dir, file_size) || is_dir) {
        return false;
    }
    if (offset >= file_size) {
        return true; // EOF: zero bytes, not an error
    }
    uint32_t want = file_size - offset;
    if (want > max_size) want = max_size;

    const uint32_t cluster_bytes =
        static_cast<uint32_t>(g_bpb.sectors_per_cluster) * 512;
    if (cluster_bytes == 0) return false;
    // Walk the chain to the cluster holding `offset` instead of
    // reading (and discarding) everything before it.
    uint32_t skip_clusters = offset / cluster_bytes;
    while (skip_clusters > 0 && cluster < 0x0FFFFFF8) {
        cluster = readFatEntry(cluster);
        --skip_clusters;
    }
    uint32_t within = offset % cluster_bytes;
    uint32_t bytes_read = 0;
    uint8_t sector_buffer[512];

    while (cluster < 0x0FFFFFF8 && bytes_read < want) {
        const uint32_t sector = clusterToSector(cluster);
        for (uint32_t s = 0; s < g_bpb.sectors_per_cluster &&
                            bytes_read < want;
             ++s) {
            if (within >= 512) {
                within -= 512;
                continue;
            }
            if (!cachedReadSector(sector + s, sector_buffer)) {
                return false;
            }
            uint32_t chunk = 512 - within;
            if (chunk > want - bytes_read) chunk = want - bytes_read;
            memcpy(buffer + bytes_read, sector_buffer + within, chunk);
            bytes_read += chunk;
            within = 0;
        }
        cluster = readFatEntry(cluster);
    }

    out_size = bytes_read;
    return true;
}

bool fat32ReadFile(const char* path, char* buffer, uint32_t max_size, uint32_t& out_size) {
    return fat32ReadFileAt(path, 0, buffer, max_size, out_size);
}

} // namespace sagami::kernel
