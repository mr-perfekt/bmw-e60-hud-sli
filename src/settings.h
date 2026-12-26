// What the driver has ticked in the CIC's menu Settings > Head-up display >
// Information displayed, as the display itself reported it last.
#ifndef LIMIT_SETTINGS_H
#define LIMIT_SETTINGS_H

namespace limit {

// Everything here on HmiMain's own thread.
class Settings {
public:
    Settings();

    // Compares HmiMain's code; without it nothing is known.
    void start();

    void read();

    // False only when the menu has the box "Speed limit information" and the
    // display said that it is not ticked. The box is missing on a car that is
    // not coded for it, and nobody could tick it there.
    bool sign_wanted() const;

private:
    // The value the display's answers arrive in, 0 if there is none.
    void *status() const;
    void look_for_box();

    enum { UNKNOWN = -1 };

    bool usable_;
    bool box_;
    int contents_, more_;
};

}

#endif
