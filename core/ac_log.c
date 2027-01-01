#include "ac_log.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define NOTES 48
#define LENGTH 112
static struct { char text[LENGTH]; uint32_t count; } note[NOTES];
static uint32_t used, dropped;

void ac_note(const char *fmt, ...) {
    char text[LENGTH];
    va_list a;
    va_start(a, fmt);
    vsnprintf(text, sizeof text, fmt, a);
    va_end(a);
    for (uint32_t i = 0; i < used; i++)
        if (!strcmp(note[i].text, text)) { note[i].count++; return; }
    if (used == NOTES) { dropped++; return; }
    memcpy(note[used].text, text, sizeof text);
    note[used++].count = 1;
}

void ac_note_reset(void) { used = dropped = 0; }

uint32_t ac_note_each(void (*fn)(void *ctx, const char *text, uint32_t count), void *ctx) {
    for (uint32_t i = 0; i < used; i++) fn(ctx, note[i].text, note[i].count);
    return dropped;
}
