#ifndef PSPL_STATISTICS_H
#define PSPL_STATISTICS_H

#include "psplibrary/core.h"

#define PSPL_TOP_GAMES 5
#define PSPL_HISTORY_ROWS 4

/* Transient views. The library owns the records and their strings. */
typedef struct {
    uint64_t seconds;
    uint64_t sessions;
    size_t games;
    const pspl_game_t *top[PSPL_TOP_GAMES];
} pspl_summary_t;

void pspl_summarize(const pspl_library_t *library, pspl_platform_t filter, pspl_summary_t *out);
size_t pspl_history(const pspl_library_t *library, const char *id, size_t offset,
                    const pspl_session_t *rows[PSPL_HISTORY_ROWS]);

#endif
