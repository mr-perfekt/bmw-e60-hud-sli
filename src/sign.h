// The pictures: a ring, and lines inside it.
#ifndef LIMIT_SIGN_H
#define LIMIT_SIGN_H

namespace limit {

// What a sign can say besides a limit in km/h. 250 is a road without a limit.
const int DASHES = 0;
const int END_OF_LIMITS = 250;

const unsigned MAX_POINTS = 16;
const unsigned MAX_LINES = 6;

// Given by its middle.
struct Line {
    unsigned points;
    short x[MAX_POINTS], y[MAX_POINTS];
};

struct Picture {
    bool red_ring;
    short middle_x, middle_y, radius, ring_width;
    unsigned line_width;
    unsigned lines;
    Line line[MAX_LINES];
};

// The sign of the E70's display. half: from the middle to the ring's outer edge.
void draw_sign(Picture &picture, int sign, int middle_x, int middle_y, int half);

}

#endif
