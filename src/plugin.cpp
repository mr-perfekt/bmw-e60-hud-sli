// Speed limit plugin for the BMW CIC (HmiMain B1107-501-1121A, QNX 6.3.2, SH4).
// Shows the speed limit of the road the car is on as a sign on the factory
// head-up display.
//
// The limit comes from the map of BMW's navigation, which keeps it for the
// car's driver assistance. A thread reads it from that process's memory once a
// second; the drawing is done on HmiMain's own thread.
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "display.h"
#include "framework.h"
#include "log.h"
#include "navigation.h"
#include "settings.h"

#define PLUGIN_VERSION "1.1"

using limit::Areas;
using limit::LOG_DIR;
using limit::log_line;
using limit::log_thread;
using limit::Navigation;
using limit::now_ms;
using limit::Road;

namespace {

const char STRIKES_FILE[] = "/mnt/hbdebug/limit/strikes";

const long START_DELAY_MS = 10000;
const long ROAD_DELAY_MS = 15000;
const long RETRY_MS = 30000;
const long READ_MS = 1000;
const long DRAW_MS = 100;
const long RISK_MS = 20000;
const long RENEW_MS = 15000;
const unsigned UNKNOWN_LIMIT = 30;
const int KM_H_PER_STEP = 5;
const int HIGHEST_LIMIT = 145;

const unsigned THREAD_STACK = 65536;
const unsigned RUNNABLE_WORDS = 16;
const unsigned RUNNABLE_METHODS = 12;

// HmiMain's job queue for its own thread, as in the tyre pressure plugin.
const unsigned long CURRENT_PROC_UNIT = 0x08D5B544;
const unsigned EXECUTOR_OFFSET = 0x3C8;
const unsigned long EXECUTOR_VTABLE = 0x0922C14C;
const unsigned long EXECUTOR_ADD = 0x08D5E9C0;

const unsigned char CURRENT_PROC_UNIT_BYTES[] = {0x86, 0x2F, 0xC6, 0x2F, 0xE6, 0x2F, 0x22, 0x4F,
                                                 0x12, 0xC7, 0x12, 0xDC, 0x0C, 0x3C, 0x12, 0xD1};
const unsigned char EXECUTOR_ADD_BYTES[] = {0x86, 0x2F, 0x96, 0x2F, 0xA6, 0x2F, 0xB6, 0x2F,
                                            0xC6, 0x2F, 0xD6, 0x2F, 0xE6, 0x2F, 0x22, 0x4F};

typedef void *(*CurrentProcUnit)();
typedef void (*Job)(void *object, int, void *runnable);
typedef int (*ExecutorAdd)(void *executor, void *object, Job job, int zero, void *runnable);
typedef void (*RunnableMethod)(void *self);

bmw::PluginApp *app;
void *executor;
unsigned long job_runnable[RUNNABLE_WORDS];
RunnableMethod job_methods[RUNNABLE_METHODS];

pthread_t worker;
bool worker_started;
volatile bool ending;

// Set by our own thread, used on HmiMain's.
volatile bool job_queued;
volatile bool install_wanted;
volatile bool areas_wanted;
volatile bool renew_wanted;
Areas areas;
volatile int wanted_sign = limit::NOTHING;

// Set on HmiMain's thread.
limit::Display display;
limit::Settings settings;
volatile bool installed;
volatile bool more_to_draw;

bool running()
{
    return !ending;
}

void rest(long ms)
{
    for (long until = now_ms() + ms; running() && now_ms() < until;) {
        long left = until - now_ms();
        usleep((left < 200 ? left : 200) * 1000);
    }
}

// A file as long as the number of times the plugin did something risky and
// did not get past it. With two of them it stays off until the stick installs
// it again, so that it cannot keep the unit restarting.
int strikes(const char *file)
{
    struct stat info;
    return stat(file, &info) == 0 ? (int)info.st_size : 0;
}

void risk_begins(const char *file)
{
    mkdir(LOG_DIR, 0755);
    int fd = open(file, O_WRONLY | O_CREAT | O_APPEND, 0644);

    if (fd >= 0) {
        write(fd, "x", 1);
        close(fd);
        // The new directory entry too: a crash resets the unit within seconds.
        sync();
    }
}

void risk_over(const char *file)
{
    unlink(file);
}

void runnable_method(void *)
{
}

void display_job(void *, int, void *)
{
    if (install_wanted) {
        install_wanted = false;
        installed = display.install();
        settings.start();
    }

    if (areas_wanted) {
        areas_wanted = false;
        display.set_areas(areas);
    }

    if (renew_wanted) {
        renew_wanted = false;
        display.renew();
    }

    if (installed) {
        settings.read();
        more_to_draw = display.show(settings.sign_wanted() ? wanted_sign : limit::NOTHING);
    }

    job_queued = false;
}

void queue_job()
{
    if (!job_queued) {
        job_queued = true;

        if (((ExecutorAdd)EXECUTOR_ADD)(executor, app, &display_job, 0, job_runnable) == -1) {
            job_queued = false;
        }
    }
}

// Waits until the display shows what is wanted, or cannot.
void draw_wanted()
{
    do {
        queue_job();
        rest(DRAW_MS);
    } while (running() && (job_queued || more_to_draw));
}

void draw(int sign)
{
    wanted_sign = sign;
    draw_wanted();
}

int sign_of(const Road &road)
{
    if (road.segment == limit::NO_SEGMENT || road.limit == 0 || road.limit == UNKNOWN_LIMIT) {
        return limit::DASHES;
    }

    int speed = road.limit * KM_H_PER_STEP;

    return speed <= HIGHEST_LIMIT || speed == limit::END_OF_LIMITS ? speed : limit::DASHES;
}

void log_areas()
{
    char text[140];
    snprintf(text, sizeof text,
             "display kind %u: frame %u, street %u, distance %u, unit %u, pictures %u %u, middle %d %d, half %d, "
             "instance %u",
             areas.kind, areas.frame, areas.street, areas.distance, areas.unit, areas.picture[0], areas.picture[1],
             areas.middle_x, areas.middle_y, areas.half, areas.instance);
    log_line(text);
}

bool start_display()
{
    risk_begins(STRIKES_FILE);
    install_wanted = true;
    draw(limit::NOTHING);
    rest(RISK_MS);

    if (running()) {
        risk_over(STRIKES_FILE);
    }

    return installed && !display.failed();
}

bool find_road(Navigation &navigation)
{
    if (!navigation.find()) {
        return false;
    }

    if (!navigation.read_areas(areas)) {
        log_line("the display's areas are not there yet");
        return false;
    }

    log_areas();
    areas_wanted = true;
    return true;
}

// The sign for the road the car is on; nothing while the navigation is not there.
int follow_road(Navigation &navigation)
{
    static bool found;
    static long tried_ms = now_ms() + ROAD_DELAY_MS - RETRY_MS;
    static int shown = limit::NOTHING;

    if (!found && now_ms() - tried_ms >= RETRY_MS) {
        tried_ms = now_ms();
        found = find_road(navigation);
    }

    Road road;
    memset(&road, 0, sizeof road);

    if (found && !navigation.read_road(road)) {
        found = false;
        shown = limit::NOTHING;
        log_line("road object gone");
    }

    if (!found) {
        return limit::NOTHING;
    }

    int sign = sign_of(road);

    if (sign != shown) {
        char text[100];
        snprintf(text, sizeof text, "limit %d from %u, attributes %03X, segment %u, street type %u", sign, road.limit,
                 road.attributes, road.segment, road.street);
        log_line(text);
        shown = sign;
    }

    return sign;
}

void *work(void *)
{
    Navigation navigation(&running);
    rest(START_DELAY_MS);
    long renewed_ms = now_ms();

    if (!start_display()) {
        log_line("no display: off");
        return 0;
    }

    while (running()) {
        int sign = follow_road(navigation);

        if (now_ms() - renewed_ms >= RENEW_MS) {
            renewed_ms = now_ms();
            renew_wanted = true;
        }

        // Also when nothing changed: the display may have been the navigation's for a while.
        draw(sign);
        rest(READ_MS);
    }

    return 0;
}

bool same_code()
{
    return memcmp((const void *)CURRENT_PROC_UNIT, CURRENT_PROC_UNIT_BYTES, sizeof CURRENT_PROC_UNIT_BYTES) == 0 &&
           memcmp((const void *)EXECUTOR_ADD, EXECUTOR_ADD_BYTES, sizeof EXECUTOR_ADD_BYTES) == 0;
}

void start()
{
    if (strikes(STRIKES_FILE) >= 2) {
        log_line("the last two uses did not end: off until it is installed again");
        return;
    }

    if (!same_code()) {
        log_line("not HmiMain B1107-501-1121A: off");
        return;
    }

    char *unit = (char *)((CurrentProcUnit)CURRENT_PROC_UNIT)();
    void *found = unit ? unit + EXECUTOR_OFFSET : 0;

    if (!found || *(unsigned long *)found != EXECUTOR_VTABLE) {
        log_line("no job queue on this thread: off");
        return;
    }

    for (unsigned i = 0; i < RUNNABLE_METHODS; i++) {
        job_methods[i] = &runnable_method;
    }

    job_runnable[0] = (unsigned long)job_methods;
    executor = found;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, THREAD_STACK);
    worker_started = pthread_create(&worker, &attributes, &work, 0) == 0;
    pthread_attr_destroy(&attributes);
    log_line(worker_started ? "started" : "no thread");
}

}

extern "C" void *limit_create(bmw::IDispatcher &dispatcher, const char *name, const bmw::Bundle &dependencies,
                              const bmw::Bundle &parameters)
{
    log_thread("create " PLUGIN_VERSION " built " __DATE__ " " __TIME__);
    app = new bmw::PluginApp(dispatcher, bmw::BasicString<char>(name), dependencies, parameters);

    if (!app) {
        log_line("no memory for PluginApp");
        return 0;
    }

    start();
    return app;
}

// The two functions put into HmiMain's tables stay there: HmiMain only
// destroys a plugin when it ends itself, and answers may still come.
extern "C" void limit_destroy(void *plugin)
{
    log_thread("destroy");
    ending = true;

    if (worker_started) {
        pthread_join(worker, 0);
    }

    delete static_cast<bmw::PluginApp *>(plugin);
    app = 0;
}

// HmiMain looks this object up by name after loading the library. The first
// three words are left zero, as working third-party plugins leave them.
extern "C" {

struct PluginAppInfo {
    unsigned reserved[3];
    void *(*create)(bmw::IDispatcher &, const char *, const bmw::Bundle &, const bmw::Bundle &);
    void (*destroy)(void *);
};

typedef char plugin_app_info_is_20_bytes[sizeof(PluginAppInfo) == 20 ? 1 : -1];

PluginAppInfo pluginAppInfo = {{0, 0, 0}, &limit_create, &limit_destroy};
}
