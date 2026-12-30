#include "sagami/kernel/MemoryObject.hpp"

#include "sagami/kernel/Paging.hpp"

namespace sagami::kernel {

namespace {

constexpr uint32_t kMaxMemoryObjects = 16;
MemoryObject g_objects[kMaxMemoryObjects];
File g_files[kMaxMemoryObjects];
bool g_used[kMaxMemoryObjects] {};

void clearMemoryObject(MemoryObject& object) {
    for (uint32_t i = 0; i < object.page_count; ++i) {
        if (object.pages[i] != 0) {
            freePage(object.pages[i]);
        }
    }
    object = {};
}

int32_t memoryObjectClose(File& file) {
    auto* object = static_cast<MemoryObject*>(file.private_data);
    if (object != nullptr && object->refs > 1) {
        --object->refs;
        return 0;
    }

    for (uint32_t i = 0; i < kMaxMemoryObjects; ++i) {
        if (&g_objects[i] == object) {
            clearMemoryObject(g_objects[i]);
            g_used[i] = false;
            g_files[i] = {};
            return 0;
        }
    }
    return 0;
}

int32_t memoryObjectTruncate(File& file, uint32_t size) {
    auto* object = static_cast<MemoryObject*>(file.private_data);
    if (object == nullptr) {
        return -9;
    }
    return resizeMemoryObject(*object, size);
}

const FileOps g_memory_object_ops {
    .truncate = memoryObjectTruncate,
    .close = memoryObjectClose,
};

uint32_t alignUp(uint32_t value) {
    return (value + kPageSize - 1) & ~(kPageSize - 1);
}

void clearPage(uintptr_t page) {
    auto* bytes = reinterpret_cast<uint8_t*>(page);
    for (uint32_t i = 0; i < kPageSize; ++i) {
        bytes[i] = 0;
    }
}

} // namespace

File* createMemoryObjectFile(uint32_t size) {
    if (size == 0) {
        size = kPageSize;
    }

    const uint32_t aligned_size = alignUp(size);
    const uint32_t page_count = aligned_size / kPageSize;
    if (page_count > MemoryObject::max_pages) {
        return nullptr;
    }

    for (uint32_t i = 0; i < kMaxMemoryObjects; ++i) {
        if (g_used[i]) {
            continue;
        }

        g_used[i] = true;
        g_objects[i] = {};
        g_objects[i].refs = 1;
        if (resizeMemoryObject(g_objects[i], aligned_size) < 0) {
            clearMemoryObject(g_objects[i]);
            g_used[i] = false;
            return nullptr;
        }

        g_files[i] = {};
        g_files[i].ops = &g_memory_object_ops;
        g_files[i].private_data = &g_objects[i];
        g_files[i].close_on_close = true;
        return &g_files[i];
    }

    return nullptr;
}

MemoryObject* memoryObjectFromFile(File& file) {
    return static_cast<MemoryObject*>(file.private_data);
}

bool retainMemoryObjectFile(File& file) {
    auto* object = static_cast<MemoryObject*>(file.private_data);
    if (object == nullptr) {
        return false;
    }
    ++object->refs;
    return true;
}

bool mapMemoryObject(MemoryObject& object, uint32_t user_address) {
    for (uint32_t i = 0; i < object.page_count; ++i) {
        if (!mapUserPage(user_address + i * kPageSize, object.pages[i], PageWritable | PageNoExecute)) {
            return false;
        }
    }
    return true;
}

int32_t resizeMemoryObject(MemoryObject& object, uint32_t size) {
    if (size == 0) {
        size = kPageSize;
    }

    const uint32_t aligned_size = alignUp(size);
    const uint32_t new_page_count = aligned_size / kPageSize;
    if (new_page_count > MemoryObject::max_pages) {
        return -22;
    }

    if (new_page_count < object.page_count) {
        for (uint32_t page = new_page_count; page < object.page_count; ++page) {
            freePage(object.pages[page]);
            object.pages[page] = 0;
        }
    } else {
        for (uint32_t page = object.page_count; page < new_page_count; ++page) {
            object.pages[page] = allocatePage();
            if (object.pages[page] == 0) {
                return -12;
            }
            clearPage(object.pages[page]);
        }
    }

    object.size = aligned_size;
    object.page_count = new_page_count;
    return 0;
}

} // namespace sagami::kernel
