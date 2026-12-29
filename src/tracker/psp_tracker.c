#include "psplibrary/tracker.h"
#include "import.h"
#include "psplibrary/storage.h"

#include <stdio.h>
#include <string.h>

static void copy_string(char *destination, size_t size, const char *source)
{
    if (size == 0) return;
    if (source == NULL) source = "";
    snprintf(destination, size, "%s", source);
}

void pspl_tracker_init(pspl_tracker_t *tracker, pspl_library_t *library)
{
    if (tracker == NULL) return;
    tracker->library = library;
}

int pspl_psp_build_content_key(const pspl_psp_launch_info_t *info,
                               char out_key[PSPL_CONTENT_KEY_LEN])
{
    const char *identity;
    int written;
    if (info == NULL || out_key == NULL) return -1;
    identity = info->content_id;
    if (identity == NULL || identity[0] == '\0') return -2;
    written = snprintf(out_key, PSPL_CONTENT_KEY_LEN, "PSP:%s", identity);
    if (written < 0 || written >= PSPL_CONTENT_KEY_LEN) return -3;
    return 0;
}

static int ensure_game(pspl_tracker_t *tracker, pspl_platform_t platform,
                       const pspl_psp_launch_info_t *info,
                       const char *content_key, char out_game_id[PSPL_ID_LEN])
{
    pspl_game_t game;
    pspl_game_t *existing;
    if (pspl_make_game_id(platform, content_key, out_game_id) != 0) return -1;
    existing = pspl_library_find_game(tracker->library, out_game_id);
    if (existing != NULL) {
        if (info->title != NULL && info->title[0] != '\0') copy_string(existing->title, sizeof(existing->title), info->title);
        if (info->version != NULL && info->version[0] != '\0') copy_string(existing->version, sizeof(existing->version), info->version);
        if (info->file_present >= 0) existing->file_present = (uint8_t)info->file_present;
        if (info->cover_path != NULL && info->cover_path[0] != '\0') copy_string(existing->cover_path, sizeof(existing->cover_path), info->cover_path);
        return 0;
    }
    memset(&game, 0, sizeof(game));
    copy_string(game.id, sizeof(game.id), out_game_id);
    copy_string(game.title, sizeof(game.title), info->title != NULL && info->title[0] != '\0' ? info->title : "Unknown PSP game");
    copy_string(game.platform, sizeof(game.platform), pspl_platform_name(platform));
    copy_string(game.content_key, sizeof(game.content_key), content_key);
    copy_string(game.version, sizeof(game.version), info->version);
    if (info->file_present >= 0) game.file_present = (uint8_t)info->file_present;
    copy_string(game.cover_path, sizeof(game.cover_path), info->cover_path);
    return pspl_library_add_game(tracker->library, &game);
}

int pspl_psp_tracker_start(pspl_tracker_t *tracker,
                           const pspl_psp_launch_info_t *info,
                           char out_game_id[PSPL_ID_LEN])
{
    char content_key[PSPL_CONTENT_KEY_LEN];
    pspl_event_t event;
    int result;
    if (tracker == NULL || tracker->library == NULL || info == NULL) return -1;
    result = pspl_psp_build_content_key(info, content_key);
    if (result != 0) return result;
    result = ensure_game(tracker, PSPL_PLATFORM_PSP, info, content_key, out_game_id);
    if (result != 0) return result;
    event.type = tracker->library->active_game_id[0] == '\0' ? PSPL_EVENT_GAME_STARTED : PSPL_EVENT_GAME_SWITCHED;
    event.game_id = out_game_id;
    event.timestamp = info->timestamp;
    return pspl_library_handle_event(tracker->library, &event);
}

int pspl_psp_tracker_stop(pspl_tracker_t *tracker, uint32_t timestamp)
{
    pspl_event_t event;
    if (tracker == NULL || tracker->library == NULL) return -1;
    if (tracker->library->active_game_id[0] == '\0') return 0;
    event.type = PSPL_EVENT_GAME_STOPPED;
    event.game_id = tracker->library->active_game_id;
    event.timestamp = timestamp;
    return pspl_library_handle_event(tracker->library, &event);
}

/* 1 = added, 0 = already committed, negative = leave the journal for recovery.
 * The caller discards the in-memory batch on any error. */
int import_record(pspl_library_t *lib, const tracker_record *r)
{
    pspl_tracker_t tracker;
    pspl_psp_launch_info_t info = {0};
    pspl_game_t *game;
    pspl_platform_t platform;
    char key[PSPL_CONTENT_KEY_LEN], id[PSPL_ID_LEN], icon[PSPL_COVER_PATH_LEN];
    pspl_event_t event;
    size_t i, insert = lib->session_count;
    uint32_t first = 0, last = 0;
    if (!record_valid(r) || lib->active_game_id[0]) return -1;
    platform = (pspl_platform_t)r->platform;
    snprintf(key, sizeof(key), "%s:%s", pspl_platform_name(platform), r->disc_id);
    if (pspl_make_game_id(platform, key, id) != 0) return -1;
    game = pspl_library_find_game(lib, id);
    if (game) {
        for (i = lib->session_count; i; --i) {
            const pspl_session_t *s = &lib->sessions[i - 1];
            if (s->started_at < r->start || strcmp(s->game_id, id)) continue;
            if (s->started_at == r->start) return s->duration_seconds == r->seconds ? 0 : -1;
            insert = i - 1;
        }
        first = game->first_started_at;
        last = game->last_started_at;
    }
    if ((!game && lib->game_count >= PSPL_STORAGE_MAX_GAMES) ||
        lib->session_count >= PSPL_STORAGE_MAX_SESSIONS) return -1;
    if (platform <= PSPL_PLATFORM_PS1) record_icon_path(r, icon);
    else snprintf(icon, sizeof(icon), ICON_DIR "/%s-%s.png", pspl_platform_name(platform), r->disc_id);
    if ((!game || !game->cover_path[0]) && pspl_psp_path_present(icon) == 1)
        info.cover_path = icon;
    info.file_present = r->pbp_path[0] ? pspl_psp_path_present(r->pbp_path) : -1;
    if (r->start >= last) {
        info.title = r->title;
        info.version = r->version;
    }
    pspl_tracker_init(&tracker, lib);
    if (ensure_game(&tracker, platform, &info, key, id) != 0) return -1;
    event.game_id = id;
    event.timestamp = r->start;
    event.type = PSPL_EVENT_GAME_STARTED;
    if (pspl_library_handle_event(lib, &event) ||
        pspl_psp_tracker_stop(&tracker, r->start + r->seconds)) return -1;
    /* A delayed journal can predate an already imported session. History
     * reads this array backwards, so keep each game's records in time order. */
    if (insert < lib->session_count - 1) {
        pspl_session_t added = lib->sessions[lib->session_count - 1];
        memmove(&lib->sessions[insert + 1], &lib->sessions[insert],
                (lib->session_count - 1 - insert) * sizeof(added));
        lib->sessions[insert] = added;
    }
    game = pspl_library_find_game(lib, id);
    if (first && r->start < first) game->first_started_at = r->start;
    if (last > r->start) game->last_started_at = last;
    return 1;
}
