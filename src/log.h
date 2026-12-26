#ifndef LIMIT_LOG_H
#define LIMIT_LOG_H

namespace limit {

const char LOG_DIR[] = "/mnt/hbdebug/limit";

// Milliseconds of the monotonic clock.
long now_ms();

// Adds a line with the time to the log on the hard disk, from any thread.
void log_line(const char *text);

// The same, with the calling thread's number.
void log_thread(const char *what);

}

#endif
