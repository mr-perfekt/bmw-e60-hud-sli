#include "settings.h"

#include <stdio.h>

#include "hmimain.h"
#include "log.h"

namespace {

using limit::Code;

const Code SETTINGS = {0x08BD24BC, 0x50, 0x1BEDC70E};      // void *(int): the service object of function block 0xE1
const Code VARIANTS = {0x0890BF7C, 0x54, 0x09872269};      // void *()
const Code HAS_FEATURE = {0x08914348, 0x38, 0x58A981EC};   // int (variants, feature)
const Code *const CODES[] = {&SETTINGS, &VARIANTS, &HAS_FEATURE, &limit::PROPERTY_VALID};

const unsigned FEATURE_SPEED_LIMIT_BOX = 0x4EEE;

const unsigned long SETTINGS_TABLE = 0x09210388;
const unsigned long STATUS_TABLE = 0x092102E8;
const unsigned STATUS = 0x738;
const unsigned STATUS_CONTENTS = 136;
const unsigned STATUS_MORE_CONTENTS = 140;

const int NOT_AVAILABLE = 0xFF;
const int MORE_SPEED_LIMIT = 0x08;

typedef void *(*ServiceObject)(int instance);
typedef void *(*Variants)();
typedef int (*HasFeature)(void *variants, unsigned feature);

}

namespace limit {

Settings::Settings() : usable_(false), box_(false), contents_(UNKNOWN), more_(UNKNOWN)
{
}

void Settings::start()
{
    usable_ = same_code(CODES, sizeof CODES / sizeof CODES[0]);
}

// Asked again until it is there: this early HmiMain may not know its features yet.
void Settings::look_for_box()
{
    void *variants = usable_ && !box_ ? ((Variants)VARIANTS.address)() : 0;

    if (variants && ((HasFeature)HAS_FEATURE.address)(variants, FEATURE_SPEED_LIMIT_BOX)) {
        box_ = true;
        log_line("menu: has the box for the speed limit");
    }
}

void *Settings::status() const
{
    char *settings = usable_ ? (char *)((ServiceObject)SETTINGS.address)(0) : 0;
    return settings && *(unsigned long *)settings == SETTINGS_TABLE && *(unsigned long *)(settings + STATUS) == STATUS_TABLE ? settings + STATUS : 0;
}

void Settings::read()
{
    look_for_box();
    char *values = (char *)status();

    if (!values || !property_valid(values)) {
        return;
    }

    int contents = *(int *)(values + STATUS_CONTENTS);
    int more = *(int *)(values + STATUS_MORE_CONTENTS);

    if (contents == NOT_AVAILABLE || more == NOT_AVAILABLE || (contents == contents_ && more == more_)) {
        return;
    }

    contents_ = contents;
    more_ = more;
    char line[60];
    snprintf(line, sizeof line, "menu: display shows %02X %02X", contents_, more_);
    log_line(line);
}

bool Settings::sign_wanted() const
{
    return !box_ || more_ == UNKNOWN || (more_ & MORE_SPEED_LIMIT);
}

}
