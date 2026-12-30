#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void* memcpy(void* dest, const void* src, size_t n);
void* memmove(void* dest, const void* src, size_t n);
void* memset(void* dest, int value, size_t n);
int memcmp(const void* a, const void* b, size_t n);
void* memchr(const void* ptr, int value, size_t n);

size_t strlen(const char* text);
char* strcpy(char* dest, const char* src);
char* strncpy(char* dest, const char* src, size_t n);
char* strcat(char* dest, const char* src);
char* strncat(char* dest, const char* src, size_t n);
int strcmp(const char* a, const char* b);
int strncmp(const char* a, const char* b, size_t n);
int strcasecmp(const char* a, const char* b);
int strncasecmp(const char* a, const char* b, size_t n);
char* strchr(const char* text, int c);
char* strrchr(const char* text, int c);
char* strstr(const char* haystack, const char* needle);
char* strdup(const char* text);
char* strndup(const char* text, size_t n);
char* strtok(char* text, const char* delimiters);
char* strtok_r(char* text, const char* delimiters, char** saveptr);
char* strpbrk(const char* text, const char* accept);
void* memmem(const void* haystack, size_t haystack_length,
             const void* needle, size_t needle_length);
size_t strspn(const char* text, const char* accept);
size_t strcspn(const char* text, const char* reject);
char* strerror(int error_number);

#ifdef __cplusplus
}
#endif
