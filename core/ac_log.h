/* Why things failed to load, counted per distinct message, for the report the user sends back. */
#ifndef AC_LOG_H
#define AC_LOG_H
#include <stdint.h>

void ac_note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void ac_note_reset(void);
/* Calls `fn` for each message in order of first appearance; returns how many notes did not fit. */
uint32_t ac_note_each(void (*fn)(void *ctx, const char *text, uint32_t count), void *ctx);
#endif
