#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 32767

void* malloc(size_t size);
void* calloc(size_t nmemb, size_t size);
void* realloc(void* ptr, size_t size);
void free(void* ptr);

void exit(int status) __attribute__((noreturn));
void abort(void) __attribute__((noreturn));
int atexit(void (*func)(void));

int atoi(const char* text);
double atof(const char* text);
long strtol(const char* text, char** endptr, int base);
unsigned long strtoul(const char* text, char** endptr, int base);
double strtod(const char* text, char** endptr);

long long strtoll(const char* text, char** endptr, int base);
unsigned long long strtoull(const char* text, char** endptr, int base);
int setenv(const char* name, const char* value, int overwrite);
int unsetenv(const char* name);
void _exit(int status) __attribute__((noreturn));
typedef struct { int quot; int rem; } div_t;
typedef struct { long quot; long rem; } ldiv_t;
typedef struct { long long quot; long long rem; } lldiv_t;
div_t div(int numerator, int denominator);
ldiv_t ldiv(long numerator, long denominator);
lldiv_t lldiv(long long numerator, long long denominator);
void* bsearch(const void* key, const void* base, size_t nmemb, size_t size,
              int (*compare)(const void*, const void*));
int abs(int value);
long long llabs(long long value);
long labs(long value);
char* getenv(const char* name);
int system(const char* command);
void qsort(void* base, size_t nmemb, size_t size,
           int (*compare)(const void*, const void*));
int rand(void);
void srand(unsigned int seed);

#ifdef __cplusplus
}
#endif
