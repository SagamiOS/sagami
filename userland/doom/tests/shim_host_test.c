#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#include "sagami_libc.h"
static int signal_seen = 0;
static void on_signal(int signum) { signal_seen = signum; }
static char persisted_name[64];
static size_t persisted_length = 0;
static void persist_hook(const char* name, const unsigned char* data, size_t length) {
    (void)data;
    strcpy(persisted_name, name);
    persisted_length = length;
}
void _exit(int);
static unsigned char wad[100000];
int main(void) {
    int fails = 0;
    char buf[128];
    snprintf(buf, sizeof(buf), "%02i|%7i|%.2d|%x|%s|%.8s|%p|%0.2f|%%", 5, 42, 3, 255, "hi", "longstring", (void*)0x1234, 1.5);
    printf("fmt: %s\n", buf);
    if (strcmp(buf, "05|     42|03|ff|hi|longstri|0x1234|1.50|%")) fails++;
    int a; unsigned int x; char s1[80], s2[100];
    if (sscanf(" 0x1f", " 0x%x", &x) != 1 || x != 0x1f) fails++;
    if (sscanf("-12", "%i", &a) != 1 || a != -12) fails++;
    /* preload + fseek/fread random access */
    for (int i = 0; i < 100000; i++) wad[i] = (unsigned char)(i * 7);
    memcpy(wad, "IWAD", 4);
    sagami_libc_register_preload("/doom.wad", wad, sizeof(wad));
    FILE* f = fopen("doom2.wad", "rb"); /* .wad fallback */
    if (!f) fails++;
    else {
        fseek(f, 99990, SEEK_SET);
        unsigned char tail[10];
        if (fread(tail, 1, 10, f) != 10 || memcmp(tail, wad + 99990, 10)) fails++;
        if (ftell(f) != 100000) fails++;
        fseek(f, 0, SEEK_END);
        if (ftell(f) != 100000) fails++;
        fclose(f);
    }
    /* memfile write/read-back + fscanf config shape */
    FILE* c = fopen("default.cfg", "w");
    fprintf(c, "key_strafeleft %d\nkey_straferight %d\n", 'a', 'd');
    fclose(c);
    c = fopen("./default.cfg", "r");
    if (!c) fails++;
    else {
        if (fscanf(c, "%79s %99[^\n]\n", s1, s2) != 2) fails++;
        if (strcmp(s1, "key_strafeleft") || strcmp(s2, "97")) fails++;
        fclose(c);
    }
    /* malloc churn */
    void* blocks[200];
    for (int i = 0; i < 200; i++) { blocks[i] = malloc(1000 + i * 37); memset(blocks[i], i, 100); }
    for (int i = 0; i < 200; i += 2) free(blocks[i]);
    void* big = malloc(6 * 1024 * 1024);
    if (!big) fails++;
    free(big);
    for (int i = 1; i < 200; i += 2) free(blocks[i]);
    void* huge = malloc(39 * 1024 * 1024);
    if (!huge) fails++;
    /* math */
    if (fabs(sin(0.5) - 0.4794255386) > 1e-9) fails++;
    if (fabs(tan(0.5) - 0.5463024898) > 1e-9) fails++;
    if (fabs(atan(2.0) - 1.1071487178) > 1e-9) fails++;
    /* shim additions: env, signal, strerror, math, dirs, stdio */
    if (setenv("DOOM_TEST", "yes", 1) != 0) fails++;
    if (!getenv("DOOM_TEST") || strcmp(getenv("DOOM_TEST"), "yes")) fails++;
    if (setenv("DOOM_TEST", "no", 0) != 0) fails++;
    if (strcmp(getenv("DOOM_TEST"), "yes")) fails++;
    unsetenv("DOOM_TEST");
    if (getenv("DOOM_TEST")) fails++;
    signal(SIGTERM, on_signal);
    if (raise(SIGTERM) != 0 || signal_seen != SIGTERM) fails++;
    if (strcmp(strerror(2), "No such file or directory")) fails++;
    if (fabs(log(2.718281828459045) - 1.0) > 1e-9) fails++;
    if (fabs(exp(1.0) - 2.718281828459045) > 1e-9) fails++;
    if (fabs(pow(2.0, 0.5) - 1.4142135623730951) > 1e-9) fails++;
    if (fabs(log10(1000.0) - 3.0) > 1e-9) fails++;
    if (mkdir(".savegame", 0755) != 0) fails++;
    struct stat st;
    if (stat(".savegame", &st) != 0 || !S_ISDIR(st.st_mode)) fails++;
    if (mkdir(".savegame", 0755) == 0) fails++; /* EEXIST */
    if (chdir(".savegame") != 0) fails++;
    char cwd[64];
    if (!getcwd(cwd, sizeof(cwd)) || strcmp(cwd, "/.savegame")) fails++;
    if (chdir("/") != 0) fails++;
    if (chdir("no-such-dir") == 0) fails++;
    /* ungetc + tmpfile */
    FILE* t = tmpfile();
    if (!t) fails++;
    else {
        fputs("abc", t);
        fseek(t, 0, SEEK_SET);
        if (fgetc(t) != 'a') fails++;
        if (ungetc('a', t) != 'a') fails++;
        if (ftell(t) != 0) fails++;
        if (fgetc(t) != 'a' || fgetc(t) != 'b') fails++;
        fclose(t);
    }
    /* persist hook + register_memfile round-trip */
    sagami_libc_set_persist_hook(persist_hook);
    FILE* sv = fopen("doomsav0.dsg", "wb");
    fwrite("save-data", 1, 9, sv);
    fclose(sv);
    if (strcmp(persisted_name, "doomsav0.dsg") || persisted_length != 9) fails++;
    sagami_libc_register_memfile("doomsav1.dsg", "restored", 8);
    FILE* rs = fopen("doomsav1.dsg", "rb");
    if (!rs) fails++;
    else {
        char data[16] = {0};
        if (fread(data, 1, 8, rs) != 8 || strcmp(data, "restored")) fails++;
        fclose(rs);
    }
    printf(fails ? "FAILURES: %d\n" : "ALL OK\n", fails);
    _exit(fails ? 1 : 0);
    return 0;
}
