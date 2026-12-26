#include "sign.h"

namespace {

#include "digits.inc"

// All sizes in tenths of a point, for a sign of this half width: those of the
// sign on the E70's display, scaled to the E60's coarser points.
const int DESIGN_HALF = 290;
// The E60 draws a ring one to two points wider than it is told.
const int RING_WIDTH = 20;

const int DIGIT_LINE = 30;
const int GAP = 80;

const int DASH_WIDTH = 50;
const int DASH_LINE = 20;
const int DASH_STEP = 160;

const int STRIPES = 5;
const int STRIPE_LINE = 20;
const int STRIPE_STEP = 50;
const int STRIPE_REACH = 185;

int width_of(unsigned digit)
{
    return digit == 1 ? ONE_WIDTH : DIGIT_WIDTH;
}

class Pen {
public:
    Pen(limit::Picture &picture, int x, int y, int half) : picture_(picture), x_(x), y_(y), half_(half)
    {
        picture_.lines = 0;
    }

    void begin()
    {
        if (picture_.lines < limit::MAX_LINES) {
            picture_.lines++;
        }

        current().points = 0;
    }

    // From the sign's middle.
    void point(int x, int y)
    {
        limit::Line &line = current();

        if (line.points < limit::MAX_POINTS) {
            line.x[line.points] = (short)(x_ + scaled(x));
            line.y[line.points] = (short)(y_ + scaled(y));
            line.points++;
        }
    }

    int scaled(int value) const
    {
        int product = value * half_;
        return (product + (product < 0 ? -DESIGN_HALF / 2 : DESIGN_HALF / 2)) / DESIGN_HALF;
    }

private:
    limit::Line &current()
    {
        return picture_.line[picture_.lines - 1];
    }

    limit::Picture &picture_;
    int x_, y_, half_;
};

void draw_digit(Pen &pen, unsigned digit, int left)
{
    for (unsigned i = FIRST_LINE[digit]; i < FIRST_LINE[digit + 1]; i++) {
        pen.begin();

        for (unsigned k = 0; k < DIGIT_LINES[i].points; k++) {
            pen.point(left + DIGIT_LINES[i].at[k][0], DIGIT_LINES[i].at[k][1] - DIGIT_HEIGHT / 2);
        }
    }
}

void draw_number(Pen &pen, unsigned number)
{
    unsigned digits[3];
    unsigned count = 0;

    for (unsigned rest = number; rest && count < 3; rest /= 10) {
        digits[count++] = rest % 10;
    }

    int width = GAP * (int)(count - 1);

    for (unsigned i = 0; i < count; i++) {
        width += width_of(digits[i]);
    }

    int left = -width / 2;

    for (unsigned i = count; i-- > 0;) {
        draw_digit(pen, digits[i], left);
        left += width_of(digits[i]) + GAP;
    }
}

// Three, as the E70's display does without a limit.
void draw_dashes(Pen &pen)
{
    for (int middle = -DASH_STEP; middle <= DASH_STEP; middle += DASH_STEP) {
        pen.begin();
        pen.point(middle - DASH_WIDTH / 2, 0);
        pen.point(middle + DASH_WIDTH / 2, 0);
    }
}

// From the lower left to the upper right, as far as the ring.
void draw_stripes(Pen &pen)
{
    for (int i = 0; i < STRIPES; i++) {
        const int middle = (i - STRIPES / 2) * STRIPE_STEP / 2;
        pen.begin();
        pen.point(middle - STRIPE_REACH, middle + STRIPE_REACH);
        pen.point(middle + STRIPE_REACH, middle - STRIPE_REACH);
    }
}

}

namespace limit {

void draw_sign(Picture &picture, int sign, int middle_x, int middle_y, int half)
{
    Pen pen(picture, middle_x, middle_y, half);
    picture.red_ring = sign != END_OF_LIMITS;
    picture.middle_x = middle_x;
    picture.middle_y = middle_y;
    picture.ring_width = pen.scaled(RING_WIDTH);
    picture.radius = half - picture.ring_width / 2;

    if (sign == DASHES) {
        picture.line_width = pen.scaled(DASH_LINE);
        draw_dashes(pen);
    } else if (sign == END_OF_LIMITS) {
        picture.line_width = pen.scaled(STRIPE_LINE);
        draw_stripes(pen);
    } else {
        picture.line_width = pen.scaled(DIGIT_LINE);
        draw_number(pen, sign);
    }
}

}
