#include "statistics.h"

#include <string.h>

void pspl_summarize(const pspl_library_t *library, pspl_platform_t filter, pspl_summary_t *out)
{
    size_t i;
    memset(out, 0, sizeof(*out));
    for (i = 0; i < library->game_count; ++i) {
        const pspl_game_t *game = &library->games[i];
        size_t j;
        if (filter != PSPL_PLATFORM_ALL && pspl_platform_from_name(game->platform) != filter)
            continue;
        ++out->games;
        out->seconds += game->total_seconds;
        out->sessions += game->session_count;
        if (game->total_seconds == 0) continue;
        for (j = 0; j < PSPL_TOP_GAMES; ++j) {
            const pspl_game_t *other = out->top[j];
            if (other == NULL || game->total_seconds > other->total_seconds ||
                (game->total_seconds == other->total_seconds && strcmp(game->title, other->title) < 0)) {
                memmove(out->top + j + 1, out->top + j,
                        (PSPL_TOP_GAMES - j - 1) * sizeof(out->top[0]));
                out->top[j] = game;
                break;
            }
        }
    }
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
