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

uint32_t clusterToSector(uint32_t cluster) {
    const uint32_t data_start = g_bpb.reserved_sectors + (g_bpb.num_fats * g_bpb.sectors_per_fat);
    return data_start + (cluster - 2) * g_bpb.sectors_per_cluster;
}

uint32_t readFatEntry(uint32_t cluster) {
    const uint32_t fat_offset = cluster * 4;
    const uint32_t sector = g_bpb.reserved_sectors + (fat_offset / g_bpb.bytes_per_sector);
    const uint32_t offset = fat_offset % g_bpb.bytes_per_sector;

    uint8_t buffer[512];
    if (!ataReadSector(sector, buffer)) {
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

        while (cluster < 0x0FFFFFF8) {
            const uint32_t sector = clusterToSector(cluster);
            for (uint32_t s = 0; s < g_bpb.sectors_per_cluster; ++s) {
                if (!ataReadSector(sector + s, buffer)) return false;
                auto* entries = reinterpret_cast<FatDirEntry*>(buffer);
                for (uint32_t i = 0; i < 512 / sizeof(FatDirEntry); ++i) {
                    const FatDirEntry& entry = entries[i];
                    if (entry.name[0] == 0x00) {
                        break;
                    }
                    if (entry.name[0] == static_cast<char>(0xE5)) {
                        continue;
                    }
                    if (entry.attr & 0x08) {
                        continue;
                    }

                    const bool entry_is_dir = (entry.attr & 0x10) != 0;
                    if (matchName(entry.name, segment, entry_is_dir)) {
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
    if (!ataReadSector(0, bpb_sector)) {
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

    while (cluster < 0x0FFFFFF8) {
        const uint32_t sector = clusterToSector(cluster);
        for (uint32_t s = 0; s < g_bpb.sectors_per_cluster; ++s) {
            if (!ataReadSector(sector + s, buffer)) return false;
            auto* entries = reinterpret_cast<FatDirEntry*>(buffer);
            for (uint32_t i = 0; i < 512 / sizeof(FatDirEntry); ++i) {
                const FatDirEntry& entry = entries[i];
                if (entry.name[0] == 0x00) {
                    return false;
                }
                if (entry.name[0] == static_cast<char>(0xE5)) {
                    continue;
                }
                if (entry.attr & 0x08) {
                    continue;
                }

                // Skip "." and ".."
                char clean[13];
                cleanFatName(entry.name, clean, (entry.attr & 0x10) != 0);
                if (localStringEquals(clean, ".") || localStringEquals(clean, "..")) {
                    continue;
                }

                if (current_index == index) {
                    out_is_dir = (entry.attr & 0x10) != 0;
                    out_size = entry.file_size;
                    cleanFatName(entry.name, out_name, out_is_dir);
                    return true;
                }
                current_index++;
            }
        }
        cluster = readFatEntry(cluster);
    }

    return false;
}

bool fat32ReadFile(const char* path, char* buffer, uint32_t max_size, uint32_t& out_size) {
    uint32_t cluster = 0;
    bool is_dir = false;
    uint32_t file_size = 0;

    if (!findPath(path, cluster, is_dir, file_size) || is_dir) {
        return false;
    }

    out_size = file_size > max_size ? max_size : file_size;
    uint32_t bytes_read = 0;
    uint8_t sector_buffer[512];

    while (cluster < 0x0FFFFFF8 && bytes_read < out_size) {
        const uint32_t sector = clusterToSector(cluster);
        for (uint32_t s = 0; s < g_bpb.sectors_per_cluster && bytes_read < out_size; ++s) {
            if (!ataReadSector(sector + s, sector_buffer)) return false;
            const uint32_t chunk = (out_size - bytes_read) > 512 ? 512 : (out_size - bytes_read);
            memcpy(buffer + bytes_read, sector_buffer, chunk);
            bytes_read += chunk;
        }
        cluster = readFatEntry(cluster);
    }

    return true;
}

} // namespace sagami::kernel
