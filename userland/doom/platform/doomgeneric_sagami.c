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
 *   0x43000000  display backbuffer memfd mapping (640x400x4 bytes)
 * The frontbuffer is never mapped into user space: each frame is
 * drawn into the backbuffer at DOOM's native resolution and handed
 * to the kernel with the window-frame display command, so the
 * desktop composites it inside the DOOM window (windowed mode)
 * instead of DOOM taking over the whole screen.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d_event.h"
#include "doomgeneric.h"
#include "doomkeys.h"
#include "sagami_graphics.h"
#include "input_sagami.h"
#include "sagami_libc.h"
#include "sagami_syscalls.h"

/* Syscall 23 is clock_ms in the kernel (Syscall.hpp). It is still
 * probed at runtime so an older kernel falls back to TSC timing. */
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

/* Defined in sound_sagami.c; keeps /dev/dsp fed while DOOM sleeps
 * between tics so music does not depend on the tic rate alone. */
void sagami_sound_pump(void);

void DG_SleepMs(uint32_t ms) {
    /* Kernel sleep is real but rounds up to the 120 Hz timer tick
     * (~8.3 ms), so sleep most of the interval in the kernel and
     * spin only the remainder. Pump audio in slices meanwhile. */
    uint32_t start = DG_GetTicksMs();
    while (DG_GetTicksMs() - start < ms) {
        uint32_t remaining = ms - (DG_GetTicksMs() - start);
        sagami_sound_pump();
        if (remaining > 12) {
            sagami_sleep((int)(remaining - 9));
        }
    }
    sagami_sound_pump();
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
    if (mode.bpp != 32) {
        printf("doom: display bpp %u not supported (need 32)\n", mode.bpp);
        return -1;
    }
    /* Windowed mode: the backbuffer is DOOM's native frame, tightly
     * packed, and the desktop scales it into the window. */
    g_gfx.width = DOOMGENERIC_RESX;
    g_gfx.height = DOOMGENERIC_RESY;
    g_gfx.pitch = DOOMGENERIC_RESX * 4u;
    g_gfx.bpp = 32;
    g_gfx.framebuffer_size = g_gfx.pitch * g_gfx.height;
    g_gfx.backbuffer_fd = sagami_memfd_create((int)g_gfx.framebuffer_size);
    if (g_gfx.backbuffer_fd < 0 ||
        sagami_ftruncate(g_gfx.backbuffer_fd,
                         (int)g_gfx.framebuffer_size) < 0) {
        return -1;
    }
    long mapped = sagami_mmap(BACKBUFFER_ADDRESS,
                              (int)g_gfx.framebuffer_size,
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
    /* DG_ScreenBuffer is DOOMGENERIC_RESX x DOOMGENERIC_RESY pixels
     * of 0x00RRGGBB (doomgeneric's default rgba8888 offsets). Copy
     * 1:1 with opaque alpha; the desktop scales it into the window. */
    const int count = DOOMGENERIC_RESX * DOOMGENERIC_RESY;
    /* Two pixels per 64-bit store, forcing opaque alpha. */
    uint64_t* dest = (uint64_t*)g_gfx.backbuffer;
    const uint64_t* source = (const uint64_t*)DG_ScreenBuffer;
    for (int i = 0; i < count / 2; ++i) {
        dest[i] = (source[i] & 0x00FFFFFF00FFFFFFull) |
                  0xFF000000FF000000ull;
    }
    sagami_gfx_present_window(&g_gfx, DOOMGENERIC_RESX, DOOMGENERIC_RESY);
}

void DG_SetWindowTitle(const char* title) {
    printf("doom: %s\n", title ? title : "");
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/*                                                                     */
/* /dev/input/event0 delivers 24-byte records (see input_sagami.h).  */
/* Translation, press/release/repeat tracking and the synthetic-     */
/* release stopgap for kernels that only report presses live in      */
/* input_sagami.c so they can be host-tested.                        */
/* ------------------------------------------------------------------ */

static int g_input_fd = -1;
static struct sagami_input_state g_input;
static int g_input_ready = 0;

static void post_mouse_event(void);

static void poll_input(void) {
    if (!g_input_ready) {
        sagami_input_init(&g_input);
        g_input_ready = 1;
    }
    if (g_input_fd < 0) {
        g_input_fd = sagami_open("/dev/input/event0", 0);
        if (g_input_fd < 0) {
            return;
        }
    }
    for (;;) {
        struct sagami_input_event event;
        int count = sagami_read(g_input_fd, (char*)&event, sizeof(event));
        if (count != (int)sizeof(event)) {
            break; /* -EAGAIN when empty */
        }
        sagami_input_handle(&g_input, &event, DG_GetTicksMs());
    }
    sagami_input_poll_synthetic(&g_input, DG_GetTicksMs());
    post_mouse_event();
}

/* Forward accumulated pointer motion as a DOOM ev_mouse event.
 * Kernel dy is positive when the mouse moves down; DOOM wants
 * positive data3 for forward, hence the negation. The x4/x2 scale
 * puts PS/2 packet deltas in the range DOOM's mouseSensitivity
 * arithmetic expects. Buttons use the same bit order on both sides
 * (1=left/fire, 2=right/strafe, 4=middle/forward by default).
 * Wheel steps, if the kernel ever reports them in the pointer
 * record's value field, become next/previous-weapon key taps.
 * Note: the desktop loop does not route pointer events to the
 * focused client yet, so this stays dormant until it does. */
static void post_mouse_event(void) {
    uint32_t buttons;
    int32_t dx, dy, wheel;
    if (!sagami_input_take_mouse(&g_input, &buttons, &dx, &dy, &wheel)) {
        return;
    }
    event_t event;
    memset(&event, 0, sizeof(event));
    event.type = ev_mouse;
    event.data1 = (int)buttons;
    event.data2 = dx * 4;
    event.data3 = -dy * 2;
    D_PostEvent(&event);
    while (wheel > 0) {
        sagami_input_inject_key(&g_input, 1, ']');
        sagami_input_inject_key(&g_input, 0, ']');
        wheel--;
    }
    while (wheel < 0) {
        sagami_input_inject_key(&g_input, 1, '[');
        sagami_input_inject_key(&g_input, 0, '[');
        wheel++;
    }
}

int DG_GetKey(int* pressed, unsigned char* key) {
    poll_input();
    return sagami_input_next_key(&g_input, pressed, key);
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

/* ------------------------------------------------------------------ */
/* Config / savegame persistence                                       */
/*                                                                     */
/* DOOM writes default.cfg, chocolate-doom.cfg and doomsavN.dsg     */
/* through the shim's in-memory registry. The shim calls the hook    */
/* below on fclose/fflush; here they are written to the ramfs at     */
/* /tmp/doom-<name> when they fit its 4096-byte per-file cap         */
/* (config does, savegames usually do not) and loaded back at        */
/* startup, so they survive a DOOM restart but not a reboot. A       */
/* copy placed on the FAT32 disk as /disk/<name> is also loaded      */
/* (read-only there, and the kernel caps /disk reads at 2047         */
/* bytes, which is detected and reported rather than silently        */
/* truncating). Anything that cannot be persisted is reported on     */
/* the console; nothing pretends to have saved.                      */
/* ------------------------------------------------------------------ */

#define RAMFS_FILE_CAP 4096u
#define DISK_READ_CAP 2047u

static const char* const g_persist_names[] = {
    "default.cfg", "chocolate-doom.cfg",
    "doomsav0.dsg", "doomsav1.dsg", "doomsav2.dsg",
    "doomsav3.dsg", "doomsav4.dsg", "doomsav5.dsg",
};
#define PERSIST_NAME_COUNT \
    (sizeof(g_persist_names) / sizeof(g_persist_names[0]))

static int persist_name_index(const char* name) {
    for (size_t i = 0; i < PERSIST_NAME_COUNT; ++i) {
        if (strcmp(g_persist_names[i], name) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static void persist_hook(const char* name, const unsigned char* data,
                         size_t length) {
    static unsigned char reported_too_big[PERSIST_NAME_COUNT];
    int index = persist_name_index(name);
    if (index < 0) {
        return;
    }
    if (length > RAMFS_FILE_CAP) {
        if (!reported_too_big[index]) {
            reported_too_big[index] = 1;
            printf("doom: %s is %u bytes, over the %u-byte ramfs cap; "
                   "kept in memory only, not persisted\n",
                   name, (unsigned int)length, RAMFS_FILE_CAP);
        }
        return;
    }
    char path[64];
    snprintf(path, sizeof(path), "/tmp/doom-%s", name);
    /* O_WRONLY | O_CREAT | O_TRUNC (POSIX octal values). */
    int fd = sagami_open(path, 1 | 0100 | 01000);
    if (fd < 0) {
        printf("doom: could not open %s for writing; %s not persisted\n",
               path, name);
        return;
    }
    size_t done = 0;
    while (done < length) {
        size_t remaining = length - done;
        int chunk = remaining > 4096 ? 4096 : (int)remaining;
        int written = sagami_write(fd, (const char*)data + done, chunk);
        if (written <= 0) {
            break;
        }
        done += (size_t)written;
    }
    sagami_close(fd);
    if (done == length) {
        printf("doom: saved %s to %s (%u bytes, ramfs: lost on reboot)\n",
               name, path, (unsigned int)length);
    } else {
        printf("doom: short write on %s (%u/%u); %s not persisted\n",
               path, (unsigned int)done, (unsigned int)length, name);
    }
}

/* Load one file fully; returns malloc'd buffer or NULL. A short read
 * against the statted size (the /disk cap) is an error, not a
 * truncated load. */
static unsigned char* load_whole_file(const char* path, size_t* out_length) {
    struct sagami_stat stat;
    memset(&stat, 0, sizeof(stat));
    if (sagami_stat(path, &stat) != 0 || stat.size == 0 ||
        stat.size > 1024u * 1024u) {
        return NULL;
    }
    int fd = sagami_open(path, 0);
    if (fd < 0) {
        return NULL;
    }
    unsigned char* data = malloc(stat.size);
    if (!data) {
        sagami_close(fd);
        return NULL;
    }
    size_t done = 0;
    while (done < stat.size) {
        size_t remaining = stat.size - done;
        int chunk = remaining > 4096 ? 4096 : (int)remaining;
        int count = sagami_read(fd, (char*)data + done, chunk);
        if (count <= 0) {
            break;
        }
        done += (size_t)count;
    }
    sagami_close(fd);
    if (done != stat.size) {
        printf("doom: %s read %u/%u bytes (kernel read cap?); ignored\n",
               path, (unsigned int)done, stat.size);
        free(data);
        return NULL;
    }
    *out_length = done;
    return data;
}

static int g_config_restored = 0;

static void restore_persisted_files(void) {
    for (size_t i = 0; i < PERSIST_NAME_COUNT; ++i) {
        const char* name = g_persist_names[i];
        char path[64];
        size_t length = 0;
        unsigned char* data = NULL;
        snprintf(path, sizeof(path), "/tmp/doom-%s", name);
        data = load_whole_file(path, &length);
        if (!data) {
            snprintf(path, sizeof(path), "/disk/%s", name);
            data = load_whole_file(path, &length);
        }
        if (!data) {
            continue;
        }
        sagami_libc_register_memfile(name, data, length);
        printf("doom: restored %s from %s (%u bytes)\n", name, path,
               (unsigned int)length);
        if (strcmp(name, "default.cfg") == 0) {
            g_config_restored = 1;
        }
        free(data);
    }
}

/* Seed default.cfg so A/D strafe while the arrows keep DOOM's
 * classic move/turn role. A restored config is kept as-is; the seed
 * lines are only appended when it has no strafe bindings. */
static void seed_config(void) {
    if (g_config_restored) {
        FILE* config = fopen("default.cfg", "r");
        int has_strafe = 0;
        if (config) {
            char line[128];
            while (fgets(line, sizeof(line), config)) {
                if (strncmp(line, "key_strafeleft", 14) == 0) {
                    has_strafe = 1;
                    break;
                }
            }
            fclose(config);
        }
        if (has_strafe) {
            return;
        }
        config = fopen("default.cfg", "a");
        if (!config) {
            return;
        }
        fprintf(config, "key_strafeleft %d\n", 'a');
        fprintf(config, "key_straferight %d\n", 'd');
        fclose(config);
        return;
    }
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
    sagami_libc_set_persist_hook(persist_hook);
    atexit(sagami_libc_flush_memfiles);
    restore_persisted_files();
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
