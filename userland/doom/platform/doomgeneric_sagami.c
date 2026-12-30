/* doomgeneric platform layer for SagamiOS.
 *
 * Implements the six DG_* functions doomgeneric asks for, plus main().
 * Everything SagamiOS-specific lives here and in ../shim; the
 * doomgeneric sources themselves are unmodified (fetched separately,
 * see ../fetch-doomgeneric.sh).
 *
 * Address layout inside the 66 MiB user window (1 GiB..1 GiB+66 MiB):
 *   0x40000000  ELF image (text/rodata/data/bss incl. the 40 MiB heap
 *               arena from shim/libc.c), roughly 41 MiB
 *   0x43000000  display backbuffer memfd mapping (pitch*height bytes;
 *               3 MiB at 1024x768, 14.7 MiB at 2560x1440)
 * The frontbuffer is never mapped into user space: frames are drawn
 * into the backbuffer and handed to the kernel with the page-flip
 * display command, which copies it to the real framebuffer.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "doomgeneric.h"
#include "doomkeys.h"
#include "sagami_graphics.h"
#include "sagami_libc.h"
#include "sagami_syscalls.h"

/* Proposed syscall numbers, not yet in the kernel (see ../README.md).
 * Both are probed at runtime and fall back gracefully on -ENOSYS. */
#define SAGAMI_SYSCALL_CLOCK_MS 23
#define BACKBUFFER_ADDRESS ((void*)0x43000000u)
#define WAD_PATH "/doom.wad"

/* ------------------------------------------------------------------ */
/* Time                                                                */
/*                                                                     */
/* The kernel currently exposes only whole seconds (system_info) and  */
/* its sleep syscall is a no-op, so a millisecond clock has to come   */
/* from somewhere else until a clock syscall exists:                   */
/*   1. proposed syscall 23 (monotonic ms), if the kernel grows it;   */
/*   2. rdtsc calibrated against the one-second uptime boundary.      */
/* (2) assumes an invariant TSC, true on QEMU and modern CPUs, but    */
/* it is a fallback, not a substitute for the syscall.                */
/* ------------------------------------------------------------------ */

static int g_clock_syscall_ok = -1; /* -1 unknown, 0 no, 1 yes */
static uint64_t g_tsc_base = 0;
static uint64_t g_tsc_per_ms = 0;
static uint32_t g_ms_base = 0;

static uint64_t read_tsc(void) {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static uint32_t uptime_seconds(void) {
    struct sagami_system_info info;
    memset(&info, 0, sizeof(info));
    if (sagami_system_info(&info) != 0) {
        return 0;
    }
    return info.uptime_seconds;
}

static void calibrate_tsc(void) {
    /* Wait for the uptime second to tick over, then measure one full
     * second of TSC. Blocks for up to ~2 s at startup. */
    uint32_t start = uptime_seconds();
    while (uptime_seconds() == start) {
    }
    uint64_t tsc_start = read_tsc();
    uint32_t second = uptime_seconds();
    while (uptime_seconds() == second) {
    }
    uint64_t elapsed = read_tsc() - tsc_start;
    g_tsc_per_ms = elapsed / 1000u;
    if (g_tsc_per_ms == 0) {
        g_tsc_per_ms = 1;
    }
    g_tsc_base = read_tsc();
    g_ms_base = uptime_seconds() * 1000u;
}

uint32_t sagami_platform_ticks_ms(void) {
    if (g_clock_syscall_ok != 0) {
        long result = sagami_syscall3(SAGAMI_SYSCALL_CLOCK_MS, 0, 0, 0);
        if (result >= 0) {
            g_clock_syscall_ok = 1;
            return (uint32_t)result;
        }
        g_clock_syscall_ok = 0;
        calibrate_tsc();
    }
    return g_ms_base + (uint32_t)((read_tsc() - g_tsc_base) / g_tsc_per_ms);
}

uint32_t DG_GetTicksMs(void) { return sagami_platform_ticks_ms(); }

void DG_SleepMs(uint32_t ms) {
    /* sagami_sleep() is currently a no-op in the kernel; if it becomes
     * a real sleep this still works, the busy-wait just ends early. */
    uint32_t start = DG_GetTicksMs();
    sagami_sleep((int)ms);
    while (DG_GetTicksMs() - start < ms) {
    }
}

/* ------------------------------------------------------------------ */
/* Display                                                             */
/* ------------------------------------------------------------------ */

static sagami_gfx_context_t g_gfx;
static int g_display_ok = 0;

static int open_display(void) {
    memset(&g_gfx, 0, sizeof(g_gfx));
    g_gfx.display_fd = sagami_open("/dev/display0", 0);
    if (g_gfx.display_fd < 0) {
        return -1;
    }
    struct sagami_display_mode_info mode;
    if (sagami_read(g_gfx.display_fd, (char*)&mode, sizeof(mode)) !=
        (int)sizeof(mode)) {
        return -1;
    }
    g_gfx.width = mode.width;
    g_gfx.height = mode.height;
    g_gfx.pitch = mode.pitch;
    g_gfx.bpp = mode.bpp;
    g_gfx.framebuffer_size = mode.framebuffer_size;
    if (mode.bpp != 32) {
        printf("doom: display bpp %u not supported (need 32)\n", mode.bpp);
        return -1;
    }
    g_gfx.backbuffer_fd = sagami_memfd_create((int)mode.framebuffer_size);
    if (g_gfx.backbuffer_fd < 0 ||
        sagami_ftruncate(g_gfx.backbuffer_fd,
                         (int)mode.framebuffer_size) < 0) {
        return -1;
    }
    long mapped = sagami_mmap(BACKBUFFER_ADDRESS,
                              (int)mode.framebuffer_size,
                              g_gfx.backbuffer_fd);
    if (mapped < 0) {
        printf("doom: backbuffer mmap failed (%ld)\n", mapped);
        return -1;
    }
    g_gfx.backbuffer = (sagami_u32*)(uintptr_t)mapped;
    g_gfx.buffer = g_gfx.backbuffer;
    return 0;
}

void DG_Init(void) {
    g_display_ok = open_display() == 0;
    if (!g_display_ok) {
        printf("doom: could not open /dev/display0, running headless\n");
    }
}

void DG_DrawFrame(void) {
    if (!g_display_ok) {
        return;
    }
    /* DG_ScreenBuffer is DOOMGENERIC_RESX x DOOMGENERIC_RESY pixels of
     * 0x00RRGGBB (doomgeneric's default rgba8888 offsets). Scale by an
     * integer factor when it fits, nearest-neighbour otherwise, and
     * centre with black borders. */
    int src_w = DOOMGENERIC_RESX;
    int src_h = DOOMGENERIC_RESY;
    int dst_w = (int)g_gfx.width;
    int dst_h = (int)g_gfx.height;
    int scale = dst_w / src_w < dst_h / src_h ? dst_w / src_w
                                               : dst_h / src_h;
    int out_w, out_h;
    if (scale >= 1) {
        out_w = src_w * scale;
        out_h = src_h * scale;
    } else {
        scale = 0;
        out_w = dst_w;
        out_h = dst_w * src_h / src_w;
        if (out_h > dst_h) {
            out_h = dst_h;
            out_w = dst_h * src_w / src_h;
        }
    }
    int origin_x = (dst_w - out_w) / 2;
    int origin_y = (dst_h - out_h) / 2;
    sagami_gfx_clear(&g_gfx, 0xFF000000u);
    for (int y = 0; y < out_h; ++y) {
        int src_y = scale >= 1 ? y / scale : y * src_h / out_h;
        const pixel_t* src_row = DG_ScreenBuffer + src_y * src_w;
        sagami_u32* dst_row =
            g_gfx.backbuffer +
            (origin_y + y) * (g_gfx.pitch / 4u) + origin_x;
        for (int x = 0; x < out_w; ++x) {
            int src_x = scale >= 1 ? x / scale : x * src_w / out_w;
            dst_row[x] = 0xFF000000u | (src_row[src_x] & 0x00FFFFFFu);
        }
    }
    sagami_gfx_flip(&g_gfx);
}

void DG_SetWindowTitle(const char* title) {
    printf("doom: %s\n", title ? title : "");
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/*                                                                     */
/* /dev/input/event0 delivers 24-byte records:                        */
/*   { u32 type (1=key, 2=pointer); i32 code; i32 value;              */
/*     i32 dx; i32 dy; u32 buttons; }                                 */
/* code is the kernel's Key enum ordinal (Ps2Keyboard.hpp). Today     */
/* the kernel only reports presses (value is always 1; releases and   */
/* Shift/Ctrl/Alt/Tab/F-keys never reach user space), which DOOM      */
/* cannot play with: movement keys would stick forever and fire/use/  */
/* run/strafe modifiers would not exist. Until the kernel reports     */
/* releases and modifiers (see ../README.md), synthesise a release    */
/* 180 ms after the last press/repeat of each key. PS/2 typematic     */
/* repeat keeps held keys alive; taps shorter than the timeout still  */
/* register. This is a stopgap and is compiled out automatically      */
/* once real release events (value == 0) are observed.                */
/* ------------------------------------------------------------------ */

struct input_event {
    uint32_t type;
    int32_t code;
    int32_t value;
    int32_t dx;
    int32_t dy;
    uint32_t buttons;
};

#define KEY_QUEUE_CAPACITY 64
#define SYNTHETIC_RELEASE_MS 180u

static int g_input_fd = -1;
static struct {
    int pressed;
    unsigned char key;
} g_key_queue[KEY_QUEUE_CAPACITY];
static int g_key_head = 0;
static int g_key_tail = 0;
static int g_real_releases_seen = 0;
/* Last press time per doom key, for synthetic releases. */
static uint32_t g_key_down_since[256];
static unsigned char g_key_is_down[256];

/* Kernel Key enum ordinals (kernel/include/sagami/kernel/
 * Ps2Keyboard.hpp). Kept numeric because userland has no shared
 * header for it yet; if the enum changes, this table must follow. */
enum sagami_key {
    SK_UP = 3, SK_DOWN = 4, SK_LEFT = 5, SK_RIGHT = 6,
    SK_RETURN = 7, SK_SPACE = 8, SK_BACKSPACE = 9, SK_ESCAPE = 10,
    SK_A = 11, /* .. SK_Z = 36, letters are contiguous */
    SK_UPPER_A = 37, /* .. SK_UPPER_Z = 62 */
    SK_NUM0 = 63, /* .. SK_NUM9 = 72 */
    SK_SLASH = 73, SK_DOT = 74, SK_COMMA = 75, SK_MINUS = 76,
    SK_EQUALS = 77, SK_LEFT_BRACKET = 78, SK_RIGHT_BRACKET = 79,
    SK_SEMICOLON = 80, SK_QUOTE = 81, SK_BACKSLASH = 82, SK_GRAVE = 83,
    SK_EXCLAMATION = 84, SK_AT = 85, SK_HASH = 86, SK_DOLLAR = 87,
    SK_PERCENT = 88, SK_CARET = 89, SK_AMPERSAND = 90, SK_STAR = 91,
    SK_LEFT_PAREN = 92, SK_RIGHT_PAREN = 93, SK_UNDERSCORE = 94,
    SK_PLUS = 95, SK_LEFT_BRACE = 96, SK_RIGHT_BRACE = 97,
    SK_COLON = 98, SK_DOUBLE_QUOTE = 99, SK_PIPE = 100,
    SK_LESS_THAN = 101, SK_GREATER_THAN = 102, SK_QUESTION = 103,
    SK_TILDE = 104,
    /* Proposed additions, not in the kernel enum yet. The numeric
     * values are a suggestion for whoever extends it (append-only so
     * existing ordinals do not move); see ../README.md. */
    SK_TAB = 105, SK_LEFT_SHIFT = 106, SK_RIGHT_SHIFT = 107,
    SK_LEFT_CTRL = 108, SK_RIGHT_CTRL = 109,
    SK_LEFT_ALT = 110, SK_RIGHT_ALT = 111,
    SK_F1 = 112, /* .. SK_F12 = 123 */
    SK_CAPS_LOCK = 124, SK_HOME = 125, SK_END = 126,
    SK_PAGE_UP = 127, SK_PAGE_DOWN = 128, SK_INSERT = 129,
    SK_DELETE = 130,
};

static unsigned char translate_key(int32_t code) {
    if (code >= SK_A && code <= SK_A + 25) {
        return (unsigned char)('a' + (code - SK_A));
    }
    if (code >= SK_UPPER_A && code <= SK_UPPER_A + 25) {
        return (unsigned char)('a' + (code - SK_UPPER_A));
    }
    if (code >= SK_NUM0 && code <= SK_NUM0 + 9) {
        return (unsigned char)('0' + (code - SK_NUM0));
    }
    if (code >= SK_F1 && code <= SK_F1 + 11) {
        static const unsigned char fkeys[] = {
            KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6,
            KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12,
        };
        return fkeys[code - SK_F1];
    }
    switch (code) {
    case SK_UP: return KEY_UPARROW;
    case SK_DOWN: return KEY_DOWNARROW;
    case SK_LEFT: return KEY_LEFTARROW;
    case SK_RIGHT: return KEY_RIGHTARROW;
    case SK_RETURN: return KEY_ENTER;
    case SK_SPACE: return KEY_USE;
    case SK_BACKSPACE: return KEY_BACKSPACE;
    case SK_ESCAPE: return KEY_ESCAPE;
    case SK_COMMA: return KEY_STRAFE_L;
    case SK_DOT: return KEY_STRAFE_R;
    case SK_SLASH: return '/';
    case SK_MINUS: return KEY_MINUS;
    case SK_EQUALS: return KEY_EQUALS;
    case SK_LEFT_BRACKET: return '[';
    case SK_RIGHT_BRACKET: return ']';
    case SK_SEMICOLON: return ';';
    case SK_QUOTE: return '\'';
    case SK_BACKSLASH: return '\\';
    case SK_GRAVE: return '`';
    case SK_TAB: return KEY_TAB;
    case SK_LEFT_SHIFT:
    case SK_RIGHT_SHIFT: return KEY_RSHIFT;
    case SK_LEFT_CTRL:
    case SK_RIGHT_CTRL: return KEY_FIRE;
    case SK_LEFT_ALT:
    case SK_RIGHT_ALT: return KEY_RALT;
    case SK_CAPS_LOCK: return KEY_CAPSLOCK;
    case SK_HOME: return KEY_HOME;
    case SK_END: return KEY_END;
    case SK_PAGE_UP: return KEY_PGUP;
    case SK_PAGE_DOWN: return KEY_PGDN;
    case SK_INSERT: return KEY_INS;
    case SK_DELETE: return KEY_DEL;
    default: return 0;
    }
}

static void queue_key(int pressed, unsigned char key) {
    int next = (g_key_tail + 1) % KEY_QUEUE_CAPACITY;
    if (next == g_key_head) {
        return; /* full: drop, DOOM polls every tic */
    }
    g_key_queue[g_key_tail].pressed = pressed;
    g_key_queue[g_key_tail].key = key;
    g_key_tail = next;
}

static void poll_input(void) {
    if (g_input_fd < 0) {
        g_input_fd = sagami_open("/dev/input/event0", 0);
        if (g_input_fd < 0) {
            return;
        }
    }
    for (;;) {
        struct input_event event;
        int count = sagami_read(g_input_fd, (char*)&event, sizeof(event));
        if (count != (int)sizeof(event)) {
            break; /* -EAGAIN when empty */
        }
        if (event.type != 1) {
            continue; /* pointer events: doomgeneric has no mouse path */
        }
        unsigned char key = translate_key(event.code);
        if (!key) {
            continue;
        }
        if (event.value == 0) {
            g_real_releases_seen = 1;
            if (g_key_is_down[key]) {
                g_key_is_down[key] = 0;
                queue_key(0, key);
            }
        } else {
            if (!g_key_is_down[key]) {
                g_key_is_down[key] = 1;
                queue_key(1, key);
            }
            g_key_down_since[key] = DG_GetTicksMs();
        }
    }
    if (!g_real_releases_seen) {
        uint32_t now = DG_GetTicksMs();
        for (int key = 0; key < 256; ++key) {
            if (g_key_is_down[key] &&
                now - g_key_down_since[key] >= SYNTHETIC_RELEASE_MS) {
                g_key_is_down[key] = 0;
                queue_key(0, (unsigned char)key);
            }
        }
    }
}

int DG_GetKey(int* pressed, unsigned char* key) {
    poll_input();
    if (g_key_head == g_key_tail) {
        return 0;
    }
    *pressed = g_key_queue[g_key_head].pressed;
    *key = g_key_queue[g_key_head].key;
    g_key_head = (g_key_head + 1) % KEY_QUEUE_CAPACITY;
    return 1;
}

/* ------------------------------------------------------------------ */
/* WAD preload + main                                                  */
/* ------------------------------------------------------------------ */

/* Read the whole IWAD into RAM once, sequentially, in 4096-byte
 * chunks (the syscall cap). DOOM then does random access against the
 * in-memory copy through the shim's fopen/fseek/fread, so no lseek
 * syscall is needed for the WAD itself. */
static int preload_wad(void) {
    struct sagami_stat stat;
    memset(&stat, 0, sizeof(stat));
    if (sagami_stat(WAD_PATH, &stat) != 0 || stat.size == 0) {
        printf("doom: %s not found. Supply an IWAD as a boot module "
               "(see userland/doom/README.md).\n", WAD_PATH);
        return -1;
    }
    int fd = sagami_open(WAD_PATH, 0);
    if (fd < 0) {
        printf("doom: could not open %s\n", WAD_PATH);
        return -1;
    }
    unsigned char* data = malloc(stat.size);
    if (!data) {
        printf("doom: out of memory for %u-byte WAD\n", stat.size);
        sagami_close(fd);
        return -1;
    }
    size_t done = 0;
    while (done < stat.size) {
        size_t remaining = stat.size - done;
        int chunk = remaining > 4096 ? 4096 : (int)remaining;
        int count = sagami_read(fd, (char*)data + done, chunk);
        if (count <= 0) {
            printf("doom: short read on %s at %u/%u\n", WAD_PATH,
                   (unsigned int)done, stat.size);
            sagami_close(fd);
            return -1;
        }
        done += (size_t)count;
    }
    sagami_close(fd);
    if (stat.size < 12 ||
        (memcmp(data, "IWAD", 4) != 0 && memcmp(data, "PWAD", 4) != 0)) {
        printf("doom: %s is not a WAD file\n", WAD_PATH);
        return -1;
    }
    sagami_libc_register_preload(WAD_PATH, data, stat.size);
    printf("doom: preloaded %s (%u bytes)\n", WAD_PATH, stat.size);
    return 0;
}

/* Seed an in-memory default.cfg so A/D strafe while the arrows keep
 * DOOM's classic move/turn role. The shim serves this back to
 * M_LoadDefaults; nothing is persisted across boots. */
static void seed_config(void) {
    FILE* config = fopen("default.cfg", "w");
    if (!config) {
        return;
    }
    fprintf(config, "key_strafeleft %d\n", 'a');
    fprintf(config, "key_straferight %d\n", 'd');
    fclose(config);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    if (preload_wad() != 0) {
        return 1;
    }
    seed_config();
    static char* doom_argv[] = {
        (char*)"doom",
        (char*)"-iwad", (char*)WAD_PATH,
        NULL,
    };
    doomgeneric_Create(3, doom_argv);
    for (;;) {
        doomgeneric_Tick();
    }
    return 0;
}
