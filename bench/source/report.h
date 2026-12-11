/* Our64 bench: results log. Every line goes to the screen console, to UDP
 * (WHBLogUdp, port 4405) and into a buffer that report_save() writes to
 * sd:/wiiu/our64/bench-results.txt (REPORT_FILE). */
#ifndef OUR64_REPORT_H
#define OUR64_REPORT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void report_line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
bool report_save(void);
bool report_try_save(void); /* report_save, unless another save holds the lock: false then, without waiting */
uint32_t report_save_busy_ms(uint32_t *core); /* how long the save under way has held the save lock (0: none), and its core */
void report_continue(size_t keep); /* one file across starts, the oldest dropped past keep bytes */
void report_restart(void); /* saves, then empties the buffer; later saves append to the file (the sweep: no 256 KB cap) */
#ifndef OUR64_ROOT
#define OUR64_ROOT "wiiu/our64" /* make TEST=<name>: "wiiu/our64-<name>" (player/Makefile) */
#endif
const char *report_sd_root(void); /* "<sd mount>/wiiu/our64", or NULL when no SD */
double report_now_us(void);
uint32_t report_send_max_us(void);
uint32_t report_send_core_max_us(unsigned core); /* the same, per core of the sender */ /* the slowest line sent (UDP) since the last call, us */
#endif
