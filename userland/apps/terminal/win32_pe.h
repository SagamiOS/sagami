#pragma once
// Win32 runtime: PE32+ loader. Maps the image into a memfd arena,
// applies base relocations, resolves imports against the Win32
// compatibility layer, runs TLS callbacks, then calls the entry
// point as WinMain(hInstance, NULL, cmdline, SW_SHOW).
//
// Honest limits (also in docs/win32-compatibility.md):
//  - 64-bit PE only; 32-bit and .NET images are rejected clearly.
//  - No SEH (.pdata is ignored); a faulting program faults.
//  - CRT startup that needs deep runtime state (__getmainargs,
//    _set_app_type, static initialisers through .CRT$XCU via the
//    CRT's own entry) is not emulated. Programs linked with
//    /nodefaultlib, or whose entry is WinMain itself, run.
//  - Unimplemented imports get a logging stub that returns 0; the
//    names are printed so the gap is visible, not hidden.

#define W32_IMAGE_ADDRESS 0x45000000ul
#define W32_IMAGE_MAX (32u * 1024u * 1024u)
#define W32_MAX_STUBS 1024 // a shell binary misses hundreds of APIs

static int w32_stub_count;
static char w32_stub_names[W32_MAX_STUBS][64];
static int w32_stub_reported;

// One stub per missing import so the log can name it. Each stub is
// 16 bytes: mov edi, index; jmp w32_stub_handler. The handler is
// ms_abi-shaped at entry (rcx..r9 hold the caller's arguments) and
// returns 0 in rax.
static unsigned char w32_stub_code[W32_MAX_STUBS * 16]
    __attribute__((aligned(4096)));

__attribute__((used)) w32_i64 w32_stub_handler(int index) {
    if (index >= 0 && index < w32_stub_count && w32_stub_reported < 40) {
        ++w32_stub_reported;
        print("win32: unimplemented import called: ");
        print(w32_stub_names[index]);
        print(" (returning 0)\n");
    }
    w32_last_error = 120; // ERROR_CALL_NOT_IMPLEMENTED
    return 0;
}
__asm__(
    ".globl w32_stub_trampoline\n"
    "w32_stub_trampoline:\n"
    // edi = stub index (set by the stub). Preserve the MS argument
    // registers across the SysV call by moving index to edi (SysV
    // first arg) and keeping rcx..r9 untouched; the handler only
    // reads edi.
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "and $-16, %rsp\n"
    "call w32_stub_handler\n"
    "lea -16(%rbp), %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n");
extern void w32_stub_trampoline(void);

static void* w32_make_stub(const char* dll, const char* name) {
    // Reuse an existing stub for the same name.
    for (int i = 0; i < w32_stub_count; ++i) {
        if (w32_streq_ci(w32_stub_names[i], name))
            return w32_stub_code + i * 16;
    }
    if (w32_stub_count >= W32_MAX_STUBS) return w32_stub_code;
    int index = w32_stub_count++;
    // Record "dll!name".
    int pos = 0;
    const char* parts[3] = {dll, "!", name};
    for (int part = 0; part < 3; ++part) {
        for (int i = 0; parts[part][i] && pos < 62; ++i)
            w32_stub_names[index][pos++] = parts[part][i];
    }
    w32_stub_names[index][pos] = '\0';
    unsigned char* code = w32_stub_code + index * 16;
    code[0] = 0xBF; // mov edi, imm32
    code[1] = (unsigned char)(index & 0xFF);
    code[2] = (unsigned char)((index >> 8) & 0xFF);
    code[3] = 0;
    code[4] = 0;
    code[5] = 0xE9; // jmp rel32
    long rel = (long)((unsigned char*)w32_stub_trampoline - (code + 10));
    code[6] = (unsigned char)(rel & 0xFF);
    code[7] = (unsigned char)((rel >> 8) & 0xFF);
    code[8] = (unsigned char)((rel >> 16) & 0xFF);
    code[9] = (unsigned char)((rel >> 24) & 0xFF);
    for (int i = 10; i < 16; ++i) code[i] = 0xCC;
    return code;
}

static w32_u16 w32_pe_u16(const unsigned char* p) {
    return (w32_u16)(p[0] | (p[1] << 8));
}
static w32_u32 w32_pe_u32(const unsigned char* p) {
    return (w32_u32)p[0] | ((w32_u32)p[1] << 8) | ((w32_u32)p[2] << 16) |
           ((w32_u32)p[3] << 24);
}
static w32_u64 w32_pe_u64(const unsigned char* p) {
    return (w32_u64)w32_pe_u32(p) | ((w32_u64)w32_pe_u32(p + 4) << 32);
}

struct W32PeInfo {
    unsigned long image_base;
    w32_u32 entry_rva;
    w32_u32 size_of_image;
    w32_u32 size_of_headers;
    w32_u32 import_rva, import_size;
    w32_u32 delay_rva, delay_size;
    w32_u32 reloc_rva, reloc_size;
    w32_u32 tls_rva, tls_size;
    int section_count;
    const unsigned char* sections; // 40 bytes each
};

static int w32_pe_parse(const unsigned char* file, int file_size,
                        struct W32PeInfo* info) {
    if (file_size < 0x40 || file[0] != 'M' || file[1] != 'Z') {
        print("win32: not a PE file (missing MZ header)\n");
        return 0;
    }
    w32_u32 pe_offset = w32_pe_u32(file + 0x3C);
    if (pe_offset + 24 > (w32_u32)file_size ||
        file[pe_offset] != 'P' || file[pe_offset + 1] != 'E' ||
        file[pe_offset + 2] != 0 || file[pe_offset + 3] != 0) {
        print("win32: not a PE file (missing PE signature)\n");
        return 0;
    }
    const unsigned char* coff = file + pe_offset + 4;
    w32_u16 machine = w32_pe_u16(coff);
    info->section_count = w32_pe_u16(coff + 2);
    w32_u16 optional_size = w32_pe_u16(coff + 16);
    const unsigned char* opt = coff + 20;
    if (machine != 0x8664) {
        print("win32: only 64-bit (x86-64) PE programs are supported");
        if (machine == 0x14C) print("; this is a 32-bit program");
        print("\n");
        return 0;
    }
    if (optional_size < 112 || w32_pe_u16(opt) != 0x20B) {
        print("win32: only PE32+ images are supported\n");
        return 0;
    }
    info->entry_rva = w32_pe_u32(opt + 16);
    info->image_base = (unsigned long)w32_pe_u64(opt + 24);
    info->size_of_image = w32_pe_u32(opt + 56);
    info->size_of_headers = w32_pe_u32(opt + 60);
    w32_u32 dir_count = w32_pe_u32(opt + 108);
    const unsigned char* dirs = opt + 112;
    info->import_rva = info->import_size = 0;
    info->delay_rva = info->delay_size = 0;
    info->reloc_rva = info->reloc_size = 0;
    info->tls_rva = info->tls_size = 0;
    if (dir_count > 14) {
        // COM descriptor (.NET) is directory 14.
        if (w32_pe_u32(dirs + 14 * 8) != 0) {
            print("win32: .NET programs are not supported\n");
            return 0;
        }
    }
    if (dir_count > 1) {
        info->import_rva = w32_pe_u32(dirs + 1 * 8);
        info->import_size = w32_pe_u32(dirs + 1 * 8 + 4);
    }
    if (dir_count > 5) {
        info->reloc_rva = w32_pe_u32(dirs + 5 * 8);
        info->reloc_size = w32_pe_u32(dirs + 5 * 8 + 4);
    }
    if (dir_count > 9) {
        info->tls_rva = w32_pe_u32(dirs + 9 * 8);
        info->tls_size = w32_pe_u32(dirs + 9 * 8 + 4);
    }
    if (dir_count > 13) {
        info->delay_rva = w32_pe_u32(dirs + 13 * 8);
        info->delay_size = w32_pe_u32(dirs + 13 * 8 + 4);
    }
    info->sections = opt + optional_size;
    if (info->size_of_image == 0 || info->size_of_image > W32_IMAGE_MAX) {
        print("win32: image size out of supported range\n");
        return 0;
    }
    if (info->entry_rva == 0) {
        print("win32: image has no entry point\n");
        return 0;
    }
    return 1;
}

static int w32_resolve_imports(unsigned char* image,
                               const struct W32PeInfo* info,
                               int* missing_count) {
    *missing_count = 0;
    const unsigned char* desc =
        info->import_rva ? image + info->import_rva
                         : (const unsigned char*)0;
    for (int d = 0; desc && d < 256; ++d, desc += 20) {
        w32_u32 name_rva = w32_pe_u32(desc + 12);
        w32_u32 first_thunk = w32_pe_u32(desc + 16);
        if (!name_rva && !first_thunk) break;
        const char* dll = (const char*)(image + name_rva);
        w32_u32 lookup_rva = w32_pe_u32(desc);
        if (!lookup_rva) lookup_rva = first_thunk;
        const unsigned char* lookup = image + lookup_rva;
        unsigned char* iat = image + first_thunk;
        for (int i = 0; i < 4096; ++i) {
            w32_u64 entry = w32_pe_u64(lookup + i * 8);
            if (!entry) break;
            void* address;
            if (entry & 0x8000000000000000ull) {
                char ordinal[32] = "ordinal ";
                int pos = 8;
                w32_u32 value = (w32_u32)(entry & 0xFFFF);
                char digits[8];
                int dn = 0;
                if (value == 0) digits[dn++] = '0';
                while (value > 0) {
                    digits[dn++] = (char)('0' + value % 10);
                    value /= 10;
                }
                while (dn > 0) ordinal[pos++] = digits[--dn];
                ordinal[pos] = '\0';
                address = w32_make_stub(dll, ordinal);
                ++*missing_count;
            } else {
                const char* name =
                    (const char*)(image + (w32_u32)entry + 2);
                address = w32_lookup_symbol(dll, name);
                if (!address) {
                    address = w32_make_stub(dll, name);
                    ++*missing_count;
                }
            }
            w32_u64 value = (w32_u64)(unsigned long)address;
            for (int b = 0; b < 8; ++b)
                iat[i * 8 + b] = (unsigned char)(value >> (b * 8));
        }
    }
    // Delay-load imports: resolve eagerly the same way.
    if (info->delay_rva) {
        const unsigned char* desc2 = image + info->delay_rva;
        for (int d = 0; d < 64; ++d, desc2 += 32) {
            w32_u32 attributes = w32_pe_u32(desc2);
            w32_u32 name_rva = w32_pe_u32(desc2 + 4);
            w32_u32 iat_rva = w32_pe_u32(desc2 + 12);
            w32_u32 int_rva = w32_pe_u32(desc2 + 16);
            if (!(attributes & 1)) {
                // Legacy VA-based descriptor: fields are virtual
                // addresses at the preferred image base.
                name_rva -= (w32_u32)info->image_base;
                iat_rva -= (w32_u32)info->image_base;
                int_rva -= (w32_u32)info->image_base;
            }
            if (!name_rva && !iat_rva) break;
            const char* dll = (const char*)(image + name_rva);
            const unsigned char* lookup = image + int_rva;
            unsigned char* iat = image + iat_rva;
            for (int i = 0; i < 4096; ++i) {
                w32_u64 entry = w32_pe_u64(lookup + i * 8);
                if (!entry) break;
                void* address = (void*)0;
                if (!(entry & 0x8000000000000000ull)) {
                    const char* name =
                        (const char*)(image + (w32_u32)entry + 2);
                    address = w32_lookup_symbol(dll, name);
                    if (!address) {
                        address = w32_make_stub(dll, name);
                        ++*missing_count;
                    }
                } else {
                    address = w32_make_stub(dll, "ordinal");
                    ++*missing_count;
                }
                w32_u64 value = (w32_u64)(unsigned long)address;
                for (int b = 0; b < 8; ++b)
                    iat[i * 8 + b] = (unsigned char)(value >> (b * 8));
            }
        }
    }
    return 1;
}

static void w32_apply_relocations(unsigned char* image,
                                  const struct W32PeInfo* info,
                                  long delta) {
    if (!delta || !info->reloc_rva) return;
    const unsigned char* block = image + info->reloc_rva;
    const unsigned char* end = block + info->reloc_size;
    while (block + 8 <= end) {
        w32_u32 page_rva = w32_pe_u32(block);
        w32_u32 block_size = w32_pe_u32(block + 4);
        if (block_size < 8) break;
        int count = (int)((block_size - 8) / 2);
        for (int i = 0; i < count; ++i) {
            w32_u16 entry = w32_pe_u16(block + 8 + i * 2);
            int type = entry >> 12;
            int offset = entry & 0xFFF;
            unsigned char* target = image + page_rva + offset;
            if (type == 10) { // DIR64
                w32_u64 value = w32_pe_u64(target) + (w32_u64)delta;
                for (int b = 0; b < 8; ++b)
                    target[b] = (unsigned char)(value >> (b * 8));
            } else if (type == 3) { // HIGHLOW
                w32_u32 value = w32_pe_u32(target) + (w32_u32)delta;
                for (int b = 0; b < 4; ++b)
                    target[b] = (unsigned char)(value >> (b * 8));
            }
            // type 0 (ABSOLUTE) is padding.
        }
        block += block_size;
    }
}

static void w32_reset_runtime(void) {
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) w32_windows[i].used = 0;
    for (int i = 0; i < W32_MAX_CLASSES; ++i) w32_classes[i].used = 0;
    for (int i = 0; i < W32_MAX_TIMERS; ++i) w32_timers[i].used = 0;
    for (int i = 0; i < W32_MAX_GDI; ++i) w32_gdi[i].used = 0;
    for (int i = 0; i < W32_MAX_MENUS; ++i) w32_menus[i].used = 0;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i)
        w32_menu_items[i].used = 0;
    w32_menu_close();
    w32_shell_reset();
    w32_explorer_reset();
    w32_explorer_user_reset();
    w32_menu_owner = -1;
    w32_menu_track = 0;
    w32_menu_loop_active = 0;
    w32_queue_head = w32_queue_tail = 0;
    w32_top_index = -1;
    w32_focus_index = -1;
    w32_capture_index = -1;
    w32_hover_caption = -1;
    w32_press_caption = -1;
    w32_hover_control = -1;
    w32_press_control = -1;
    w32_quit = 0;
    w32_quit_code = 0;
    w32_last_error = 0;
    w32_stub_count = 0;
    w32_stub_reported = 0;
    w32_exited = 0;
    w32_exit_code = 0;
    w32_tls_value = (void*)0;
    w32_heap_reset();
    w32_start_ms = w32_now_ms();
}

// Run a PE image already in memory. Returns the exit code, or -1
// when the image could not be loaded.
static int w32_run_pe(const unsigned char* file, int file_size,
                      const char* display_path, const char* arguments) {
    struct W32PeInfo info;
    if (!w32_pe_parse(file, file_size, &info)) return -1;

    int fd = sagami_memfd_create((int)info.size_of_image);
    if (fd < 0) {
        print("win32: could not allocate the image arena\n");
        return -1;
    }
    long mapped_addr = sagami_mmap((void*)W32_IMAGE_ADDRESS,
                                   (int)info.size_of_image, fd);
    void* mapped = (void*)mapped_addr;
    if (mapped_addr <= 0) {
        print("win32: could not map the image arena\n");
        sagami_close(fd);
        return -1;
    }
    unsigned char* image = (unsigned char*)mapped;
    for (w32_u32 i = 0; i < info.size_of_image; ++i) image[i] = 0;
    int header_copy = (int)info.size_of_headers;
    if (header_copy > file_size) header_copy = file_size;
    for (int i = 0; i < header_copy; ++i) image[i] = file[i];
    for (int s = 0; s < info.section_count; ++s) {
        const unsigned char* section = info.sections + s * 40;
        w32_u32 virtual_size = w32_pe_u32(section + 8);
        w32_u32 virtual_address = w32_pe_u32(section + 12);
        w32_u32 raw_size = w32_pe_u32(section + 16);
        w32_u32 raw_offset = w32_pe_u32(section + 20);
        w32_u32 copy = raw_size;
        if (virtual_size && copy > virtual_size) copy = virtual_size;
        if (virtual_address + copy > info.size_of_image)
            copy = info.size_of_image - virtual_address;
        for (w32_u32 i = 0; i < copy; ++i) {
            w32_u32 from = raw_offset + i;
            image[virtual_address + i] =
                from < (w32_u32)file_size ? file[from] : 0;
        }
    }
    long delta = (long)((unsigned long)image - info.image_base);
    w32_apply_relocations(image, &info, delta);

    w32_reset_runtime();
    w32_image_base = image;
    w32_copy_str(w32_exe_path, sizeof(w32_exe_path), display_path);
    // Command line: "path" arguments
    {
        int pos = 0;
        w32_cmdline[pos++] = '"';
        for (int i = 0; display_path[i] && pos < 200; ++i)
            w32_cmdline[pos++] = display_path[i];
        w32_cmdline[pos++] = '"';
        if (arguments && arguments[0]) {
            w32_cmdline[pos++] = ' ';
            for (int i = 0; arguments[i] && pos < 250; ++i)
                w32_cmdline[pos++] = arguments[i];
        }
        w32_cmdline[pos] = '\0';
    }
    int missing = 0;
    w32_resolve_imports(image, &info, &missing);
    if (missing > 0) {
        print("win32: ");
        print_uint((unsigned int)missing);
        print(" imported function(s) are not implemented yet; they "
              "return 0 and are named when called.\n");
    }
    // The stub page must be executable.
    sagami_mprotect(w32_stub_code, (int)sizeof(w32_stub_code), 1 | 4);
    // Image: read + execute (W^X). Data sections that the program
    // writes to would fault; keep the whole image RWX-equivalent by
    // mapping RW first for setup, then RX. Programs that write to
    // .data need RW, so split: headers+code RX is not knowable
    // simply; use RW for data sections and RX elsewhere.
    for (int s = 0; s < info.section_count; ++s) {
        const unsigned char* section = info.sections + s * 40;
        w32_u32 virtual_size = w32_pe_u32(section + 8);
        w32_u32 virtual_address = w32_pe_u32(section + 12);
        w32_u32 characteristics = w32_pe_u32(section + 36);
        int prot = 1;
        if (characteristics & 0x80000000u) prot |= 2; // MEM_WRITE
        if (characteristics & 0x20000000u) prot |= 4; // MEM_EXECUTE
        if ((prot & 2) && (prot & 4)) prot = 1 | 4;   // W^X: prefer X
        int length = (int)((virtual_size + 4095) & ~4095u);
        if (length > 0)
            sagami_mprotect(image + virtual_address, length, prot);
    }

    // TLS callbacks run before the entry point (DLL_PROCESS_ATTACH).
    if (info.tls_rva) {
        const unsigned char* tls = image + info.tls_rva;
        w32_u64 callbacks = w32_pe_u64(tls + 24);
        if (callbacks) {
            const unsigned char* list =
                (const unsigned char*)(unsigned long)callbacks;
            for (int i = 0; i < 64; ++i) {
                w32_u64 callback = w32_pe_u64(list + i * 8);
                if (!callback) break;
                typedef void (*TlsCallback)(void*, w32_u32, void*)
                    __attribute__((ms_abi));
                TlsCallback fn =
                    (TlsCallback)(unsigned long)callback;
                fn(image, 1, (void*)0);
            }
        }
    }

    typedef int (*WinMainFn)(void*, void*, char*, int)
        __attribute__((ms_abi));
    WinMainFn entry =
        (WinMainFn)(image + info.entry_rva);
    char* cmdline_arg = w32_cmdline;
    // WinMain receives the command line without the program name.
    while (*cmdline_arg && *cmdline_arg != ' ') ++cmdline_arg;
    while (*cmdline_arg == ' ') ++cmdline_arg;

    int exit_code;
    if (w32_setjmp(&w32_jmp) == 0) {
        exit_code = entry(image, (void*)0, cmdline_arg, 5 /* SW_SHOW */);
    } else {
        exit_code = w32_exit_code;
    }

    if (w32_frame_open) {
        sagami_window_set_raw_chrome(&w32_frame, 0);
        sagami_window_close(&w32_frame);
        w32_frame_open = 0;
    }
    // Restore RW so the arena can be reused next run.
    sagami_mprotect(image, (int)info.size_of_image, 1 | 2);
    // No munmap syscall: the mapping is replaced by the next run's
    // mmap at the same address, and closing the fd drops the object.
    sagami_close(fd);
    w32_image_base = (void*)0;
    return exit_code;
}
