#pragma once
/* Internal interface between the platform layer and the libc shim. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Register an in-memory file (the preloaded WAD) so fopen()/access()/
 * stat() can find it. The buffer must outlive the program. */
void sagami_libc_register_preload(const char* path, const void* data,
                                  size_t length);

/* Copy data into the writable in-memory registry under name
 * (basename), so fopen() finds it. Used to restore config/savegames
 * loaded from a real filesystem path at startup. */
void sagami_libc_register_memfile(const char* name, const void* data,
                                  size_t length);

/* Called when a writable memfile is closed or flushed, and for every
 * dirty memfile from sagami_libc_flush_memfiles(). The platform
 * layer decides whether/how to persist; the shim itself has no
 * filesystem. */
typedef void (*sagami_persist_hook)(const char* name,
                                    const unsigned char* data,
                                    size_t length);
void sagami_libc_set_persist_hook(sagami_persist_hook hook);
void sagami_libc_flush_memfiles(void);

/* Provided by the platform layer; a weak zero-returning default lives
 * in libc.c so the shim also links without it. */
uint32_t sagami_platform_ticks_ms(void);

/* Write to the console (fd 1), chunked to the 4096-byte syscall cap. */
void sagami_console_write(const char* text, size_t length);

#ifdef __cplusplus
}
#endif
