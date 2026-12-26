// What BMW's navigation (the process CicHighEceUsaSecond) knows about the road
// the car is on and about the head-up display's drawing areas. Its memory is
// only read, through /proc/PID/as. The addresses are those of the CIC software
// B1107-501-1121A; they are compared before use.
#ifndef LIMIT_NAVIGATION_H
#define LIMIT_NAVIGATION_H

namespace limit {

struct Road {
    unsigned char segment, street;
    unsigned short attributes;
    unsigned char limit;    // in steps of 5 km/h, seen on the road; 30 when nothing is known
};

const unsigned char NO_SEGMENT = 254;

// The areas of the display's first frame. 0: the display has none such.
struct Areas {
    unsigned char kind, frame, street, distance, unit, picture[2], bar;
    unsigned char instance;
    short middle_x, middle_y, half;
};

class Navigation {
public:
    explicit Navigation(bool (*wanted)());
    ~Navigation();

    // Looks for the process and both of its objects; false if one is missing.
    // Reads up to 160 MB of memory, with pauses.
    bool find();

    bool read_road(Road &road);
    bool read_areas(Areas &areas);

private:
    bool open_process();
    int peek(unsigned long at, void *to, unsigned size);
    unsigned long word(unsigned long at);
    bool is_road_object(unsigned long at);
    bool is_display_object(unsigned long at);
    void close_process();

    bool (*wanted_)();
    int memory_;
    unsigned long road_object_, display_object_;
};

}

#endif
