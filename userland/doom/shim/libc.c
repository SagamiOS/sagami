/* Minimal freestanding libc shim for doomgeneric on SagamiOS.
 *
 * This is deliberately small: only what doomgeneric (with FEATURE_SOUND
 * and FEATURE_MULTIPLAYER disabled, as upstream defaults) references.
 * It is not a general-purpose libc and makes no POSIX promises.
 *
 * Memory: one static arena in .bss. The user window is 66 MiB total
 * (1 GiB..1 GiB+66 MiB); the arena must leave room for the ELF image
 * itself plus the display backbuffer mapping. 40 MiB holds a preloaded
 * Freedoom IWAD (~28 MiB) plus DOOM's 6 MiB zone heap and the
 * 640x400x4 screen buffer, with margin. See ../README.md for the
 * budget table.
 */
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "sagami_libc.h"
#include "sagami_syscalls.h"

int errno = 0;

/* ------------------------------------------------------------------ */
/* Console / exit                                                      */
/* ------------------------------------------------------------------ */

void sagami_console_write(const char* text, size_t length) {
    while (length > 0) {
        int chunk = length > 4096 ? 4096 : (int)length;
        int written = sagami_write(1, text, chunk);
        if (written <= 0) {
            return;
        }
        text += written;
        length -= (size_t)written;
    }
}

__attribute__((weak)) uint32_t sagami_platform_ticks_ms(void) { return 0; }

void _exit(int status) {
    sagami_syscall3(1, status, 0, 0);
    for (;;) {
    }
}

#define MAX_ATEXIT 32
static void (*g_atexit[MAX_ATEXIT])(void);
static int g_atexit_count = 0;

int atexit(void (*func)(void)) {
    if (!func || g_atexit_count >= MAX_ATEXIT) {
        return -1;
    }
    g_atexit[g_atexit_count++] = func;
    return 0;
}

void exit(int status) {
    while (g_atexit_count > 0) {
        g_atexit[--g_atexit_count]();
    }
    _exit(status);
}

void abort(void) {
    sagami_console_write("abort\n", 6);
    exit(134);
}

void sagami_assert_fail(const char* condition, const char* file, int line) {
    fprintf(stderr, "assert failed: %s (%s:%d)\n", condition, file, line);
    abort();
}

/* No asynchronous signals exist here; handlers are stored so that
 * raise() can dispatch synchronously and signal() round-trips. */
#define MAX_SIGNALS 32
static sighandler_t g_signal_handlers[MAX_SIGNALS];

sighandler_t signal(int signum, sighandler_t handler) {
    if (signum < 0 || signum >= MAX_SIGNALS) {
        errno = EINVAL;
        return SIG_ERR;
    }
    sighandler_t previous = g_signal_handlers[signum];
    g_signal_handlers[signum] = handler;
    return previous;
}

int raise(int signum) {
    if (signum < 0 || signum >= MAX_SIGNALS) {
        errno = EINVAL;
        return -1;
    }
    sighandler_t handler = g_signal_handlers[signum];
    if (handler == SIG_IGN) {
        return 0;
    }
    if (handler != SIG_DFL) {
        handler(signum);
        return 0;
    }
    if (signum == SIGABRT || signum == SIGILL || signum == SIGSEGV ||
        signum == SIGFPE || signum == SIGTERM || signum == SIGINT) {
        abort();
    }
    return 0;
}

/* Small environment table. Nothing is inherited from the kernel;
 * setenv() is how the platform layer can pass values to DOOM. */
#define MAX_ENV 16
static struct {
    char* name;
    char* value;
} g_env[MAX_ENV];

char* getenv(const char* name) {
    if (!name) {
        return NULL;
    }
    for (int i = 0; i < MAX_ENV; ++i) {
        if (g_env[i].name && strcmp(g_env[i].name, name) == 0) {
            return g_env[i].value;
        }
    }
    return NULL;
}

int setenv(const char* name, const char* value, int overwrite) {
    if (!name || !*name || strchr(name, '=') || !value) {
        errno = EINVAL;
        return -1;
    }
    int empty = -1;
    for (int i = 0; i < MAX_ENV; ++i) {
        if (g_env[i].name && strcmp(g_env[i].name, name) == 0) {
            if (!overwrite) {
                return 0;
            }
            char* copy = strdup(value);
            if (!copy) {
                errno = ENOMEM;
                return -1;
            }
            free(g_env[i].value);
            g_env[i].value = copy;
            return 0;
        }
        if (!g_env[i].name && empty < 0) {
            empty = i;
        }
    }
    if (empty < 0) {
        errno = ENOMEM;
        return -1;
    }
    g_env[empty].name = strdup(name);
    g_env[empty].value = strdup(value);
    if (!g_env[empty].name || !g_env[empty].value) {
        free(g_env[empty].name);
        free(g_env[empty].value);
        g_env[empty].name = NULL;
        g_env[empty].value = NULL;
        errno = ENOMEM;
        return -1;
    }
    return 0;
}

int unsetenv(const char* name) {
    if (!name || !*name || strchr(name, '=')) {
        errno = EINVAL;
        return -1;
    }
    for (int i = 0; i < MAX_ENV; ++i) {
        if (g_env[i].name && strcmp(g_env[i].name, name) == 0) {
            free(g_env[i].name);
            free(g_env[i].value);
            g_env[i].name = NULL;
            g_env[i].value = NULL;
        }
    }
    return 0;
}

int system(const char* command) {
    (void)command;
    return -1;
}

int gettimeofday(struct timeval* tv, struct timezone* tz) {
    (void)tz;
    if (tv) {
        uint32_t ms = sagami_platform_ticks_ms();
        tv->tv_sec = (long)(ms / 1000u);
        tv->tv_usec = (long)((ms % 1000u) * 1000u);
    }
    return 0;
}

unsigned int sleep(unsigned int seconds) {
    sagami_sleep((int)(seconds * 1000u));
    return 0;
}

int usleep(unsigned int microseconds) {
    sagami_sleep((int)(microseconds / 1000u));
    return 0;
}

/* ------------------------------------------------------------------ */
/* malloc: first-fit over a static arena, linear block list            */
/* ------------------------------------------------------------------ */

#define SAGAMI_HEAP_SIZE (40u * 1024u * 1024u)

static unsigned char g_heap[SAGAMI_HEAP_SIZE] __attribute__((aligned(16)));
static int g_heap_ready = 0;

typedef struct block {
    size_t size; /* payload size, multiple of 16 */
    size_t used;
} block_t; /* 16 bytes on x86_64 */

static void heap_init(void) {
    block_t* first = (block_t*)g_heap;
    first->size = SAGAMI_HEAP_SIZE - sizeof(block_t);
    first->used = 0;
    g_heap_ready = 1;
}

static block_t* block_next(block_t* block) {
    unsigned char* next = (unsigned char*)block + sizeof(block_t) + block->size;
    if (next >= g_heap + SAGAMI_HEAP_SIZE) {
        return NULL;
    }
    return (block_t*)next;
}

void* malloc(size_t size) {
    if (!g_heap_ready) {
        heap_init();
    }
    if (size == 0) {
        size = 16;
    }
    size = (size + 15u) & ~(size_t)15u;
    for (block_t* block = (block_t*)g_heap; block; block = block_next(block)) {
        if (block->used || block->size < size) {
            continue;
        }
        if (block->size >= size + sizeof(block_t) + 16u) {
            block_t* rest = (block_t*)((unsigned char*)block +
                                       sizeof(block_t) + size);
            rest->size = block->size - size - sizeof(block_t);
            rest->used = 0;
            block->size = size;
        }
        block->used = 1;
        return (unsigned char*)block + sizeof(block_t);
    }
    errno = ENOMEM;
    return NULL;
}

void free(void* ptr) {
    if (!ptr) {
        return;
    }
    block_t* block = (block_t*)((unsigned char*)ptr - sizeof(block_t));
    block->used = 0;
    /* Coalesce adjacent free blocks in one pass. */
    for (block_t* cur = (block_t*)g_heap; cur;) {
        block_t* next = block_next(cur);
        if (!cur->used && next && !next->used) {
            cur->size += sizeof(block_t) + next->size;
            continue; /* retry same block against its new neighbour */
        }
        cur = next;
    }
}

void* calloc(size_t nmemb, size_t size) {
    if (size != 0 && nmemb > (size_t)-1 / size) {
        errno = ENOMEM;
        return NULL;
    }
    void* ptr = malloc(nmemb * size);
    if (ptr) {
        memset(ptr, 0, nmemb * size);
    }
    return ptr;
}

void* realloc(void* ptr, size_t size) {
    if (!ptr) {
        return malloc(size);
    }
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    block_t* block = (block_t*)((unsigned char*)ptr - sizeof(block_t));
    if (block->size >= size) {
        return ptr;
    }
    void* next = malloc(size);
    if (!next) {
        return NULL;
    }
    memcpy(next, ptr, block->size);
    free(ptr);
    return next;
}

/* ------------------------------------------------------------------ */
/* string.h / ctype.h                                                  */
/* ------------------------------------------------------------------ */

void* memcpy(void* dest, const void* src, size_t n) {
    unsigned char* d = dest;
    const unsigned char* s = src;
    for (size_t i = 0; i < n; ++i) {
        d[i] = s[i];
    }
    return dest;
}

void* memmove(void* dest, const void* src, size_t n) {
    unsigned char* d = dest;
    const unsigned char* s = src;
    if (d < s) {
        for (size_t i = 0; i < n; ++i) {
            d[i] = s[i];
        }
    } else {
        for (size_t i = n; i > 0; --i) {
            d[i - 1] = s[i - 1];
        }
    }
    return dest;
}

void* memset(void* dest, int value, size_t n) {
    unsigned char* d = dest;
    for (size_t i = 0; i < n; ++i) {
        d[i] = (unsigned char)value;
    }
    return dest;
}

int memcmp(const void* a, const void* b, size_t n) {
    const unsigned char* x = a;
    const unsigned char* y = b;
    for (size_t i = 0; i < n; ++i) {
        if (x[i] != y[i]) {
            return x[i] < y[i] ? -1 : 1;
        }
    }
    return 0;
}

void* memchr(const void* ptr, int value, size_t n) {
    const unsigned char* p = ptr;
    for (size_t i = 0; i < n; ++i) {
        if (p[i] == (unsigned char)value) {
            return (void*)(p + i);
        }
    }
    return NULL;
}

size_t strlen(const char* text) {
    size_t n = 0;
    while (text[n]) {
        ++n;
    }
    return n;
}

char* strcpy(char* dest, const char* src) {
    size_t i = 0;
    while (src[i]) {
        dest[i] = src[i];
        ++i;
    }
    dest[i] = '\0';
    return dest;
}

char* strncpy(char* dest, const char* src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; ++i) {
        dest[i] = src[i];
    }
    for (; i < n; ++i) {
        dest[i] = '\0';
    }
    return dest;
}

char* strcat(char* dest, const char* src) {
    strcpy(dest + strlen(dest), src);
    return dest;
}

char* strncat(char* dest, const char* src, size_t n) {
    size_t len = strlen(dest);
    size_t i = 0;
    for (; i < n && src[i]; ++i) {
        dest[len + i] = src[i];
    }
    dest[len + i] = '\0';
    return dest;
}

int strcmp(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return (unsigned char)*a < (unsigned char)*b ? -1
           : (unsigned char)*a > (unsigned char)*b ? 1 : 0;
}

int strncmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i] || !a[i]) {
            return (unsigned char)a[i] < (unsigned char)b[i] ? -1
                   : (unsigned char)a[i] > (unsigned char)b[i] ? 1 : 0;
        }
    }
    return 0;
}

int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' ||
           c == '\f';
}
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isprint(int c) { return c >= 0x20 && c < 0x7f; }
int iscntrl(int c) { return (c >= 0 && c < 0x20) || c == 0x7f; }
int ispunct(int c) { return isprint(c) && !isalnum(c) && c != ' '; }
int isxdigit(int c) {
    return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
int isgraph(int c) { return c > 0x20 && c < 0x7f; }
int isblank(int c) { return c == ' ' || c == '\t'; }
int toupper(int c) { return islower(c) ? c - 'a' + 'A' : c; }
int tolower(int c) { return isupper(c) ? c - 'A' + 'a' : c; }

int strcasecmp(const char* a, const char* b) {
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        ++a;
        ++b;
    }
    int x = tolower((unsigned char)*a);
    int y = tolower((unsigned char)*b);
    return x < y ? -1 : x > y ? 1 : 0;
}

int strncasecmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        int x = tolower((unsigned char)a[i]);
        int y = tolower((unsigned char)b[i]);
        if (x != y || !a[i]) {
            return x < y ? -1 : x > y ? 1 : 0;
        }
    }
    return 0;
}

char* strchr(const char* text, int c) {
    for (;; ++text) {
        if (*text == (char)c) {
            return (char*)text;
        }
        if (!*text) {
            return NULL;
        }
    }
}

char* strrchr(const char* text, int c) {
    const char* found = NULL;
    for (;; ++text) {
        if (*text == (char)c) {
            found = text;
        }
        if (!*text) {
            return (char*)found;
        }
    }
}

char* strstr(const char* haystack, const char* needle) {
    if (!*needle) {
        return (char*)haystack;
    }
    size_t n = strlen(needle);
    for (; *haystack; ++haystack) {
        if (strncmp(haystack, needle, n) == 0) {
            return (char*)haystack;
        }
    }
    return NULL;
}

char* strdup(const char* text) {
    size_t n = strlen(text) + 1;
    char* copy = malloc(n);
    if (copy) {
        memcpy(copy, text, n);
    }
    return copy;
}

char* strndup(const char* text, size_t n) {
    size_t len = 0;
    while (len < n && text[len]) {
        ++len;
    }
    char* copy = malloc(len + 1);
    if (copy) {
        memcpy(copy, text, len);
        copy[len] = '\0';
    }
    return copy;
}

size_t strspn(const char* text, const char* accept) {
    size_t n = 0;
    while (text[n] && strchr(accept, text[n])) {
        ++n;
    }
    return n;
}

size_t strcspn(const char* text, const char* reject) {
    size_t n = 0;
    while (text[n] && !strchr(reject, text[n])) {
        ++n;
    }
    return n;
}

char* strtok_r(char* text, const char* delimiters, char** saveptr) {
    char* saved = text ? text : *saveptr;
    if (!saved) {
        return NULL;
    }
    saved += strspn(saved, delimiters);
    if (!*saved) {
        *saveptr = NULL;
        return NULL;
    }
    char* token = saved;
    saved += strcspn(saved, delimiters);
    if (*saved) {
        *saved++ = '\0';
        *saveptr = saved;
    } else {
        *saveptr = NULL;
    }
    return token;
}

char* strtok(char* text, const char* delimiters) {
    static char* saved = NULL;
    return strtok_r(text, delimiters, &saved);
}

char* strpbrk(const char* text, const char* accept) {
    for (; *text; ++text) {
        if (strchr(accept, *text)) {
            return (char*)text;
        }
    }
    return NULL;
}

void* memmem(const void* haystack, size_t haystack_length,
             const void* needle, size_t needle_length) {
    const unsigned char* hay = haystack;
    if (needle_length == 0) {
        return (void*)haystack;
    }
    if (needle_length > haystack_length) {
        return NULL;
    }
    for (size_t i = 0; i + needle_length <= haystack_length; ++i) {
        if (memcmp(hay + i, needle, needle_length) == 0) {
            return (void*)(hay + i);
        }
    }
    return NULL;
}

char* strerror(int error_number) {
    switch (error_number) {
    case 0: return "Success";
    case EPERM: return "Operation not permitted";
    case ENOENT: return "No such file or directory";
    case EIO: return "Input/output error";
    case EBADF: return "Bad file descriptor";
    case EAGAIN: return "Resource temporarily unavailable";
    case ENOMEM: return "Cannot allocate memory";
    case EACCES: return "Permission denied";
    case EFAULT: return "Bad address";
    case EEXIST: return "File exists";
    case ENODEV: return "No such device";
    case ENOTDIR: return "Not a directory";
    case EISDIR: return "Is a directory";
    case EINVAL: return "Invalid argument";
    case ENFILE: return "Too many open files in system";
    case EMFILE: return "Too many open files";
    case ENOSPC: return "No space left on device";
    case ERANGE: return "Numerical result out of range";
    case ENOSYS: return "Function not implemented";
    default: return "Unknown error";
    }
}

/* ------------------------------------------------------------------ */
/* stdlib misc                                                         */
/* ------------------------------------------------------------------ */

int abs(int value) { return value < 0 ? -value : value; }
long labs(long value) { return value < 0 ? -value : value; }
long long llabs(long long value) { return value < 0 ? -value : value; }

div_t div(int numerator, int denominator) {
    div_t result = {numerator / denominator, numerator % denominator};
    return result;
}
ldiv_t ldiv(long numerator, long denominator) {
    ldiv_t result = {numerator / denominator, numerator % denominator};
    return result;
}
lldiv_t lldiv(long long numerator, long long denominator) {
    lldiv_t result = {numerator / denominator, numerator % denominator};
    return result;
}

void* bsearch(const void* key, const void* base, size_t nmemb, size_t size,
              int (*compare)(const void*, const void*)) {
    const unsigned char* array = base;
    size_t low = 0;
    size_t high = nmemb;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        int order = compare(key, array + mid * size);
        if (order == 0) {
            return (void*)(array + mid * size);
        }
        if (order < 0) {
            high = mid;
        } else {
            low = mid + 1;
        }
    }
    return NULL;
}

static int digit_value(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return -1;
}

long strtol(const char* text, char** endptr, int base) {
    const char* p = text;
    while (isspace((unsigned char)*p)) {
        ++p;
    }
    int negative = 0;
    if (*p == '+' || *p == '-') {
        negative = *p == '-';
        ++p;
    }
    if ((base == 0 || base == 16) && p[0] == '0' &&
        (p[1] == 'x' || p[1] == 'X')) {
        base = 16;
        p += 2;
    } else if (base == 0) {
        base = p[0] == '0' ? 8 : 10;
    }
    long value = 0;
    int any = 0;
    for (;;) {
        int digit = digit_value((unsigned char)*p);
        if (digit < 0 || digit >= base) {
            break;
        }
        value = value * base + digit;
        ++p;
        any = 1;
    }
    if (endptr) {
        *endptr = (char*)(any ? p : text);
    }
    return negative ? -value : value;
}

unsigned long strtoul(const char* text, char** endptr, int base) {
    return (unsigned long)strtol(text, endptr, base);
}

long long strtoll(const char* text, char** endptr, int base) {
    return (long long)strtol(text, endptr, base);
}

unsigned long long strtoull(const char* text, char** endptr, int base) {
    return (unsigned long long)strtol(text, endptr, base);
}

int atoi(const char* text) { return (int)strtol(text, NULL, 10); }

double strtod(const char* text, char** endptr) {
    const char* p = text;
    while (isspace((unsigned char)*p)) {
        ++p;
    }
    int negative = 0;
    if (*p == '+' || *p == '-') {
        negative = *p == '-';
        ++p;
    }
    double value = 0;
    int any = 0;
    while (isdigit((unsigned char)*p)) {
        value = value * 10 + (*p - '0');
        ++p;
        any = 1;
    }
    if (*p == '.') {
        ++p;
        double scale = 0.1;
        while (isdigit((unsigned char)*p)) {
            value += (*p - '0') * scale;
            scale *= 0.1;
            ++p;
            any = 1;
        }
    }
    if (any && (*p == 'e' || *p == 'E')) {
        const char* save = p;
        ++p;
        int exp_negative = 0;
        if (*p == '+' || *p == '-') {
            exp_negative = *p == '-';
            ++p;
        }
        if (isdigit((unsigned char)*p)) {
            int exponent = 0;
            while (isdigit((unsigned char)*p)) {
                exponent = exponent * 10 + (*p - '0');
                ++p;
            }
            while (exponent-- > 0) {
                value = exp_negative ? value / 10 : value * 10;
            }
        } else {
            p = save;
        }
    }
    if (endptr) {
        *endptr = (char*)(any ? p : text);
    }
    return negative ? -value : value;
}

double atof(const char* text) { return strtod(text, NULL); }

static unsigned int g_rand_state = 1;
int rand(void) {
    g_rand_state = g_rand_state * 1103515245u + 12345u;
    return (int)((g_rand_state >> 16) & 0x7fffu);
}
void srand(unsigned int seed) { g_rand_state = seed ? seed : 1; }

void qsort(void* base, size_t nmemb, size_t size,
           int (*compare)(const void*, const void*)) {
    /* Insertion sort: DOOM sorts small tables only. */
    unsigned char* array = base;
    unsigned char tmp[256];
    if (size > sizeof(tmp)) {
        return;
    }
    for (size_t i = 1; i < nmemb; ++i) {
        memcpy(tmp, array + i * size, size);
        size_t j = i;
        while (j > 0 && compare(array + (j - 1) * size, tmp) > 0) {
            memcpy(array + j * size, array + (j - 1) * size, size);
            --j;
        }
        memcpy(array + j * size, tmp, size);
    }
}

/* ------------------------------------------------------------------ */
/* math: enough for DOOM's startup table generation (sin/cos/tan/atan) */
/* ------------------------------------------------------------------ */

#define SAGAMI_PI 3.14159265358979323846

double fabs(double value) { return value < 0 ? -value : value; }

double floor(double value) {
    long long whole = (long long)value;
    if ((double)whole > value) {
        whole -= 1;
    }
    return (double)whole;
}

double ceil(double value) {
    long long whole = (long long)value;
    if ((double)whole < value) {
        whole += 1;
    }
    return (double)whole;
}

double fmod(double x, double y) {
    if (y == 0) {
        return 0;
    }
    double quotient = x / y;
    long long whole = (long long)quotient;
    return x - (double)whole * y;
}

double sqrt(double value) {
    if (value <= 0) {
        return 0;
    }
    double guess = value > 1 ? value : 1;
    for (int i = 0; i < 60; ++i) {
        guess = 0.5 * (guess + value / guess);
    }
    return guess;
}

static double reduce_angle(double value) {
    double turns = floor(value / (2 * SAGAMI_PI) + 0.5);
    return value - turns * 2 * SAGAMI_PI;
}

double sin(double value) {
    double x = reduce_angle(value);
    double term = x;
    double sum = x;
    for (int n = 1; n <= 10; ++n) {
        term *= -x * x / ((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}

double cos(double value) {
    double x = reduce_angle(value);
    double term = 1;
    double sum = 1;
    for (int n = 1; n <= 10; ++n) {
        term *= -x * x / ((2 * n - 1) * (2 * n));
        sum += term;
    }
    return sum;
}

double tan(double value) {
    double c = cos(value);
    return c == 0 ? 0 : sin(value) / c;
}

double atan(double value) {
    int negative = value < 0;
    double x = fabs(value);
    int invert = 0;
    if (x > 1) {
        x = 1 / x;
        invert = 1;
    }
    /* Halve the angle twice: atan(x) = 2*atan(x/(1+sqrt(1+x^2))). */
    int halvings = 0;
    while (x > 0.25) {
        x = x / (1 + sqrt(1 + x * x));
        ++halvings;
    }
    double term = x;
    double sum = x;
    for (int n = 1; n <= 12; ++n) {
        term *= -x * x;
        sum += term / (2 * n + 1);
    }
    while (halvings-- > 0) {
        sum *= 2;
    }
    if (invert) {
        sum = SAGAMI_PI / 2 - sum;
    }
    return negative ? -sum : sum;
}

double atan2(double y, double x) {
    if (x > 0) return atan(y / x);
    if (x < 0) return y >= 0 ? atan(y / x) + SAGAMI_PI
                             : atan(y / x) - SAGAMI_PI;
    if (y > 0) return SAGAMI_PI / 2;
    if (y < 0) return -SAGAMI_PI / 2;
    return 0;
}

double log(double value) {
    if (value <= 0) {
        errno = ERANGE;
        return value == 0 ? -1e308 : 0;
    }
    /* Reduce to [sqrt(1/2), sqrt(2)) by powers of two, then use the
     * atanh series log(x) = 2 * atanh((x-1)/(x+1)). */
    int exponent = 0;
    while (value >= 1.4142135623730951) {
        value /= 2;
        exponent++;
    }
    while (value < 0.7071067811865476) {
        value *= 2;
        exponent--;
    }
    double z = (value - 1) / (value + 1);
    double z2 = z * z;
    double term = z;
    double sum = z;
    for (int n = 1; n <= 15; ++n) {
        term *= z2;
        sum += term / (2 * n + 1);
    }
    return 2 * sum + exponent * 0.6931471805599453;
}

double log10(double value) {
    return log(value) / 2.302585092994046;
}

double exp(double value) {
    if (value > 709) {
        errno = ERANGE;
        return 1e308;
    }
    if (value < -745) {
        return 0;
    }
    /* Reduce by ln(2): exp(x) = 2^k * exp(r), |r| <= ln(2)/2. */
    double k = floor(value / 0.6931471805599453 + 0.5);
    double r = value - k * 0.6931471805599453;
    double term = 1;
    double sum = 1;
    for (int n = 1; n <= 15; ++n) {
        term *= r / n;
        sum += term;
    }
    long long scale = (long long)k;
    while (scale > 0) {
        sum *= 2;
        scale--;
    }
    while (scale < 0) {
        sum /= 2;
        scale++;
    }
    return sum;
}

double trunc(double value) {
    return value < 0 ? ceil(value) : floor(value);
}

double round(double value) {
    return value < 0 ? ceil(value - 0.5) : floor(value + 0.5);
}

double hypot(double x, double y) {
    x = fabs(x);
    y = fabs(y);
    double big = x > y ? x : y;
    double small = x > y ? y : x;
    if (big == 0) {
        return 0;
    }
    double ratio = small / big;
    return big * sqrt(1 + ratio * ratio);
}

double pow(double base, double exponent) {
    if (exponent == 0) return 1;
    if (base == 0) return exponent > 0 ? 0 : 1e308;
    long long n = (long long)exponent;
    if ((double)n == exponent && n >= -1000 && n <= 1000) {
        double result = 1;
        double factor = n < 0 ? 1 / base : base;
        if (n < 0) n = -n;
        while (n > 0) {
            if (n & 1) result *= factor;
            factor *= factor;
            n >>= 1;
        }
        return result;
    }
    if (base < 0) {
        errno = ERANGE;
        return 0;
    }
    return exp(exponent * log(base));
}

/* ------------------------------------------------------------------ */
/* Filesystem stubs answered from the shim's in-memory registry        */
/* (implemented in stdio.c)                                            */
/* ------------------------------------------------------------------ */

int sagami_shim_access(const char* path);
int sagami_shim_stat(const char* path, struct stat* out);

int access(const char* path, int mode) {
    (void)mode;
    return sagami_shim_access(path);
}

int stat(const char* path, struct stat* out) {
    return sagami_shim_stat(path, out);
}

/* Virtual directories live in the stdio registry so mkdir/stat/
 * access/chdir agree with each other within the session. They are
 * not persisted; see ../README.md. */
int sagami_shim_mkdir(const char* path);
int sagami_shim_rmdir(const char* path);
int sagami_shim_chdir(const char* path);
char* sagami_shim_getcwd(char* buffer, size_t size);

int mkdir(const char* path, mode_t mode) {
    (void)mode;
    return sagami_shim_mkdir(path);
}

int isatty(int fd) { return fd >= 0 && fd <= 2; }
int unlink(const char* path) { return remove(path); }
int rmdir(const char* path) { return sagami_shim_rmdir(path); }
char* getcwd(char* buffer, size_t size) {
    return sagami_shim_getcwd(buffer, size);
}
int chdir(const char* path) { return sagami_shim_chdir(path); }
