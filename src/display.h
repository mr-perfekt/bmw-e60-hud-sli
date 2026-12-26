// The head-up display's drawing terminal (MOST function block 0x82), reached
// through HmiMain's own channel. How to do that, the commands and the HmiMain
// functions for it were found by m-zeb and Pedro98XX
// (github.com/Pedro98XX/bmw-cic-hud-carplay, GPL-3.0), JayJay3071 and
// josemalm32; the way messages are sent and answered here follows Pedro98XX's
// code.
#ifndef LIMIT_DISPLAY_H
#define LIMIT_DISPLAY_H

#include "navigation.h"
#include "sign.h"

namespace limit {

// No sign, or what draw_sign() takes.
const int NOTHING = -1;

// Everything here on HmiMain's own thread.
class Display {
public:
    Display();

    // Compares HmiMain's code and puts two functions of ours into its method
    // tables; false if this is not the HmiMain it was written for.
    bool install();

    void set_areas(const Areas &areas);

    // Brings the display towards the sign, a few commands at a time. True while
    // there is more to send.
    bool show(int sign);

    // The next show() sends everything once more: a display that was switched
    // off in between has forgotten it.
    void renew();

    bool failed() const;

private:
    enum {
        MAX_COMMANDS = 128,
        COMMAND_SIZE = 96,
        PER_CALL = 14
    };

    struct Command {
        unsigned short function;
        unsigned char length;
        unsigned char data[COMMAND_SIZE];
    };

    Command *command(unsigned function, unsigned area);
    void add_byte(Command *command, unsigned value);
    void add_word(Command *command, unsigned value);
    void set_visible(unsigned area, bool on);
    void clear(unsigned area);
    void add_text(Command *command, const unsigned short *text, unsigned length);
    void clear_text(unsigned area);
    void open_picture();
    void set_colour(unsigned colour);
    void set_line_width(unsigned width);
    void add_ring(const Picture &picture);
    void add_line(const Line &line);
    void add_sign(int sign);
    unsigned usual_colour() const;
    unsigned ring_colour() const;
    void close_picture();
    void queue_change(int sign);
    bool send_queue(char *channel);
    void forget();
    void report(const char *state);
    bool navigation_guides();
    char *channel();
    bool send(char *channel, const Command &command);

    Areas areas_;
    bool failed_;
    unsigned sent_;
    int sign_;
    bool renew_;
    unsigned visible_;    // index of the picture area on show
    unsigned drawn_, items_;    // the picture area drawn into, shapes in it
    const char *state_;
    unsigned first_, count_;
    Command queue_[MAX_COMMANDS];
};

}

#endif
