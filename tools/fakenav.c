/* Stand-in for BMW's navigation in the emulator only: its two objects at the addresses the speed limit plugin looks for.
 * Commands from /dev/shmem/nav, read twice a second: "limit N" (km/h, 250 none), "pos LON LAT", "seg N", "speed N", "gone" */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static unsigned char *map(unsigned long at, unsigned size) {
    void *p = mmap((void *)at, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, NOFD, 0);
    if (p != (void *)at) { fprintf(stderr, "map %lx: %s\n", at, strerror(errno)); exit(1); }
    memset(p, 0, size);
    return p;
}
static void word(unsigned char *at, unsigned long v) { memcpy(at, &v, 4); }

int main(void) {
    static const unsigned char mark[8] = {0x86, 0x2F, 0x53, 0x68, 0x96, 0x2F, 0x63, 0x69};
    static const unsigned long ids[7] = {1, 2, 3, 0, 4, 5, 6};
    unsigned char *heap, *road, *display, *device;
    int i;
    if (fork()) return 0;
    for (i = 0; i < 3; i++) close(i);
    setsid();
    memcpy(map(0x089CD000, 0x1000) + 0xA2C, mark, 8);
    { unsigned char *p = map(0x09FEB000, 0x2000) + 0x9A8 + 616; word(p, 126); word(p + 4, 126); }
    heap = map(0x0B000000, 0x20000);
    road = heap + 0x4120; display = heap + 0x9010; device = heap + 0x12000;
    word(heap + 0x100, 0x09A58988);                 /* a stray value that is not the object */
    word(road, 0x09A58988); word(road + 20, 0x09A589F0); road[384] = 30; road[372] = 254;                /* no road yet, as at every start */
    word(display, 0x09AD6238); word(display + 24, 0x09AD63EC); word(display + 76, 0x09AD6418);
    word(display + 2824, (unsigned long)device); display[2948] = 1;
    for (i = 0; i < 7; i++) word(display + 2988 + 4 * i, ids[i]);
    word(device + 1932 + 172, (unsigned long)(device + 0x1000));
    for (;;) {
        FILE *f = fopen("/dev/shmem/nav", "r");
        char line[80]; int a, b;
        while (f && fgets(line, sizeof line, f)) {
            if (sscanf(line, "limit %d", &a) == 1) { road[372] = 1; road[384] = a; road[382] = a == 30 ? 0x80 : 0; }
            else if (sscanf(line, "pos %d %d", &a, &b) == 2) { word(road + 332, a); word(road + 336, b); }
            else if (sscanf(line, "seg %d", &a) == 1) road[372] = a;
            else if (sscanf(line, "speed %d", &a) == 1) { short v = a; memcpy(road + 342, &v, 2); }
            else if (!strncmp(line, "gone", 4)) word(road, 0);
            else if (!strncmp(line, "back", 4)) word(road, 0x09A58988);
        }
        if (f) { fclose(f); unlink("/dev/shmem/nav"); }
        usleep(500000);
    }
}
