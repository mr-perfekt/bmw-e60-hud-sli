#include "navigation.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "log.h"

namespace {

// Code at a fixed address tells the process and its version.
const unsigned long MARK = 0x089CDA2C;
const unsigned char MARK_BYTES[] = {0x86, 0x2F, 0x53, 0x68, 0x96, 0x2F, 0x63, 0x69};

// CPADASDevCtrl, which sends the road ahead to the car's driver assistance. It keeps the last of
// each message: position, map match and the segment of road the car is on.
const unsigned long ROAD_VTABLE = 0x09A58988;
const unsigned long ROAD_VTABLE_20 = 0x09A589F0;
const unsigned ROAD_SEGMENT = 360;
const unsigned SEGMENT_SIZE = 28;

// CPRgsHUDRenderer, which made the display's areas. Layout found by m-zeb and Pedro98XX.
const unsigned long DISPLAY_VTABLE = 0x09AD6238;
const unsigned long DISPLAY_VTABLE_24 = 0x09AD63EC;
const unsigned long DISPLAY_VTABLE_76 = 0x09AD6418;
const unsigned DISPLAY_DEVICE = 2824;
const unsigned DISPLAY_KIND = 2948;
const unsigned DISPLAY_FRAME = 2988;    // then street, distance, unit, picture 1, picture 2, bar
const unsigned DEVICE_CONNECTION = 1932 + 172;
const unsigned CONNECTION_INSTANCE = 84;
const unsigned long PICTURE_SIZE = 0x09FEB9A8 + 616;

const unsigned long HEAP_START = 0x0A000000;
const unsigned long HEAP_END = 0x14000000;
const unsigned PAGE = 4096;
const unsigned BLOCK = 16384;
const unsigned PAUSE_EVERY = 16;    // blocks
const unsigned PAUSE_US = 5000;

unsigned long word_of(const unsigned char *at)
{
    unsigned long value;
    memcpy(&value, at, sizeof value);
    return value;
}

short half_of(const unsigned char *at)
{
    short value;
    memcpy(&value, at, sizeof value);
    return value;
}

}

namespace limit {

Navigation::Navigation(bool (*wanted)()) : wanted_(wanted), memory_(-1), road_object_(0), display_object_(0)
{
}

Navigation::~Navigation()
{
    close_process();
}

void Navigation::close_process()
{
    if (memory_ >= 0) {
        ::close(memory_);
    }

    memory_ = -1;
    road_object_ = display_object_ = 0;
}

int Navigation::peek(unsigned long at, void *to, unsigned size)
{
    return lseek(memory_, (off_t)at, SEEK_SET) == (off_t)at ? read(memory_, to, size) : -1;
}

unsigned long Navigation::word(unsigned long at)
{
    unsigned long value = 0;
    return peek(at, &value, sizeof value) == (int)sizeof value ? value : 0;
}

bool Navigation::is_road_object(unsigned long at)
{
    return word(at) == ROAD_VTABLE && word(at + 20) == ROAD_VTABLE_20;
}

bool Navigation::is_display_object(unsigned long at)
{
    return word(at) == DISPLAY_VTABLE && word(at + 24) == DISPLAY_VTABLE_24 && word(at + 76) == DISPLAY_VTABLE_76;
}

bool Navigation::open_process()
{
    DIR *processes = opendir("/proc");

    if (!processes) {
        return false;
    }

    while (dirent *entry = readdir(processes)) {
        int pid = atoi(entry->d_name);

        if (pid <= 1 || pid == getpid()) {
            continue;
        }

        char path[40];
        snprintf(path, sizeof path, "/proc/%d/as", pid);
        memory_ = open(path, O_RDONLY);
        unsigned char mark[sizeof MARK_BYTES];

        if (memory_ >= 0 && peek(MARK, mark, sizeof mark) == (int)sizeof mark &&
            memcmp(mark, MARK_BYTES, sizeof mark) == 0) {
            char text[60];
            snprintf(text, sizeof text, "navigation is process %d", pid);
            log_line(text);
            break;
        }

        close_process();
    }

    closedir(processes);
    return memory_ >= 0;
}

bool Navigation::find()
{
    close_process();

    if (!open_process()) {
        log_line("navigation not found");
        return false;
    }

    static unsigned char block[BLOCK];
    long started = now_ms();
    unsigned blocks = 0;

    for (unsigned long at = HEAP_START; at < HEAP_END && !(road_object_ && display_object_) && wanted_();) {
        int length = peek(at, block, sizeof block);

        if (length < (int)sizeof(unsigned long)) {
            at += PAGE;
            continue;
        }

        for (int i = 0; i + (int)sizeof(unsigned long) <= length; i += sizeof(unsigned long)) {
            unsigned long value = word_of(block + i);

            if (value == ROAD_VTABLE && !road_object_ && is_road_object(at + i)) {
                road_object_ = at + i;
            } else if (value == DISPLAY_VTABLE && !display_object_ && is_display_object(at + i)) {
                display_object_ = at + i;
            }
        }

        at += length & ~3;

        if (++blocks % PAUSE_EVERY == 0) {
            usleep(PAUSE_US);
        }
    }

    char text[120];
    snprintf(text, sizeof text, "road object %08lX, display object %08lX, %u KB in %ld ms", road_object_,
             display_object_, blocks * (BLOCK / 1024), now_ms() - started);
    log_line(text);
    return road_object_ && display_object_;
}

bool Navigation::read_road(Road &road)
{
    unsigned char segment[SEGMENT_SIZE];

    if (!road_object_ || !is_road_object(road_object_) ||
        peek(road_object_ + ROAD_SEGMENT, segment, sizeof segment) != (int)sizeof segment) {
        return false;
    }

    road.segment = segment[0x0C];
    road.street = segment[0x13];
    road.attributes = (unsigned short)half_of(segment + 0x16);
    road.limit = segment[0x18];
    return true;
}

bool Navigation::read_areas(Areas &areas)
{
    if (!display_object_ || !is_display_object(display_object_)) {
        return false;
    }

    unsigned long ids[7];

    if (peek(display_object_ + DISPLAY_FRAME, ids, sizeof ids) != (int)sizeof ids) {
        return false;
    }

    for (unsigned i = 0; i < 7; i++) {
        bool optional = (i >= 1 && i <= 3) || i == 6;

        if (ids[i] > 255 && optional) {
            ids[i] = 0;
        }

        if (ids[i] > 255 || (!ids[i] && !optional)) {
            return false;
        }
    }

    unsigned long size[2];

    if (ids[4] == ids[5] || peek(PICTURE_SIZE, size, sizeof size) != (int)sizeof size || size[0] < 64 ||
        size[0] > 400 || size[1] < 64 || size[1] > 400) {
        return false;
    }

    areas.kind = (unsigned char)word(display_object_ + DISPLAY_KIND);
    areas.frame = ids[0];
    areas.street = ids[1];
    areas.distance = ids[2];
    areas.unit = ids[3];
    areas.picture[0] = ids[4];
    areas.picture[1] = ids[5];
    areas.bar = ids[6];
    areas.middle_x = size[0] / 2;
    areas.middle_y = size[1] / 2;
    areas.half = (size[0] < size[1] ? size[0] : size[1]) / 4;
    unsigned long device = word(display_object_ + DISPLAY_DEVICE);
    unsigned long connection = device ? word(device + DEVICE_CONNECTION) : 0;
    areas.instance = connection ? word(connection + CONNECTION_INSTANCE) & 0xFF : 0;
    return true;
}

}
