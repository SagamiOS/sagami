#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4

int access(const char* path, int mode);
int isatty(int fd);
int unlink(const char* path);
int rmdir(const char* path);
char* getcwd(char* buffer, size_t size);
int chdir(const char* path);
unsigned int sleep(unsigned int seconds);
int usleep(unsigned int microseconds);

#ifdef __cplusplus
}
#endif
