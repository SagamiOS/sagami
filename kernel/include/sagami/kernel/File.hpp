#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

struct File;

using FileWriteFn = int32_t (*)(File& file, const char* buffer, uint32_t length);
using FileReadFn = int32_t (*)(File& file, char* buffer, uint32_t length);
using FilePollFn = uint32_t (*)(File& file);
using FileTruncateFn = int32_t (*)(File& file, uint32_t size);
using FileCloseFn = int32_t (*)(File& file);
using FileSeekFn = int32_t (*)(File& file, int32_t offset, uint32_t whence);

struct FileOps {
    FileReadFn read = nullptr;
    FileWriteFn write = nullptr;
    FilePollFn poll = nullptr;
    FileTruncateFn truncate = nullptr;
    FileCloseFn close = nullptr;
    FileSeekFn seek = nullptr;
};

struct File {
    const FileOps* ops = nullptr;
    void* private_data = nullptr;
    uint32_t flags = 0;
    bool close_on_close = false;
    // Descriptors sharing one open file (dup) bump this; the ops close
    // runs only when the last descriptor goes away.
    uint32_t ref_count = 1;
};

class FileDescriptorTable {
public:
    static constexpr uint32_t max_files = 32;

    void initializeStandardFiles();
    int32_t install(File* file);
    // Installs at a specific descriptor (dup2/dup3), closing whatever
    // was there. Returns fd, or -EBADF when out of range.
    int32_t installAt(uint32_t fd, File* file);
    File* get(uint32_t fd);
    int32_t close(uint32_t fd);
    File* duplicate(uint32_t fd);

private:
    File* files_[max_files] {};
};

FileDescriptorTable& kernelFdTable();
bool createPipe(File*& read_end, File*& write_end);

void pushStdin(char c);

} // namespace sagami::kernel
