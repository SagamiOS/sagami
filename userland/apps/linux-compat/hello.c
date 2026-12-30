// Static-PIE libc test for the Linux personality: built with the host
// compiler (gcc -static-pie) and embedded as the init program by
// run-qemu.sh hello. Exercises the libc startup path (self-relocation,
// TLS via arch_prctl, brk/mmap, stdio) rather than raw syscalls.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>

int main(void) {
    struct utsname name;
    if (uname(&name) != 0) {
        printf("hello: uname failed\n");
        return 1;
    }
    printf("hello from linux libc: %s %s %s pid=%d uid=%d\n", name.sysname,
           name.release, name.machine, (int)getpid(), (int)getuid());

    char* memory = malloc(64 * 1024);
    if (memory == NULL) {
        printf("hello: malloc failed\n");
        return 1;
    }
    memset(memory, 'x', 64 * 1024);
    printf("hello: malloc ok %c\n", memory[64 * 1024 - 1]);
    free(memory);

    FILE* file = fopen("/etc/os-release", "r");
    if (file == NULL) {
        printf("hello: fopen failed\n");
        return 1;
    }
    char line[128];
    if (fgets(line, sizeof(line), file) != NULL) {
        printf("hello: os-release: %s", line);
    }
    fclose(file);
    printf("hello: ALL PASS\n");
    return 0;
}
