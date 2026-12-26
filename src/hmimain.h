// HmiMain's own code, called or relied on at fixed addresses. It is compared
// first: another version of HmiMain has something else there.
#ifndef LIMIT_HMIMAIN_H
#define LIMIT_HMIMAIN_H

namespace limit {

// With its length and the FNV-1a sum of its bytes.
struct Code {
    unsigned long address;
    unsigned length;
    unsigned sum;
};

// To be listed by whoever asks property_valid().
extern const Code PROPERTY_VALID;

bool same_code(const Code *const *codes, unsigned count);

// Whether a value that HmiMain keeps from the MOST bus has arrived.
bool property_valid(void *property);

}

#endif
