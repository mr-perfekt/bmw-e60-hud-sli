#include "hmimain.h"

#include <stdio.h>

#include "log.h"

namespace {

const char BUILD[] = "B1107-501-1121A";

typedef int (*PropertyValid)(void *property);

unsigned sum_of(const unsigned char *bytes, unsigned length)
{
    unsigned sum = 2166136261u;

    for (unsigned i = 0; i < length; i++) {
        sum = (sum ^ bytes[i]) * 16777619u;
    }

    return sum;
}

}

namespace limit {

const Code PROPERTY_VALID = {0x08D19E80, 0x14, 0x0B92A5C3};

bool same_code(const Code *const *codes, unsigned count)
{
    for (unsigned i = 0; i < count; i++) {
        if (sum_of((const unsigned char *)codes[i]->address, codes[i]->length) != codes[i]->sum) {
            char text[100];
            snprintf(text, sizeof text, "code at %08lX differs from HmiMain %s", codes[i]->address, BUILD);
            log_line(text);
            return false;
        }
    }

    return true;
}

bool property_valid(void *property)
{
    return ((PropertyValid)PROPERTY_VALID.address)(property) != 0;
}

}
