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

void exit(int status) {
    sagami_syscall3(1, status, 0, 0);
    for (;;) {
    }
}

void abort(void) {
    sagami_console_write("abort\n", 6);
    exit(134);
}

void sagami_assert_fail(const char* condition, const char* file, int line) {
    fprintf(stderr, "assert failed: %s (%s:%d)\n", condition, file, line);
    abort();
}

int atexit(void (*func)(void)) {
    (void)func;
    return 0; /* DOOM registers its own I_AtExit list; libc atexit unused. */
}

sighandler_t signal(int signum, sighandler_t handler) {
    (void)signum;
    return handler;
}

int raise(int signum) {
    (void)signum;
    return -1;
}

char* getenv(const char* name) {
    (void)name;
    return NULL;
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

char* strtok(char* text, const char* delimiters) {
    static char* saved = NULL;
    if (text) {
        saved = text;
    }
    if (!saved) {
        return NULL;
    }
    saved += strspn(saved, delimiters);
    if (!*saved) {
        saved = NULL;
        return NULL;
    }
    char* token = saved;
    saved += strcspn(saved, delimiters);
    if (*saved) {
        *saved++ = '\0';
    } else {
        saved = NULL;
    }
    return token;
}

char* strerror(int error_number) {
    (void)error_number;
    return "error";
}

/* ------------------------------------------------------------------ */
/* stdlib misc                                                         */
/* ------------------------------------------------------------------ */

int abs(int value) { return value < 0 ? -value : value; }
long labs(long value) { return value < 0 ? -value : value; }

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

double pow(double base, double exponent) {
    if (exponent == 0) return 1;
    if (base == 0) return 0;
    /* Integer exponents only; DOOM does not call pow() in this config. */
    long long n = (long long)exponent;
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

int mkdir(const char* path, mode_t mode) {
    (void)path;
    (void)mode;
    return 0; /* Pretend success: config/save dirs are virtual here. */
}

int isatty(int fd) { return fd >= 0 && fd <= 2; }
int unlink(const char* path) { return remove(path); }
int rmdir(const char* path) {
    (void)path;
    return 0;
}
char* getcwd(char* buffer, size_t size) {
    if (size < 2) {
        return NULL;
    }
    buffer[0] = '/';
    buffer[1] = '\0';
    return buffer;
}
int chdir(const char* path) {
    (void)path;
    return 0;
}
