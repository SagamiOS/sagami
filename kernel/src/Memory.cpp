#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"

extern "C" {

void* memcpy(void* dest, const void* src, size_t n) {
    void* d = dest;
    size_t n8 = n / 8;
    size_t n1 = n % 8;
    asm volatile(
        "cld; rep movsq; mov %3, %%rcx; rep movsb"
        : "+D"(dest), "+S"(src), "+c"(n8)
        : "r"(n1)
        : "memory"
    );
    return d;
}

void* __memcpy_chk(void* dest, const void* src, size_t len, size_t destlen) {
    (void)destlen;
    return memcpy(dest, src, len);
}

void* memset(void* s, int c, size_t n) {
    void* p = s;
    asm volatile(
        "cld; rep stosb"
        : "+D"(s), "+c"(n)
        : "a"(static_cast<uint8_t>(c))
        : "memory"
    );
    return p;
}

void* __memset_chk(void* dest, int val, size_t len, size_t destlen) {
    (void)destlen;
    return memset(dest, val, len);
}

void memset32(uint32_t* dest, uint32_t value, size_t count) {
    asm volatile(
        "cld; rep stosl"
        : "+D"(dest), "+c"(count)
        : "a"(value)
        : "memory"
    );
}

}

namespace sagami::kernel {

namespace {

struct MemoryBlock {
    size_t size;
    bool free;
    MemoryBlock* next;
    MemoryBlock* prev;
};

MemoryBlock* g_heap_start = nullptr;

size_t align8(size_t val) {
    return (val + 7u) & ~7u;
}

MemoryBlock* growHeap(size_t required_size) {
    if (required_size > static_cast<size_t>(-1) - sizeof(MemoryBlock) - kPageSize) {
        return nullptr;
    }
    const size_t total_required = required_size + sizeof(MemoryBlock);
    const size_t pages_needed = (total_required + kPageSize - 1) / kPageSize;
    if (pages_needed > 0xFFFFFFFFu) {
        return nullptr;
    }

    // One contiguous run: the block header describes the whole span, so
    // separately allocated pages must never be treated as one block.
    const uintptr_t first_page = allocateFrames(static_cast<uint32_t>(pages_needed));
    if (first_page == 0) {
        return nullptr;
    }

    auto* block = reinterpret_cast<MemoryBlock*>(first_page);
    block->size = pages_needed * kPageSize - sizeof(MemoryBlock);
    block->free = true;
    block->next = nullptr;
    block->prev = nullptr;
    return block;
}

bool physicallyAdjacent(const MemoryBlock* block, const MemoryBlock* next) {
    return reinterpret_cast<const uint8_t*>(block) + sizeof(MemoryBlock) + block->size ==
           reinterpret_cast<const uint8_t*>(next);
}

} // namespace

void* kmalloc(size_t size) {
    if (size == 0) {
        return nullptr;
    }

    const size_t aligned_size = align8(size);

    if (g_heap_start == nullptr) {
        g_heap_start = growHeap(aligned_size);
        if (g_heap_start == nullptr) {
            return nullptr;
        }
    }

    MemoryBlock* current = g_heap_start;
    MemoryBlock* last = nullptr;
    while (current != nullptr) {
        if (current->free && current->size >= aligned_size) {
            const size_t min_split_size = sizeof(MemoryBlock) + 8;
            if (current->size >= aligned_size + min_split_size) {
                auto* new_block = reinterpret_cast<MemoryBlock*>(
                    reinterpret_cast<uint8_t*>(current) + sizeof(MemoryBlock) + aligned_size
                );
                new_block->size = current->size - aligned_size - sizeof(MemoryBlock);
                new_block->free = true;
                new_block->next = current->next;
                new_block->prev = current;

                if (current->next != nullptr) {
                    current->next->prev = new_block;
                }
                current->next = new_block;
                current->size = aligned_size;
            }

            current->free = false;
            return reinterpret_cast<void*>(reinterpret_cast<uint8_t*>(current) + sizeof(MemoryBlock));
        }
        last = current;
        current = current->next;
    }

    MemoryBlock* new_block = growHeap(aligned_size);
    if (new_block == nullptr) {
        return nullptr;
    }

    if (last != nullptr) {
        last->next = new_block;
        new_block->prev = last;
    }

    if (new_block->size >= aligned_size + sizeof(MemoryBlock) + 8) {
        auto* split = reinterpret_cast<MemoryBlock*>(
            reinterpret_cast<uint8_t*>(new_block) + sizeof(MemoryBlock) + aligned_size
        );
        split->size = new_block->size - aligned_size - sizeof(MemoryBlock);
        split->free = true;
        split->next = nullptr;
        split->prev = new_block;

        new_block->next = split;
        new_block->size = aligned_size;
    }

    new_block->free = false;
    return reinterpret_cast<void*>(reinterpret_cast<uint8_t*>(new_block) + sizeof(MemoryBlock));
}

void kfree(void* ptr) {
    if (ptr == nullptr) {
        return;
    }

    auto* block = reinterpret_cast<MemoryBlock*>(
        reinterpret_cast<uint8_t*>(ptr) - sizeof(MemoryBlock)
    );
    block->free = true;

    if (block->next != nullptr && block->next->free && physicallyAdjacent(block, block->next)) {
        block->size += sizeof(MemoryBlock) + block->next->size;
        block->next = block->next->next;
        if (block->next != nullptr) {
            block->next->prev = block;
        }
    }

    if (block->prev != nullptr && block->prev->free && physicallyAdjacent(block->prev, block)) {
        block->prev->size += sizeof(MemoryBlock) + block->size;
        block->prev->next = block->next;
        if (block->next != nullptr) {
            block->next->prev = block->prev;
        }
    }
}

} // namespace sagami::kernel
