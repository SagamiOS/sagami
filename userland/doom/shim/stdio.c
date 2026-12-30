/* Minimal stdio for doomgeneric on SagamiOS.
 *
 * There is no general filesystem to open yet, so FILEs are:
 *  - console streams (stdin/stdout/stderr) going to fd 1,
 *  - preloaded in-memory files registered by the platform layer
 *    (the WAD; this is what makes fseek()+fread() random access work
 *    without an lseek syscall),
 *  - writable in-memory files kept in a small registry by basename,
 *    so config/savegame writes can be read back within the session.
 *    They vanish at exit; persisting them needs a writable filesystem
 *    in the kernel (see ../README.md).
 */
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "sagami_libc.h"

#define MAX_PRELOADS 4
#define MAX_MEMFILES 16
#define NAME_CAPACITY 64

struct preload {
    char path[NAME_CAPACITY];
    const unsigned char* data;
    size_t length;
};

struct memfile {
    char name[NAME_CAPACITY];
    unsigned char* data;
    size_t length;
    size_t capacity;
    int used;
    int dirty;
};

static sagami_persist_hook g_persist_hook = NULL;

void sagami_libc_set_persist_hook(sagami_persist_hook hook) {
    g_persist_hook = hook;
}

static void persist_memfile(struct memfile* memfile) {
    if (g_persist_hook && memfile->dirty) {
        g_persist_hook(memfile->name, memfile->data, memfile->length);
        memfile->dirty = 0;
    }
}

void sagami_libc_flush_memfiles(void); /* defined after the registry */

static struct preload g_preloads[MAX_PRELOADS];
static int g_preload_count = 0;
static struct memfile g_memfiles[MAX_MEMFILES];

enum file_kind { KIND_CONSOLE, KIND_PRELOAD, KIND_MEMFILE };

struct sagami_file {
    enum file_kind kind;
    int writable;
    int error;
    int eof;
    int pushback; /* -1 = none */
    size_t position;
    const unsigned char* preload_data;
    size_t preload_length;
    struct memfile* memfile;
};

static struct sagami_file g_stdin = {KIND_CONSOLE, 0, 0, 0, -1, 0, NULL, 0, NULL};
static struct sagami_file g_stdout = {KIND_CONSOLE, 1, 0, 0, -1, 0, NULL, 0, NULL};
static struct sagami_file g_stderr = {KIND_CONSOLE, 1, 0, 0, -1, 0, NULL, 0, NULL};
FILE* stdin = &g_stdin;
FILE* stdout = &g_stdout;
FILE* stderr = &g_stderr;

static const char* basename_of(const char* path) {
    const char* slash = strrchr(path, '/');
    const char* backslash = strrchr(path, '\\');
    const char* base = path;
    if (slash && slash + 1 > base) base = slash + 1;
    if (backslash && backslash + 1 > base) base = backslash + 1;
    return base;
}

static void copy_name(char* dest, const char* src) {
    size_t i = 0;
    for (; i + 1 < NAME_CAPACITY && src[i]; ++i) {
        dest[i] = src[i];
    }
    dest[i] = '\0';
}

/* Virtual directories (config/save dirs DOOM creates). Session-only,
 * like memfiles, but stat/access/chdir answer consistently. */
#define MAX_DIRS 16
static char g_dirs[MAX_DIRS][NAME_CAPACITY];
static int g_dir_count = 0;
static char g_cwd[NAME_CAPACITY] = "/";

static int is_virtual_dir(const char* path) {
    const char* base = basename_of(path);
    if (strcmp(path, "/") == 0 || strcmp(path, ".") == 0 ||
        strcmp(path, "./") == 0) {
        return 1;
    }
    for (int i = 0; i < g_dir_count; ++i) {
        if (strcasecmp(g_dirs[i], base) == 0) {
            return 1;
        }
    }
    return 0;
}

int sagami_shim_mkdir(const char* path) {
    if (is_virtual_dir(path)) {
        errno = EEXIST;
        return -1;
    }
    if (g_dir_count >= MAX_DIRS) {
        errno = ENOSPC;
        return -1;
    }
    copy_name(g_dirs[g_dir_count++], basename_of(path));
    return 0;
}

int sagami_shim_rmdir(const char* path) {
    const char* base = basename_of(path);
    for (int i = 0; i < g_dir_count; ++i) {
        if (strcasecmp(g_dirs[i], base) == 0) {
            g_dir_count--;
            copy_name(g_dirs[i], g_dirs[g_dir_count]);
            return 0;
        }
    }
    errno = ENOENT;
    return -1;
}

int sagami_shim_chdir(const char* path) {
    if (!is_virtual_dir(path)) {
        errno = ENOENT;
        return -1;
    }
    if (strcmp(path, "/") == 0 || strcmp(path, ".") == 0) {
        copy_name(g_cwd, "/");
    } else {
        g_cwd[0] = '/';
        copy_name(g_cwd + 1, basename_of(path));
    }
    return 0;
}

char* sagami_shim_getcwd(char* buffer, size_t size) {
    if (!buffer || size <= strlen(g_cwd)) {
        errno = ERANGE;
        return NULL;
    }
    strcpy(buffer, g_cwd);
    return buffer;
}

void sagami_libc_register_preload(const char* path, const void* data,
                                  size_t length) {
    if (g_preload_count >= MAX_PRELOADS) {
        return;
    }
    struct preload* slot = &g_preloads[g_preload_count++];
    copy_name(slot->path, path);
    slot->data = data;
    slot->length = length;
}

static struct preload* find_preload(const char* path) {
    for (int i = 0; i < g_preload_count; ++i) {
        if (strcmp(g_preloads[i].path, path) == 0 ||
            strcasecmp(basename_of(g_preloads[i].path),
                       basename_of(path)) == 0) {
            return &g_preloads[i];
        }
    }
    /* The platform registers the user-supplied IWAD as /doom.wad, but
     * DOOM also probes for doom.wad/doom2.wad/freedoom*.wad by name.
     * With a single preload, answer any .wad lookup with it. */
    if (g_preload_count == 1) {
        const char* base = basename_of(path);
        size_t len = strlen(base);
        if (len > 4 && strcasecmp(base + len - 4, ".wad") == 0) {
            return &g_preloads[0];
        }
    }
    return NULL;
}

static struct memfile* find_memfile(const char* path, int create) {
    const char* base = basename_of(path);
    struct memfile* empty = NULL;
    for (int i = 0; i < MAX_MEMFILES; ++i) {
        if (g_memfiles[i].used) {
            if (strcasecmp(g_memfiles[i].name, base) == 0) {
                return &g_memfiles[i];
            }
        } else if (!empty) {
            empty = &g_memfiles[i];
        }
    }
    if (create && empty) {
        empty->used = 1;
        copy_name(empty->name, base);
        empty->data = NULL;
        empty->length = 0;
        empty->capacity = 0;
        return empty;
    }
    return NULL;
}

void sagami_libc_register_memfile(const char* name, const void* data,
                                  size_t length) {
    struct memfile* memfile = find_memfile(name, 1);
    if (!memfile) {
        return;
    }
    unsigned char* copy = malloc(length ? length : 1);
    if (!copy) {
        return;
    }
    memcpy(copy, data, length);
    free(memfile->data);
    memfile->data = copy;
    memfile->length = length;
    memfile->capacity = length;
    memfile->dirty = 0;
}

void sagami_libc_flush_memfiles(void) {
    for (int i = 0; i < MAX_MEMFILES; ++i) {
        if (g_memfiles[i].used) {
            persist_memfile(&g_memfiles[i]);
        }
    }
}

int sagami_shim_access(const char* path) {
    if (is_virtual_dir(path) || find_preload(path) ||
        find_memfile(path, 0)) {
        return 0;
    }
    errno = ENOENT;
    return -1;
}

int sagami_shim_stat(const char* path, struct stat* out) {
    if (is_virtual_dir(path)) {
        out->st_mode = S_IFDIR | 0755;
        out->st_size = 0;
        return 0;
    }
    struct preload* preload = find_preload(path);
    if (preload) {
        out->st_mode = S_IFREG | 0444;
        out->st_size = (off_t)preload->length;
        return 0;
    }
    struct memfile* memfile = find_memfile(path, 0);
    if (memfile) {
        out->st_mode = S_IFREG | 0666;
        out->st_size = (off_t)memfile->length;
        return 0;
    }
    errno = ENOENT;
    return -1;
}

FILE* fopen(const char* path, const char* mode) {
    int write_mode = strchr(mode, 'w') != NULL;
    int append_mode = strchr(mode, 'a') != NULL;
    int plus_mode = strchr(mode, '+') != NULL;

    FILE* file = malloc(sizeof(*file));
    if (!file) {
        errno = ENOMEM;
        return NULL;
    }
    memset(file, 0, sizeof(*file));
    file->pushback = -1;
    file->writable = write_mode || append_mode || plus_mode;

    if (write_mode || append_mode) {
        struct memfile* memfile = find_memfile(path, 1);
        if (!memfile) {
            free(file);
            errno = ENFILE;
            return NULL;
        }
        if (write_mode) {
            memfile->length = 0;
            memfile->dirty = 1;
        }
        file->kind = KIND_MEMFILE;
        file->memfile = memfile;
        file->position = append_mode ? memfile->length : 0;
        return file;
    }

    struct memfile* memfile = find_memfile(path, 0);
    if (memfile) {
        file->kind = KIND_MEMFILE;
        file->memfile = memfile;
        return file;
    }
    struct preload* preload = find_preload(path);
    if (preload) {
        file->kind = KIND_PRELOAD;
        file->preload_data = preload->data;
        file->preload_length = preload->length;
        return file;
    }
    free(file);
    errno = ENOENT;
    return NULL;
}

int fclose(FILE* stream) {
    if (!stream || stream == stdin || stream == stdout || stream == stderr) {
        return 0;
    }
    if (stream->kind == KIND_MEMFILE && stream->writable) {
        persist_memfile(stream->memfile);
    }
    free(stream);
    return 0;
}

static size_t file_length(FILE* stream) {
    if (stream->kind == KIND_PRELOAD) return stream->preload_length;
    if (stream->kind == KIND_MEMFILE) return stream->memfile->length;
    return 0;
}

size_t fread(void* ptr, size_t size, size_t nmemb, FILE* stream) {
    if (!stream || size == 0 || nmemb == 0) {
        return 0;
    }
    size_t want = size * nmemb;
    size_t done = 0;
    unsigned char* out = ptr;
    if (stream->pushback >= 0 && want > 0) {
        out[done++] = (unsigned char)stream->pushback;
        stream->pushback = -1;
    }
    const unsigned char* data = NULL;
    size_t length = 0;
    if (stream->kind == KIND_PRELOAD) {
        data = stream->preload_data;
        length = stream->preload_length;
    } else if (stream->kind == KIND_MEMFILE) {
        data = stream->memfile->data;
        length = stream->memfile->length;
    }
    if (data && stream->position < length) {
        size_t available = length - stream->position;
        size_t take = want - done < available ? want - done : available;
        memcpy(out + done, data + stream->position, take);
        stream->position += take;
        done += take;
    }
    if (done < want) {
        stream->eof = 1;
    }
    return done / size;
}

size_t fwrite(const void* ptr, size_t size, size_t nmemb, FILE* stream) {
    if (!stream || size == 0 || nmemb == 0) {
        return 0;
    }
    size_t want = size * nmemb;
    if (stream->kind == KIND_CONSOLE) {
        sagami_console_write(ptr, want);
        return nmemb;
    }
    if (stream->kind != KIND_MEMFILE || !stream->writable) {
        stream->error = 1;
        errno = EBADF;
        return 0;
    }
    struct memfile* memfile = stream->memfile;
    size_t needed = stream->position + want;
    if (needed > memfile->capacity) {
        size_t capacity = memfile->capacity ? memfile->capacity : 4096;
        while (capacity < needed) {
            capacity *= 2;
        }
        unsigned char* grown = realloc(memfile->data, capacity);
        if (!grown) {
            stream->error = 1;
            errno = ENOMEM;
            return 0;
        }
        memfile->data = grown;
        memfile->capacity = capacity;
    }
    if (stream->position > memfile->length) {
        memset(memfile->data + memfile->length, 0,
               stream->position - memfile->length);
    }
    memcpy(memfile->data + stream->position, ptr, want);
    memfile->dirty = 1;
    stream->position = needed;
    if (needed > memfile->length) {
        memfile->length = needed;
    }
    return nmemb;
}

int fseek(FILE* stream, long offset, int whence) {
    if (!stream || stream->kind == KIND_CONSOLE) {
        errno = EINVAL;
        return -1;
    }
    long base = whence == SEEK_SET ? 0
                : whence == SEEK_CUR ? (long)stream->position
                                     : (long)file_length(stream);
    long target = base + offset;
    if (target < 0) {
        errno = EINVAL;
        return -1;
    }
    stream->position = (size_t)target;
    stream->eof = 0;
    stream->pushback = -1;
    return 0;
}

long ftell(FILE* stream) {
    if (!stream) {
        errno = EINVAL;
        return -1;
    }
    return (long)stream->position - (stream->pushback >= 0 ? 1 : 0);
}

int feof(FILE* stream) { return stream ? stream->eof : 0; }
int ferror(FILE* stream) { return stream ? stream->error : 0; }
void clearerr(FILE* stream) {
    if (stream) {
        stream->eof = 0;
        stream->error = 0;
    }
}
int fflush(FILE* stream) {
    if (!stream) {
        sagami_libc_flush_memfiles();
        return 0;
    }
    if (stream->kind == KIND_MEMFILE && stream->writable) {
        persist_memfile(stream->memfile);
    }
    return 0;
}

int remove(const char* path) {
    struct memfile* memfile = find_memfile(path, 0);
    if (!memfile) {
        errno = ENOENT;
        return -1;
    }
    free(memfile->data);
    memset(memfile, 0, sizeof(*memfile));
    return 0;
}

int rename(const char* old_path, const char* new_path) {
    struct memfile* memfile = find_memfile(old_path, 0);
    if (!memfile) {
        errno = ENOENT;
        return -1;
    }
    remove(new_path);
    copy_name(memfile->name, basename_of(new_path));
    return 0;
}

int fputc(int c, FILE* stream) {
    unsigned char byte = (unsigned char)c;
    return fwrite(&byte, 1, 1, stream) == 1 ? c : EOF;
}
int putc(int c, FILE* stream) { return fputc(c, stream); }
int putchar(int c) { return fputc(c, stdout); }

int fputs(const char* text, FILE* stream) {
    size_t length = strlen(text);
    return fwrite(text, 1, length, stream) == length ? 0 : EOF;
}

int puts(const char* text) {
    if (fputs(text, stdout) == EOF) {
        return EOF;
    }
    return putchar('\n');
}

int fgetc(FILE* stream) {
    unsigned char byte;
    return fread(&byte, 1, 1, stream) == 1 ? byte : EOF;
}
int getc(FILE* stream) { return fgetc(stream); }
int getchar(void) { return fgetc(stdin); }

int ungetc(int c, FILE* stream) {
    if (!stream || c == EOF || stream->pushback >= 0) {
        return EOF;
    }
    stream->pushback = c & 0xff;
    stream->eof = 0;
    return c;
}

int fgetpos(FILE* stream, fpos_t* position) {
    if (!stream || !position) {
        errno = EINVAL;
        return -1;
    }
    *position = ftell(stream);
    return 0;
}

int fsetpos(FILE* stream, const fpos_t* position) {
    if (!stream || !position) {
        errno = EINVAL;
        return -1;
    }
    return fseek(stream, (long)*position, SEEK_SET);
}

/* Memfiles and the console are unbuffered already, so buffering
 * requests are accepted and have nothing to change. */
int setvbuf(FILE* stream, char* buffer, int mode, size_t size) {
    (void)buffer;
    (void)size;
    if (!stream || (mode != _IOFBF && mode != _IOLBF && mode != _IONBF)) {
        errno = EINVAL;
        return -1;
    }
    return 0;
}

void setbuf(FILE* stream, char* buffer) {
    setvbuf(stream, buffer, buffer ? _IOFBF : _IONBF, BUFSIZ);
}

FILE* tmpfile(void) {
    static int counter = 0;
    char name[32];
    snprintf(name, sizeof(name), ".tmpfile%d", counter++);
    return fopen(name, "w+");
}

int fileno(FILE* stream) {
    if (stream == stdin) return 0;
    if (stream == stdout) return 1;
    if (stream == stderr) return 2;
    errno = EBADF;
    return -1;
}

char* fgets(char* buffer, int size, FILE* stream) {
    if (size <= 0) {
        return NULL;
    }
    int count = 0;
    while (count + 1 < size) {
        int c = fgetc(stream);
        if (c == EOF) {
            break;
        }
        buffer[count++] = (char)c;
        if (c == '\n') {
            break;
        }
    }
    if (count == 0) {
        return NULL;
    }
    buffer[count] = '\0';
    return buffer;
}

void perror(const char* text) {
    fprintf(stderr, "%s: %s\n", text ? text : "", strerror(errno));
}

/* ------------------------------------------------------------------ */
/* printf family                                                       */
/* ------------------------------------------------------------------ */

struct sink {
    char* buffer;   /* NULL when writing to a FILE */
    size_t capacity;
    size_t length;  /* would-be length, snprintf semantics */
    FILE* stream;
};

static void sink_putc(struct sink* sink, char c) {
    if (sink->buffer) {
        if (sink->length + 1 < sink->capacity) {
            sink->buffer[sink->length] = c;
        }
    } else {
        fputc(c, sink->stream);
    }
    ++sink->length;
}

static void sink_write(struct sink* sink, const char* text, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        sink_putc(sink, text[i]);
    }
}

static void sink_pad(struct sink* sink, char c, int count) {
    while (count-- > 0) {
        sink_putc(sink, c);
    }
}

struct format_spec {
    int left_justify;
    int zero_pad;
    int show_sign;
    int space_sign;
    int alternate;
    int width;
    int precision; /* -1 = unspecified */
    int length;    /* 0=int, 1=long, 2=long long, 3=size_t */
};

static void format_unsigned(struct sink* sink, unsigned long long value,
                            unsigned int base, int uppercase,
                            const struct format_spec* spec, char sign) {
    char digits[32];
    int count = 0;
    if (value == 0 && spec->precision != 0) {
        digits[count++] = '0';
    }
    while (value > 0) {
        unsigned int digit = (unsigned int)(value % base);
        digits[count++] = (char)(digit < 10 ? '0' + digit
                                            : (uppercase ? 'A' : 'a') +
                                                  (digit - 10));
        value /= base;
    }
    const char* prefix = "";
    int prefix_length = 0;
    if (spec->alternate && base == 16) {
        prefix = uppercase ? "0X" : "0x";
        prefix_length = 2;
    } else if (spec->alternate && base == 8) {
        prefix = "0";
        prefix_length = 1;
    }
    int zeros = spec->precision > count ? spec->precision - count : 0;
    int body = (sign ? 1 : 0) + prefix_length + zeros + count;
    int padding = spec->width > body ? spec->width - body : 0;
    if (!spec->left_justify && !(spec->zero_pad && spec->precision < 0)) {
        sink_pad(sink, ' ', padding);
        padding = 0;
    }
    if (sign) {
        sink_putc(sink, sign);
    }
    sink_write(sink, prefix, (size_t)prefix_length);
    if (!spec->left_justify && spec->zero_pad && spec->precision < 0) {
        sink_pad(sink, '0', padding);
        padding = 0;
    }
    sink_pad(sink, '0', zeros);
    while (count > 0) {
        sink_putc(sink, digits[--count]);
    }
    if (spec->left_justify) {
        sink_pad(sink, ' ', padding);
    }
}

static void format_double(struct sink* sink, double value,
                          const struct format_spec* spec) {
    int precision = spec->precision < 0 ? 6 : spec->precision;
    char sign = 0;
    if (value < 0) {
        sign = '-';
        value = -value;
    } else if (spec->show_sign) {
        sign = '+';
    } else if (spec->space_sign) {
        sign = ' ';
    }
    unsigned long long whole = (unsigned long long)value;
    double fraction = value - (double)whole;
    double rounding = 0.5;
    for (int i = 0; i < precision; ++i) {
        rounding /= 10;
    }
    fraction += rounding;
    if (fraction >= 1) {
        whole += 1;
        fraction -= 1;
    }
    char digits[32];
    int count = 0;
    if (whole == 0) {
        digits[count++] = '0';
    }
    while (whole > 0) {
        digits[count++] = (char)('0' + whole % 10);
        whole /= 10;
    }
    int body = (sign ? 1 : 0) + count + (precision > 0 ? 1 + precision : 0);
    int padding = spec->width > body ? spec->width - body : 0;
    if (!spec->left_justify && !spec->zero_pad) {
        sink_pad(sink, ' ', padding);
        padding = 0;
    }
    if (sign) {
        sink_putc(sink, sign);
    }
    if (!spec->left_justify && spec->zero_pad) {
        sink_pad(sink, '0', padding);
        padding = 0;
    }
    while (count > 0) {
        sink_putc(sink, digits[--count]);
    }
    if (precision > 0) {
        sink_putc(sink, '.');
        for (int i = 0; i < precision; ++i) {
            fraction *= 10;
            int digit = (int)fraction;
            if (digit > 9) digit = 9;
            sink_putc(sink, (char)('0' + digit));
            fraction -= digit;
        }
    }
    if (spec->left_justify) {
        sink_pad(sink, ' ', padding);
    }
}

static int format_into(struct sink* sink, const char* format, va_list args) {
    for (const char* p = format; *p; ++p) {
        if (*p != '%') {
            sink_putc(sink, *p);
            continue;
        }
        ++p;
        if (*p == '%') {
            sink_putc(sink, '%');
            continue;
        }
        struct format_spec spec = {0, 0, 0, 0, 0, 0, -1, 0};
        for (;; ++p) {
            if (*p == '-') spec.left_justify = 1;
            else if (*p == '0') spec.zero_pad = 1;
            else if (*p == '+') spec.show_sign = 1;
            else if (*p == ' ') spec.space_sign = 1;
            else if (*p == '#') spec.alternate = 1;
            else break;
        }
        if (*p == '*') {
            spec.width = va_arg(args, int);
            if (spec.width < 0) {
                spec.left_justify = 1;
                spec.width = -spec.width;
            }
            ++p;
        } else {
            while (isdigit((unsigned char)*p)) {
                spec.width = spec.width * 10 + (*p - '0');
                ++p;
            }
        }
        if (*p == '.') {
            ++p;
            spec.precision = 0;
            if (*p == '*') {
                spec.precision = va_arg(args, int);
                ++p;
            } else {
                while (isdigit((unsigned char)*p)) {
                    spec.precision = spec.precision * 10 + (*p - '0');
                    ++p;
                }
            }
        }
        if (*p == 'l') {
            spec.length = 1;
            ++p;
            if (*p == 'l') {
                spec.length = 2;
                ++p;
            }
        } else if (*p == 'z' || *p == 't') {
            spec.length = 3;
            ++p;
        } else if (*p == 'h') {
            ++p;
            if (*p == 'h') ++p;
        }
        char conversion = *p;
        if (!conversion) {
            break;
        }
        switch (conversion) {
        case 'd':
        case 'i': {
            long long value = spec.length == 2 ? va_arg(args, long long)
                              : spec.length == 1 ? va_arg(args, long)
                              : spec.length == 3 ? (long long)va_arg(args, size_t)
                                                 : va_arg(args, int);
            char sign = 0;
            unsigned long long magnitude;
            if (value < 0) {
                sign = '-';
                magnitude = (unsigned long long)(-value);
            } else {
                magnitude = (unsigned long long)value;
                if (spec.show_sign) sign = '+';
                else if (spec.space_sign) sign = ' ';
            }
            format_unsigned(sink, magnitude, 10, 0, &spec, sign);
            break;
        }
        case 'u':
        case 'x':
        case 'X':
        case 'o': {
            unsigned long long value =
                spec.length == 2 ? va_arg(args, unsigned long long)
                : spec.length == 1 ? va_arg(args, unsigned long)
                : spec.length == 3 ? va_arg(args, size_t)
                                   : va_arg(args, unsigned int);
            unsigned int base = conversion == 'u' ? 10
                                : conversion == 'o' ? 8 : 16;
            format_unsigned(sink, value, base, conversion == 'X', &spec, 0);
            break;
        }
        case 'p': {
            void* ptr = va_arg(args, void*);
            spec.alternate = 1;
            format_unsigned(sink, (unsigned long long)(uintptr_t)ptr, 16, 0,
                            &spec, 0);
            break;
        }
        case 'c': {
            int padding = spec.width > 1 ? spec.width - 1 : 0;
            if (!spec.left_justify) sink_pad(sink, ' ', padding);
            sink_putc(sink, (char)va_arg(args, int));
            if (spec.left_justify) sink_pad(sink, ' ', padding);
            break;
        }
        case 's': {
            const char* text = va_arg(args, const char*);
            if (!text) {
                text = "(null)";
            }
            size_t length = strlen(text);
            if (spec.precision >= 0 && length > (size_t)spec.precision) {
                length = (size_t)spec.precision;
            }
            int padding = spec.width > (int)length
                              ? spec.width - (int)length : 0;
            if (!spec.left_justify) sink_pad(sink, ' ', padding);
            sink_write(sink, text, length);
            if (spec.left_justify) sink_pad(sink, ' ', padding);
            break;
        }
        case 'f':
        case 'F':
            format_double(sink, va_arg(args, double), &spec);
            break;
        case 'e':
        case 'E':
        case 'g':
        case 'G':
            /* Not used by doomgeneric in this configuration; %f shape. */
            format_double(sink, va_arg(args, double), &spec);
            break;
        case 'n': {
            int* out = va_arg(args, int*);
            if (out) *out = (int)sink->length;
            break;
        }
        default:
            sink_putc(sink, '%');
            sink_putc(sink, conversion);
            break;
        }
    }
    return (int)sink->length;
}

int vsnprintf(char* buffer, size_t size, const char* format, va_list args) {
    struct sink sink = {buffer, size, 0, NULL};
    int result = format_into(&sink, format, args);
    if (buffer && size > 0) {
        size_t end = sink.length < size ? sink.length : size - 1;
        buffer[end] = '\0';
    }
    return result;
}

int snprintf(char* buffer, size_t size, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = vsnprintf(buffer, size, format, args);
    va_end(args);
    return result;
}

int vsprintf(char* buffer, const char* format, va_list args) {
    return vsnprintf(buffer, (size_t)-1, format, args);
}

int sprintf(char* buffer, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = vsprintf(buffer, format, args);
    va_end(args);
    return result;
}

int vfprintf(FILE* stream, const char* format, va_list args) {
    struct sink sink = {NULL, 0, 0, stream};
    return format_into(&sink, format, args);
}

int fprintf(FILE* stream, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = vfprintf(stream, format, args);
    va_end(args);
    return result;
}

int vprintf(const char* format, va_list args) {
    return vfprintf(stdout, format, args);
}

int printf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = vprintf(format, args);
    va_end(args);
    return result;
}

/* ------------------------------------------------------------------ */
/* scanf family (subset: %d %i %u %x %o %s %c %f %[...] %% )           */
/* ------------------------------------------------------------------ */

struct scanner {
    const char* text; /* sscanf source, or NULL for FILE source */
    FILE* stream;
    int pending;      /* one-char pushback, -2 = none */
};

static int scanner_getc(struct scanner* scanner) {
    if (scanner->pending != -2) {
        int c = scanner->pending;
        scanner->pending = -2;
        return c;
    }
    if (scanner->text) {
        if (!*scanner->text) {
            return EOF;
        }
        return (unsigned char)*scanner->text++;
    }
    return fgetc(scanner->stream);
}

static void scanner_ungetc(struct scanner* scanner, int c) {
    scanner->pending = c;
}

static int scan_into(struct scanner* scanner, const char* format,
                     va_list args) {
    int assigned = 0;
    const char* p = format;
    while (*p) {
        if (isspace((unsigned char)*p)) {
            int c;
            do {
                c = scanner_getc(scanner);
            } while (c != EOF && isspace(c));
            scanner_ungetc(scanner, c);
            while (isspace((unsigned char)*p)) {
                ++p;
            }
            continue;
        }
        if (*p != '%') {
            int c = scanner_getc(scanner);
            if (c != *p) {
                scanner_ungetc(scanner, c);
                return assigned ? assigned : (c == EOF ? EOF : 0);
            }
            ++p;
            continue;
        }
        ++p;
        if (*p == '%') {
            int c = scanner_getc(scanner);
            if (c != '%') {
                scanner_ungetc(scanner, c);
                return assigned;
            }
            ++p;
            continue;
        }
        int suppress = 0;
        if (*p == '*') {
            suppress = 1;
            ++p;
        }
        int width = -1;
        if (isdigit((unsigned char)*p)) {
            width = 0;
            while (isdigit((unsigned char)*p)) {
                width = width * 10 + (*p - '0');
                ++p;
            }
        }
        int length = 0; /* 1=long, 2=long long */
        if (*p == 'l') {
            length = 1;
            ++p;
            if (*p == 'l') {
                length = 2;
                ++p;
            }
        } else if (*p == 'h') {
            ++p;
            if (*p == 'h') ++p;
        }
        char conversion = *p;
        if (!conversion) {
            break;
        }
        ++p;

        if (conversion == 'c') {
            int count = width < 0 ? 1 : width;
            char* out = suppress ? NULL : va_arg(args, char*);
            int got = 0;
            while (got < count) {
                int c = scanner_getc(scanner);
                if (c == EOF) break;
                if (out) out[got] = (char)c;
                ++got;
            }
            if (got == 0) {
                return assigned ? assigned : EOF;
            }
            if (!suppress) ++assigned;
            continue;
        }

        /* All other conversions skip leading whitespace. */
        int c;
        do {
            c = scanner_getc(scanner);
        } while (c != EOF && isspace(c));
        if (c == EOF) {
            return assigned ? assigned : EOF;
        }
        scanner_ungetc(scanner, c);

        if (conversion == 's' || conversion == '[') {
            int negate = 0;
            char set[128] = {0};
            if (conversion == '[') {
                if (*p == '^') {
                    negate = 1;
                    ++p;
                }
                int first = 1;
                while (*p && (*p != ']' || first)) {
                    first = 0;
                    if (p[1] == '-' && p[2] && p[2] != ']') {
                        for (int ch = (unsigned char)p[0];
                             ch <= (unsigned char)p[2]; ++ch) {
                            set[ch & 127] = 1;
                        }
                        p += 3;
                    } else {
                        set[(unsigned char)*p & 127] = 1;
                        ++p;
                    }
                }
                if (*p == ']') ++p;
            }
            char* out = suppress ? NULL : va_arg(args, char*);
            int count = 0;
            for (;;) {
                if (width >= 0 && count >= width) break;
                c = scanner_getc(scanner);
                if (c == EOF) break;
                int match = conversion == 's'
                                ? !isspace(c)
                                : (set[c & 127] != 0) != negate;
                if (!match) {
                    scanner_ungetc(scanner, c);
                    break;
                }
                if (out) out[count] = (char)c;
                ++count;
            }
            if (count == 0) {
                return assigned;
            }
            if (out) out[count] = '\0';
            if (!suppress) ++assigned;
            continue;
        }

        /* Numeric conversions: collect a token, then convert. */
        char token[64];
        int count = 0;
        int limit = width >= 0 && width < 63 ? width : 63;
        while (count < limit) {
            c = scanner_getc(scanner);
            if (c == EOF) break;
            int ok = isalnum(c) || c == '+' || c == '-' || c == '.';
            if (!ok || (count > 0 && (c == '+' || c == '-'))) {
                scanner_ungetc(scanner, c);
                break;
            }
            token[count++] = (char)c;
        }
        if (count == 0) {
            return assigned;
        }
        token[count] = '\0';
        char* end = NULL;
        if (conversion == 'f' || conversion == 'e' || conversion == 'g') {
            double value = strtod(token, &end);
            if (end == token) return assigned;
            if (!suppress) {
                if (length) {
                    *va_arg(args, double*) = value;
                } else {
                    *va_arg(args, float*) = (float)value;
                }
                ++assigned;
            }
            continue;
        }
        int base = conversion == 'x' || conversion == 'X' ? 16
                   : conversion == 'o' ? 8
                   : conversion == 'i' ? 0 : 10;
        long long value = strtol(token, &end, base);
        if (end == token) {
            return assigned;
        }
        if (!suppress) {
            if (conversion == 'u' || conversion == 'x' ||
                conversion == 'X' || conversion == 'o') {
                if (length == 2) *va_arg(args, unsigned long long*) =
                    (unsigned long long)value;
                else if (length == 1) *va_arg(args, unsigned long*) =
                    (unsigned long)value;
                else *va_arg(args, unsigned int*) = (unsigned int)value;
            } else {
                if (length == 2) *va_arg(args, long long*) = value;
                else if (length == 1) *va_arg(args, long*) = (long)value;
                else *va_arg(args, int*) = (int)value;
            }
            ++assigned;
        }
    }
    return assigned;
}

int sscanf(const char* buffer, const char* format, ...) {
    struct scanner scanner = {buffer, NULL, -2};
    va_list args;
    va_start(args, format);
    int result = scan_into(&scanner, format, args);
    va_end(args);
    return result;
}

int fscanf(FILE* stream, const char* format, ...) {
    struct scanner scanner = {NULL, stream, -2};
    va_list args;
    va_start(args, format);
    int result = scan_into(&scanner, format, args);
    va_end(args);
    if (scanner.pending >= 0 && stream) {
        stream->pushback = scanner.pending;
    }
    return result;
}
