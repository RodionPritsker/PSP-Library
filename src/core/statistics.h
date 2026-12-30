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
    uint64_t top_seconds[PSPL_TOP_GAMES];
} pspl_summary_t;

typedef enum {
    STATS_ALL, STATS_WEEK, STATS_MONTH, STATS_YEAR, STATS_TODAY, STATS_PERIODS
} stats_period;

typedef struct {
    const pspl_session_t *session;
    const pspl_game_t *game;
} activity_row;

/* Transient, zero-initialized by the caller. Month = year * 12 + zero-based month. */
typedef struct {
    pspl_summary_t totals;
    activity_row *rows;
    size_t count, longest;
    uint64_t seconds, best_seconds, bars[31];
    uint32_t best_day, streak_start, streak_end;
    unsigned streak, days, bins;
    int month, first_weekday, first_year, year_step, weekday;
} activity_report;

int stats_month(uint32_t stamp);
int activity_build(const pspl_library_t *lib, pspl_platform_t filter, stats_period period,
                   uint32_t now, int month, activity_report *out);
void activity_free(activity_report *out);

void pspl_summarize(const pspl_library_t *library, pspl_platform_t filter, pspl_summary_t *out);
size_t pspl_history(const pspl_library_t *library, const char *id, size_t offset,
                    const pspl_session_t *rows[PSPL_HISTORY_ROWS]);

#endif
