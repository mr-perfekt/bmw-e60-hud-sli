#include "display.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "hmimain.h"
#include "log.h"
#include "sign.h"

namespace {

using limit::Code;
using limit::log_line;

// Functions of HmiMain.
const Code TERMINAL = {0x08CE68F8, 0x3A, 0xF3DDADC0};           // void *(int): the terminal's service object
const Code NAVIGATION = {0x08C103A8, 0x3A, 0xC10C1B1E};         // void *(int): the navigation's
const Code MESSAGE_NEW = {0x08D1E8E0, 0x2A, 0x8BC69E75};        // void (message, -1)
const Code MESSAGE_ADDRESS = {0x08D1A384, 0xC2, 0xA4112D55};    // int (function, message, operation)
const Code MESSAGE_ADD_WORD = {0x08D1DF60, 0x20, 0x86584B49};
const Code MESSAGE_ADD_BYTE = {0x08D1DE10, 0x20, 0x16478591};
const Code MESSAGE_SEND = {0x08D1A46C, 0xA6, 0xE98EF3E2};
const Code MESSAGE_DONE = {0x0820CAC0, 0x14, 0xED2848D2};
const Code INCOMING = {0x08D15DA8, 0xE8, 0xED3900E7};           // calls slot 11 with the message in r11
const Code TO_GATEWAY = {0x08D080E4, 0x3AC, 0x3BAB59BA};        // slot 18 of CSvcPlatformHB
const Code GATEWAY_OPEN = {0x08D0703C, 0x52, 0xD9EEC5FA};       // int (channel)
const Code GATEWAY_WRITE = {0x08D07098, 0x90, 0x0E9FCB70};      // int (channel, bytes, length)

const Code *const CODES[] = {&TERMINAL,        &NAVIGATION,   &MESSAGE_NEW,  &MESSAGE_ADDRESS,
                             &MESSAGE_ADD_WORD, &MESSAGE_ADD_BYTE, &MESSAGE_SEND, &MESSAGE_DONE,
                             &INCOMING,        &TO_GATEWAY,   &GATEWAY_OPEN, &GATEWAY_WRITE,
                             &limit::PROPERTY_VALID};

const unsigned long TERMINAL_TABLE = 0x09226F04;
const unsigned SLOT_UNKNOWN_ANSWER = 11;
const unsigned long UNKNOWN_ANSWER = 0x08D0C93C;
const unsigned long PLATFORM_TABLE = 0x09228D8C;
const unsigned SLOT_TO_GATEWAY = 18;
const unsigned PLATFORM_CHANNEL = 2320;

// In the terminal's service object.
const unsigned TERMINAL_LINK = 52;
const unsigned TERMINAL_STATE = 88;
const int CONNECTED = 2;
const unsigned TERMINAL_FUNCTION = 1736;
const unsigned FUNCTION_OWNER = 20;

const unsigned long GUIDANCE_VTABLE = 0x0921874C;
const unsigned GUIDANCE_MEMBER = 5312;
const unsigned GUIDANCE_ON = 124;

const unsigned TERMINAL_BLOCK = 0x82;
const unsigned SET = 0, START_WITH_RESULT = 6;

enum {
    SET_VISIBLE = 0x204,
    SWITCH_TO = 0x20E,
    SET_TEXT = 0x210,
    SET_LINE_COLOUR = 0x218,
    SET_LINE_WIDTH = 0x219,
    ADD_POLYGON = 0x21D,
    ADD_CIRCLE = 0x21E,
    CLEAR = 0x220
};

const unsigned COLOUR_BY_KIND[] = {2, 2, 4};
// The E60's display knows 3 (white), 4 (red) and 6 (black), all others are its
// orange. It cuts a picture off at 100 points, whatever the navigation thinks.
const unsigned E60_KIND = 1, E60_RED = 4;
const int E60_PICTURE_SIZE = 100;
const int E60_SIGN_HALF = 29;
const unsigned OPEN_LINE = 1, RING = 3;
const unsigned FULL_CIRCLE = 3600;

const unsigned GATEWAY_HEAD = 12;
const unsigned GATEWAY_SIZE = 96;

typedef void *(*ServiceObject)(int instance);
typedef void (*MessageNew)(void *message, int);
typedef int (*MessageAddress)(void *function, void *message, int operation);
typedef int (*MessageAdd)(void *message, unsigned value);
typedef int (*MessageSend)(void *function, void *message);
typedef void (*MessageDone)(void *message);
typedef int (*GatewayOpen)(void *channel);
typedef int (*GatewayWrite)(void *channel, const void *bytes, unsigned length);
typedef int (*ToGateway)(void *self, unsigned own, unsigned device, unsigned block, unsigned instance,
                         unsigned function, unsigned operation, unsigned length, const unsigned char *data);

volatile unsigned refused_count, refused_last;

// What was in HmiMain's method tables before: its own functions, or another plugin's.
volatile unsigned long next_answer, next_gateway;

bool is_ours(unsigned function)
{
    return function == SET_VISIBLE || function == SWITCH_TO || function == SET_TEXT || function == SET_LINE_COLOUR ||
           function == SET_LINE_WIDTH || function == ADD_POLYGON || function == ADD_CIRCLE || function == CLEAR;
}

// HmiMain's own function, or one that another plugin has put in its place.
bool can_follow(unsigned long there, unsigned long own)
{
    Dl_info library;

    if (there == own) {
        return true;
    }

    if (!there || !dladdr((void *)there, &library) || !library.dli_fname) {
        return false;
    }

    char text[160];
    snprintf(text, sizeof text, "display: shared with another plugin, %08lX in %s", there, library.dli_fname);
    log_line(text);
    return true;
}

}

// HmiMain does not know the answers to drawing commands and would make an
// error of each. Returns 0 for those, for all others the function to go on to.
extern "C" unsigned long limit_answer(void *, unsigned function, const unsigned char *message)
{
    if (!message || *(const unsigned short *)(message + 6) != function || !is_ours(function)) {
        return next_answer;
    }

    unsigned operation = message[8];

    if (operation != 0x0C && operation != 0x0D) {
        refused_count = refused_count + 1;
        refused_last = function;
    }

    return 0;
}

// The caller keeps the message in r11: hand it on as the third argument, and
// leave it in r11 for the next function, which may be another plugin's.
extern "C" int limit_unknown_answer(void *, unsigned);
__asm__(".text\n\t.align 2\n\t.globl limit_unknown_answer\n\t.type limit_unknown_answer,@function\n"
        "limit_unknown_answer:\n\tmov.l r4,@-r15\n\tmov.l r5,@-r15\n\tsts.l pr,@-r15\n"
        "\tmov.l 1f,r0\n\tbsrf r0\n\tmov r11,r6\n"
        "2:\tlds.l @r15+,pr\n\tmov.l @r15+,r5\n\tmov.l @r15+,r4\n"
        "\ttst r0,r0\n\tbt 3f\n\tjmp @r0\n\tnop\n"
        "3:\trts\n\tmov #1,r0\n"
        "\t.align 2\n1:\t.long limit_answer-2b\n");

// Every MOST message of HmiMain passes here. In a drawing command the
// gateway's own header would lose the area, so those get another one
// (subtype 1); all others go on unchanged.
extern "C" int limit_to_gateway(void *self, unsigned own, unsigned device, unsigned block, unsigned instance,
                                unsigned function, unsigned operation, unsigned length, const unsigned char *data)
{
    if ((block & 0xFF) != TERMINAL_BLOCK || operation != START_WITH_RESULT || !is_ours(function & 0xFFFF)) {
        return ((ToGateway)next_gateway)(self, own, device, block, instance, function, operation, length, data);
    }

    unsigned char message[GATEWAY_SIZE];
    unsigned size = GATEWAY_HEAD + length;

    if (!data || size > sizeof message) {
        return 0;
    }

    const unsigned char head[GATEWAY_HEAD] = {
        (unsigned char)(size >> 8), (unsigned char)size, 2, 1, (unsigned char)(device >> 8), (unsigned char)device,
        (unsigned char)block, (unsigned char)instance, (unsigned char)(function >> 8), (unsigned char)function,
        (unsigned char)operation, 1};
    memcpy(message, head, sizeof head);
    memcpy(message + sizeof head, data, length);
    char *channel = (char *)self + PLATFORM_CHANNEL;
    return ((GatewayOpen)GATEWAY_OPEN.address)(channel) &&
           ((GatewayWrite)GATEWAY_WRITE.address)(channel, message, size);
}

namespace limit {

Display::Display() : failed_(true), sent_(0), sign_(NOTHING), renew_(false), visible_(1), drawn_(0),
                     items_(0), state_(0), first_(0), count_(0)
{
    memset(&areas_, 0, sizeof areas_);
}

bool Display::install()
{
    if (!same_code(CODES, sizeof CODES / sizeof CODES[0])) {
        return false;
    }

    volatile unsigned long *answer = (volatile unsigned long *)TERMINAL_TABLE + SLOT_UNKNOWN_ANSWER;
    volatile unsigned long *gateway = (volatile unsigned long *)PLATFORM_TABLE + SLOT_TO_GATEWAY;

    if (!can_follow(*answer, UNKNOWN_ANSWER) || !can_follow(*gateway, TO_GATEWAY.address)) {
        char text[100];
        snprintf(text, sizeof text, "method tables not as expected: %08lX %08lX", *answer, *gateway);
        log_line(text);
        return false;
    }

    next_answer = *answer;
    next_gateway = *gateway;
    *answer = (unsigned long)&limit_unknown_answer;
    *gateway = (unsigned long)&limit_to_gateway;
    failed_ = false;
    return true;
}

void Display::set_areas(const Areas &areas)
{
    areas_ = areas;
}

bool Display::failed() const
{
    return failed_;
}

Display::Command *Display::command(unsigned function, unsigned area)
{
    if (count_ >= MAX_COMMANDS) {
        return 0;
    }

    Command *added = &queue_[(first_ + count_++) % MAX_COMMANDS];
    added->function = (unsigned short)function;
    added->length = 0;
    add_word(added, area);
    return added;
}

void Display::add_byte(Command *command, unsigned value)
{
    if (command && command->length < COMMAND_SIZE) {
        command->data[command->length++] = (unsigned char)value;
    }
}

void Display::add_word(Command *command, unsigned value)
{
    add_byte(command, value >> 8 & 0xFF);
    add_byte(command, value & 0xFF);
}

void Display::set_visible(unsigned area, bool on)
{
    if (area) {
        add_byte(command(SET_VISIBLE, area), on);
    }
}

void Display::clear(unsigned area)
{
    command(CLEAR, area);
}

void Display::clear_text(unsigned area)
{
    if (area) {
        add_text(command(SET_TEXT, area), 0, 0);
    }
}

void Display::add_text(Command *command, const unsigned short *text, unsigned length)
{
    add_byte(command, 0);

    for (unsigned i = 0; i < length; i++) {
        add_word(command, text[i]);
    }

    add_word(command, 0);
}

// Into the picture area that is not on show; close_picture() lets it take the
// other's place.
void Display::open_picture()
{
    drawn_ = areas_.picture[1 - visible_];
    items_ = 0;
    clear(drawn_);
}

unsigned Display::usual_colour() const
{
    return COLOUR_BY_KIND[areas_.kind < 3 ? areas_.kind : 0];
}

unsigned Display::ring_colour() const
{
    return areas_.kind == E60_KIND ? E60_RED : usual_colour();
}

void Display::set_colour(unsigned colour)
{
    add_byte(command(SET_LINE_COLOUR, drawn_), colour);
}

void Display::set_line_width(unsigned width)
{
    add_byte(command(SET_LINE_WIDTH, drawn_), width);
}

void Display::add_ring(const Picture &picture)
{
    Command *added = command(ADD_CIRCLE, drawn_);
    add_word(added, ++items_);
    add_byte(added, RING);
    add_word(added, picture.middle_x);
    add_word(added, picture.middle_y);
    add_word(added, picture.radius);
    // From and to, 32 bits each.
    add_word(added, 0);
    add_word(added, 0);
    add_word(added, 0);
    add_word(added, FULL_CIRCLE);
}

void Display::add_line(const Line &line)
{
    Command *added = command(ADD_POLYGON, drawn_);
    add_word(added, ++items_);
    add_byte(added, OPEN_LINE);
    add_byte(added, line.points);

    for (unsigned i = 0; i < line.points; i++) {
        add_word(added, line.x[i]);
        add_word(added, line.y[i]);
    }
}

// On the E60 in the corner next to the speed.
void Display::add_sign(int sign)
{
    static Picture picture;
    const bool e60 = areas_.kind == E60_KIND;
    const int half = e60 ? E60_SIGN_HALF : areas_.half;
    const int corner = E60_PICTURE_SIZE - 1 - half;
    draw_sign(picture, sign, e60 ? corner : areas_.middle_x, e60 ? corner : areas_.middle_y, half);
    set_colour(picture.red_ring ? ring_colour() : usual_colour());
    set_line_width(picture.ring_width);
    add_ring(picture);
    set_colour(usual_colour());
    set_line_width(picture.line_width);

    for (unsigned i = 0; i < picture.lines; i++) {
        add_line(picture.line[i]);
    }
}

void Display::close_picture()
{
    add_word(command(SWITCH_TO, areas_.picture[visible_]), drawn_);
    clear(areas_.picture[visible_]);
    visible_ = 1 - visible_;
}

void Display::queue_change(int sign)
{
    bool starting = sign_ == NOTHING;

    if (sign == NOTHING) {
        set_visible(areas_.frame, false);
        clear(areas_.picture[0]);
        clear(areas_.picture[1]);
        sign_ = NOTHING;
        return;
    }

    if (starting) {
        clear(areas_.picture[0]);
        clear(areas_.picture[1]);
        set_visible(areas_.picture[0], false);
        set_visible(areas_.picture[1], true);
        visible_ = 1;
    }

    open_picture();
    add_sign(sign);
    close_picture();
    set_visible(areas_.picture[visible_], true);
    sign_ = sign;

    if (starting || renew_) {
        clear_text(areas_.street);
        clear_text(areas_.distance);
        clear_text(areas_.unit);
        set_visible(areas_.frame, true);
    }

    renew_ = false;
}

void Display::renew()
{
    renew_ = sign_ != NOTHING;
}

void Display::forget()
{
    renew_ = false;
    count_ = 0;
    sign_ = NOTHING;
}

void Display::report(const char *state)
{
    if (state != state_) {
        state_ = state;
        log_line(state);
    }
}

// BMW's own guidance draws into the same areas and goes first; so does not
// knowing whether it is on.
bool Display::navigation_guides()
{
    char *navigation = (char *)((ServiceObject)NAVIGATION.address)(0);

    if (!navigation) {
        report("display: no navigation in HmiMain");
        return true;
    }

    char *guidance = navigation + GUIDANCE_MEMBER;

    if (*(unsigned long *)guidance != GUIDANCE_VTABLE || !property_valid(guidance)) {
        report("display: not known whether the navigation guides");
        return true;
    }

    if (*(int *)(guidance + GUIDANCE_ON)) {
        report("display: left to the navigation's route");
        return true;
    }

    return false;
}

char *Display::channel()
{
    char *terminal = (char *)((ServiceObject)TERMINAL.address)(0);

    if (!terminal || *(unsigned long *)terminal != TERMINAL_TABLE + 8) {
        report("display: no terminal");
        return 0;
    }

    char *function = terminal + TERMINAL_FUNCTION;

    if (*(char **)(function + FUNCTION_OWNER) != terminal || *(int *)(terminal + TERMINAL_STATE) != CONNECTED ||
        !*(void **)(terminal + TERMINAL_LINK)) {
        report("display: terminal not connected");
        return 0;
    }

    return function;
}

bool Display::send(char *channel, const Command &command)
{
    const int operation = command.function == SET_LINE_COLOUR ? SET : START_WITH_RESULT;
    unsigned long message[16];
    memset(message, 0, sizeof message);
    ((MessageNew)MESSAGE_NEW.address)(message, -1);
    unsigned char *head = (unsigned char *)message;
    bool good = ((MessageAddress)MESSAGE_ADDRESS.address)(channel, message, operation) != 0 &&
                head[4] == TERMINAL_BLOCK;

    if (good) {
        head[5] = areas_.instance;
        *(unsigned short *)(head + 6) = command.function;
        good = ((MessageAdd)MESSAGE_ADD_WORD.address)(message, command.data[0] << 8 | command.data[1]) != 0;
    }

    for (unsigned i = 2; good && i < command.length; i++) {
        good = ((MessageAdd)MESSAGE_ADD_BYTE.address)(message, command.data[i]) != 0;
    }

    good = good && ((MessageSend)MESSAGE_SEND.address)(channel, message) != 0;
    ((MessageDone)MESSAGE_DONE.address)(message);
    return good;
}

bool Display::show(int sign)
{
    if (!areas_.frame) {
        sign = NOTHING;
    }

    if (failed_ || (sign == NOTHING && sign_ == NOTHING && !count_)) {
        return false;
    }

    if (navigation_guides()) {
        forget();
        return false;
    }

    char *function = channel();

    if (!function) {
        forget();
        return false;
    }

    if (!count_ && (renew_ || sign != sign_)) {
        queue_change(sign);
    }

    return send_queue(function);
}

bool Display::send_queue(char *function)
{
    unsigned sent_before = sent_;

    for (unsigned i = 0; i < PER_CALL && count_; i++) {
        if (!send(function, queue_[first_])) {
            char line[80];
            snprintf(line, sizeof line, "display: function %03X not sent, no more drawing", queue_[first_].function);
            log_line(line);
            forget();
            failed_ = true;
            return false;
        }

        first_ = (first_ + 1) % MAX_COMMANDS;
        count_--;
        sent_++;
    }

    if (!count_ && sent_ != sent_before) {
        char line[80];
        snprintf(line, sizeof line, "display: sign %d, sent %u, refused %u (last %03X)", sign_, sent_, refused_count,
                 refused_last);
        log_line(line);
    }

    return count_ != 0;
}

}
