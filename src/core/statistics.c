#include "statistics.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

static void rank_game(pspl_summary_t *out, const pspl_game_t *game, uint64_t seconds)
{
    size_t i;
    if (!seconds) return;
    for (i = 0; i < PSPL_TOP_GAMES; ++i) {
        size_t n = PSPL_TOP_GAMES - i - 1;
        if (out->top[i] && (out->top_seconds[i] > seconds ||
            (out->top_seconds[i] == seconds && strcmp(out->top[i]->title, game->title) <= 0))) continue;
        memmove(out->top + i + 1, out->top + i, n * sizeof(*out->top));
        memmove(out->top_seconds + i + 1, out->top_seconds + i, n * sizeof(*out->top_seconds));
        out->top[i] = game;
        out->top_seconds[i] = seconds;
        break;
    }
}

void pspl_summarize(const pspl_library_t *lib, pspl_platform_t filter, pspl_summary_t *out)
{
    size_t i;
    memset(out, 0, sizeof(*out));
    for (i = 0; i < lib->game_count; ++i) {
        const pspl_game_t *game = &lib->games[i];
        if (filter != PSPL_PLATFORM_ALL && pspl_platform_from_name(game->platform) != filter) continue;
        ++out->games;
        out->seconds += game->total_seconds;
        out->sessions += game->session_count;
        rank_game(out, game, game->total_seconds);
    }
}

static int newest_first(const void *a, const void *b)
{
    const activity_row *x = a, *y = b;
    uint32_t l = x->session->started_at, r = y->session->started_at;
    return l > r ? -1 : l < r ? 1 : strcmp(x->game->id, y->game->id);
}

typedef struct {
    const pspl_game_t *game;
    uint64_t seconds;
} game_total;

static int by_id(const void *a, const void *b)
{
    const game_total *x = a, *y = b;
    return strcmp(x->game->id, y->game->id);
}

static int find_id(const void *id, const void *entry)
{
    return strcmp(id, ((const game_total *)entry)->game->id);
}

static int leap(int year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

/* Civil days, not elapsed 24-hour spans. Monday is column zero. */
static int first_day(int month)
{
    static const int before[] = {0,31,59,90,120,151,181,212,243,273,304,334};
    int y = month / 12 - 1, m = month % 12;
    return 365*y + y/4 - y/100 + y/400 + before[m] + (m >= 2 && leap(y+1));
}

int stats_month(uint32_t stamp)
{
    time_t t = (time_t)stamp;
    struct tm *d = localtime(&t);
    return d ? (d->tm_year + 1900) * 12 + d->tm_mon : 0;
}

void activity_free(activity_report *out)
{
    free(out->rows);
    memset(out, 0, sizeof(*out));
}

/* Assign a session to its local start date, matching the per-game history.
 * A recorded duration excludes sleep, so the exact timeline is unavailable. */
int activity_build(const pspl_library_t *lib, pspl_platform_t filter, stats_period period,
                   uint32_t now, int month, activity_report *out)
{
    size_t i, games = 0;
    game_total *totals;
    uint64_t day_total = 0;
    int start = 0, end = 0, last = -1, min_year = 0, max_year = 0;
    unsigned run = 0;
    uint32_t run_end = 0;
    time_t clock = (time_t)now;
    struct tm *d = localtime(&clock);
    int today, current;
    activity_free(out);
    if (!d || period >= STATS_PERIODS) return -1;
    current = (d->tm_year + 1900) * 12 + d->tm_mon;
    today = first_day(current) + d->tm_mday - 1;
    out->weekday = today % 7;
    out->month = current;
    if (period == STATS_MONTH) {
        if (month >= 1970 * 12 && month <= current) out->month = month;
        start = first_day(out->month);
        end = first_day(out->month + 1);
        out->first_weekday = start % 7;
        out->bins = (unsigned)(end - start);
    } else if (period == STATS_YEAR) {
        start = first_day(current - current % 12);
        end = first_day(current - current % 12 + 12);
        out->bins = 12;
    } else if (period == STATS_WEEK || period == STATS_TODAY) {
        start = today - (period == STATS_WEEK ? 6 : 0);
        end = today + 1;
        out->bins = period == STATS_WEEK ? 7 : 24;
    }
    if (period == STATS_ALL) pspl_summarize(lib, filter, &out->totals);
    if (!lib->session_count || !lib->game_count) return 0;
    /* Index games only while building a report. A history of N sessions
     * should not need N full passes through the library. */
    totals = calloc(lib->game_count, sizeof(*totals));
    if (!totals) return -1;
    for (i = 0; i < lib->game_count; ++i) {
        const pspl_game_t *g = lib->games + i;
        if (filter == PSPL_PLATFORM_ALL || pspl_platform_from_name(g->platform) == filter)
            totals[games++].game = g;
    }
    if (!games) { free(totals); return 0; }
    qsort(totals, games, sizeof(*totals), by_id);
    out->rows = calloc(lib->session_count, sizeof(*out->rows));
    if (!out->rows) { free(totals); return -1; }
    for (i = 0; i < lib->session_count; ++i) {
        const pspl_session_t *s = &lib->sessions[i];
        game_total *g;
        int year, day;
        if (!s->duration_seconds || !s->started_at) continue;
        g = bsearch(s->game_id, totals, games, sizeof(*totals), find_id);
        if (!g) continue;
        clock = (time_t)s->started_at;
        d = localtime(&clock);
        if (!d) continue;
        year = d->tm_year + 1900;
        day = first_day(year * 12) + d->tm_yday;
        if (period != STATS_ALL && (day < start || day >= end || day > today)) continue;
        if (!min_year || year < min_year) min_year = year;
        if (year > max_year) max_year = year;
        out->rows[out->count].game = g->game;
        out->rows[out->count++].session = s;
        out->seconds += s->duration_seconds;
        if (period != STATS_ALL) {
            unsigned bin = period == STATS_TODAY ? (unsigned)d->tm_hour :
                           period == STATS_YEAR ? (unsigned)d->tm_mon : (unsigned)(day - start);
            g->seconds += s->duration_seconds;
            out->bars[bin] += s->duration_seconds;
        }
    }
    if (period != STATS_ALL) {
        out->totals.sessions = out->count;
        out->totals.seconds = out->seconds;
        for (i = 0; i < games; ++i) {
            if (totals[i].seconds) ++out->totals.games;
            rank_game(&out->totals, totals[i].game, totals[i].seconds);
        }
    }
    free(totals);
    if (!out->count) return 0;
    if (period == STATS_ALL) {
        out->first_year = min_year;
        if (min_year == max_year) out->bins = 12;
        else {
            out->year_step = (max_year - min_year) / 16 + 1;
            out->bins = (unsigned)((max_year - min_year) / out->year_step + 1);
        }
    }
    qsort(out->rows, out->count, sizeof(*out->rows), newest_first);
    for (i = 0; i < out->count; ++i) {
        const pspl_session_t *s = out->rows[i].session;
        int day;
        clock = (time_t)s->started_at;
        d = localtime(&clock);
        day = first_day((1900 + d->tm_year) * 12) + d->tm_yday;
        if (period == STATS_ALL) {
            int bin = out->year_step ? (1900 + d->tm_year - min_year) / out->year_step : d->tm_mon;
            out->bars[bin] += s->duration_seconds;
        }
        if (s->duration_seconds > out->rows[out->longest].session->duration_seconds) out->longest = i;
        if (day != last) {
            ++out->days;
            day_total = 0;
            if (last != day + 1) { run = 0; run_end = s->started_at; }
            if (++run > out->streak) {
                out->streak = run;
                out->streak_start = s->started_at;
                out->streak_end = run_end;
            }
            last = day;
        }
        day_total += s->duration_seconds;
        if (day_total > out->best_seconds) {
            out->best_seconds = day_total;
            out->best_day = s->started_at;
        }
    }
    return 0;
}

/* Imported aggregate counts may include sessions without history records. */
size_t pspl_history(const pspl_library_t *library, const char *id, size_t offset,
                    const pspl_session_t *rows[PSPL_HISTORY_ROWS])
{
    size_t i, count = 0;
    for (i = library->session_count; i > 0; --i) {
        const pspl_session_t *session = &library->sessions[i - 1];
        if (strcmp(session->game_id, id) != 0) continue;
        if (count >= offset && count - offset < PSPL_HISTORY_ROWS)
            rows[count - offset] = session;
        ++count;
    }
    return count;
}
