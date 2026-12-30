#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "sagami_libc.h"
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
    printf(fails ? "FAILURES: %d\n" : "ALL OK\n", fails);
    _exit(fails ? 1 : 0);
    return 0;
}
