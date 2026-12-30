#include "sagami/kernel/UserModeTest.hpp"

#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Syscall.hpp"
#include "sagami/kernel/UserMode.hpp"

#include <stdint.h>

extern "C" uint8_t userTestStart[];
extern "C" uint8_t userTestEnd[];

namespace sagami::kernel {

namespace {

constexpr uintptr_t kUserProgramAddress = kUserBase;
constexpr uintptr_t kUserStackPage = kUserStackTop - kPageSize;

void copyBytes(uint8_t* destination, const uint8_t* source, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        destination[i] = source[i];
    }
}

void clearPage(uint8_t* page) {
    for (uint32_t i = 0; i < kPageSize; ++i) {
        page[i] = 0;
    }
}

} // namespace

[[noreturn]] void runUserModeSmokeTest() {
    serialWrite("usermode: init paging\n");
    initializePaging();

    const uintptr_t code_page = allocatePage();
    const uintptr_t stack_page = allocatePage();
    serialWrite("usermode: pages allocated\n");

    clearPage(reinterpret_cast<uint8_t*>(code_page));
    clearPage(reinterpret_cast<uint8_t*>(stack_page));

    const uint32_t program_size = static_cast<uint32_t>(userTestEnd - userTestStart);
    copyBytes(reinterpret_cast<uint8_t*>(code_page), userTestStart, program_size);

    mapUserPage(kUserProgramAddress, code_page, 0); // read + execute
    mapUserPage(kUserStackPage, stack_page, PageWritable | PageNoExecute);
    serialWrite("usermode: mapped\n");

    UserModeContext context {
        .entry = kUserProgramAddress,
        .stack = kUserStackTop - 16,
    };

    serialWrite("usermode: enter ring3\n");
    switchToUserGs();
    enterUserMode(context);

    for (;;) {
        asm volatile("hlt");
    }
}

} // namespace sagami::kernel
