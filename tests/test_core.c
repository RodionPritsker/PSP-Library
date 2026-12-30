#include "psplibrary/core.h"
#include "psplibrary/storage.h"
#include "psplibrary/tracker.h"
#include "psplibrary/navigation.h"
#include "psplibrary/demo.h"
#include "psplibrary/theme.h"
#include "psplibrary/theme_config.h"
#include "../src/core/preferences.h"
#include "psplibrary/text_layout.h"
#include "../src/core/statistics.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint32_t local_hour(int year, int month, int day, int hour)
{
    struct tm t = {0};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_isdst = -1;
    return (uint32_t)mktime(&t);
}

static void make_game(pspl_game_t *game, pspl_platform_t platform, const char *title, const char *key)
{
    memset(game, 0, sizeof(*game));
    assert(pspl_make_game_id(platform, key, game->id) == 0);
    snprintf(game->title, sizeof(game->title), "%s", title);
    snprintf(game->platform, sizeof(game->platform), "%s", pspl_platform_name(platform));
    snprintf(game->content_key, sizeof(game->content_key), "%s", key);
}

static void test_ids_and_sorting(void)
{
    char first[PSPL_ID_LEN];
    char second[PSPL_ID_LEN];
    pspl_library_t library;
    pspl_game_t game;
    size_t indices[4];
    int count;

    assert(pspl_make_game_id(PSPL_PLATFORM_GBA, "same-rom|US|1.0", first) == 0);
    assert(pspl_make_game_id(PSPL_PLATFORM_GBA, "same-rom|US|1.0", second) == 0);
    assert(strcmp(first, second) == 0);
    assert(pspl_make_game_id(PSPL_PLATFORM_GBA, "same-rom|US|1.1", second) == 0);
    assert(strcmp(first, second) != 0);

    pspl_library_init(&library);
    make_game(&game, PSPL_PLATFORM_PS1, "Charlie", "c"); game.total_seconds = 30; game.last_started_at = 100; assert(pspl_library_add_game(&library, &game) == 0);
    make_game(&game, PSPL_PLATFORM_PSP, "Bravo", "b"); game.total_seconds = 90; game.last_started_at = 200; assert(pspl_library_add_game(&library, &game) == 0);
    make_game(&game, PSPL_PLATFORM_GBA, "Alpha", "a"); game.total_seconds = 60; game.last_started_at = 300; assert(pspl_library_add_game(&library, &game) == 0);
    count = pspl_library_filter_sort(&library, PSPL_PLATFORM_GBA, PSPL_SORT_TITLE, indices, 4);
    assert(count == 1 && strcmp(library.games[indices[0]].title, "Alpha") == 0);
    count = pspl_library_filter_sort(&library, PSPL_PLATFORM_ALL, PSPL_SORT_TITLE, indices, 4);
    assert(count == 3 && strcmp(library.games[indices[0]].title, "Alpha") == 0 &&
           strcmp(library.games[indices[1]].title, "Bravo") == 0);
    count = pspl_library_filter_sort(&library, PSPL_PLATFORM_ALL, PSPL_SORT_TOTAL_TIME, indices, 4);
    assert(count == 3 && strcmp(library.games[indices[0]].title, "Bravo") == 0);
    count = pspl_library_filter_sort(&library, PSPL_PLATFORM_ALL, PSPL_SORT_LAST_PLAYED, indices, 4);
    assert(count == 3 && strcmp(library.games[indices[0]].title, "Alpha") == 0);
    pspl_library_free(&library);
}

static void test_navigation(void)
{
    pspl_library_t library;
    pspl_navigation_t navigation;
    pspl_game_t game;
    size_t indices[16];
    size_t count;
    char persona_id[PSPL_ID_LEN];
    char fusion_id[PSPL_ID_LEN];

    pspl_library_init(&library);
    make_game(&game, PSPL_PLATFORM_PSP, "Peace Walker", "peace-walker");
    assert(pspl_library_add_game(&library, &game) == 0);
    make_game(&game, PSPL_PLATFORM_PSP, "Persona 3 Portable", "persona-3");
    assert(pspl_library_add_game(&library, &game) == 0);
    make_game(&game, PSPL_PLATFORM_GBA, "Metroid Fusion", "metroid-fusion");
    assert(pspl_library_add_game(&library, &game) == 0);

    pspl_navigation_init(&navigation);

    assert(pspl_navigation_refresh(&navigation, &library, indices,
                                   sizeof(indices) / sizeof(indices[0]), &count) == 0);
    assert(count == 3);
    navigation.selected = 2;
    pspl_navigation_move(&navigation, &library, indices, count, 0);
    strcpy(persona_id, library.games[indices[navigation.selected]].id);

    /* A: ALL -> PSP carries the current game_id, even if PSP has a different first item. */
    assert(pspl_navigation_change_filter(&navigation, 1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_PSP);
    assert(strcmp(library.games[indices[navigation.selected]].id, persona_id) == 0);

    /* B: PSP -> ALL carries the same game_id back. */
    assert(pspl_navigation_change_filter(&navigation, -1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_ALL);
    assert(strcmp(library.games[indices[navigation.selected]].id, persona_id) == 0);

    /* C: each platform remembers its own selection when the current game is absent. */
    assert(pspl_navigation_change_filter(&navigation, 1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    navigation.selected = 0;
    pspl_navigation_move(&navigation, &library, indices, count, PSPL_NAV_DOWN);
    strcpy(persona_id, library.games[indices[navigation.selected]].id);
    assert(pspl_navigation_change_filter(&navigation, 1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_PS1);
    assert(count == 0 && navigation.selected == 0);
    assert(pspl_navigation_change_filter(&navigation, 1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_GBA);
    assert(count == 1);
    strcpy(fusion_id, library.games[indices[navigation.selected]].id);
    assert(pspl_navigation_change_filter(&navigation, -1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_PS1 && count == 0);
    assert(pspl_navigation_change_filter(&navigation, -1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_PSP);
    assert(strcmp(library.games[indices[navigation.selected]].id, persona_id) == 0);
    assert(pspl_navigation_change_filter(&navigation, 1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_PS1 && count == 0);
    assert(pspl_navigation_change_filter(&navigation, 1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_GBA);
    assert(strcmp(library.games[indices[navigation.selected]].id, fusion_id) == 0);

    /* D/E: sort and view changes keep the identity and use the new linear position. */
    assert(pspl_navigation_change_filter(&navigation, -1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(pspl_navigation_change_filter(&navigation, -1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(pspl_navigation_change_filter(&navigation, -1, &library, indices,
                                         sizeof(indices) / sizeof(indices[0]),
                                         count, &count) == 0);
    assert(navigation.filter == PSPL_PLATFORM_ALL);
    navigation.selected = 1;
    pspl_navigation_move(&navigation, &library, indices, count, 0);
    strcpy(persona_id, library.games[indices[navigation.selected]].id);
    assert(pspl_navigation_change_sort(&navigation, &library, indices,
                                       sizeof(indices) / sizeof(indices[0]),
                                       count, &count) == 0);
    assert(strcmp(library.games[indices[navigation.selected]].id, persona_id) == 0);
    pspl_navigation_toggle_view(&navigation);
    assert(strcmp(library.games[indices[navigation.selected]].id, persona_id) == 0);

    /* F: an unavailable saved id falls back to a valid first item. */
    strcpy(navigation.selected_ids[PSPL_PLATFORM_ALL], "missing-id");
    assert(pspl_navigation_refresh(&navigation, &library, indices,
                                   sizeof(indices) / sizeof(indices[0]), &count) == 0);
    assert(count == 3 && navigation.selected < count);

    pspl_library_free(&library);
}

static void test_adjacent_filters(void)
{
    pspl_library_t library;
    pspl_navigation_t nav;
    size_t indices[5], count = 0;
    pspl_demo_populate(&library, 1700000000U);
    pspl_navigation_init(&nav);
    assert(pspl_navigation_refresh(&nav, &library, indices, 5, &count) == 0);
    assert(pspl_navigation_change_filter(&nav, -1, &library, indices, 5, count, &count) == 0);
    assert(nav.filter == PSPL_PLATFORM_OTHER && count == 0);
    assert(pspl_navigation_change_filter(&nav, 1, &library, indices, 5, count, &count) == 0);
    assert(nav.filter == PSPL_PLATFORM_ALL && count == 5);
    assert(pspl_navigation_change_filter(&nav, 1, &library, indices, 5, count, &count) == 0);
    pspl_navigation_move(&nav, &library, indices, count, PSPL_NAV_RIGHT);
    assert(nav.selected == 1 && count == 2);
    assert(pspl_navigation_change_filter(&nav, 1, &library, indices, 5, count, &count) == 0);
    assert(nav.filter == PSPL_PLATFORM_PS1 && count == 1);
    assert(pspl_navigation_change_filter(&nav, -1, &library, indices, 5, count, &count) == 0);
    assert(nav.filter == PSPL_PLATFORM_PSP && nav.selected == 1);
    pspl_library_free(&library);
}

static size_t move_index(int grid, size_t current, size_t count, unsigned int direction)
{
    pspl_navigation_t navigation;
    pspl_navigation_init(&navigation);
    navigation.grid = grid;
    navigation.selected = current;
    pspl_navigation_move(&navigation, NULL, NULL, count, direction);
    return navigation.selected;
}

static void test_page_navigation(void)
{
    static const size_t counts[] = { 5, 6, 7, 12, 13, 100 };
    static const unsigned int directions[] = {
        PSPL_NAV_UP, PSPL_NAV_DOWN, PSPL_NAV_LEFT, PSPL_NAV_RIGHT
    };
    size_t scenario;

    for (scenario = 0; scenario < sizeof(counts) / sizeof(counts[0]); ++scenario) {
        int visited[100] = { 0 };
        size_t queue[100];
        size_t head = 0;
        size_t tail = 0;
        size_t current;
        size_t direction_index;
        size_t visited_count = 0;
        size_t count = counts[scenario];

        visited[0] = 1;
        queue[tail++] = 0;
        ++visited_count;
        while (head < tail) {
            current = queue[head++];
            for (direction_index = 0; direction_index < 4; ++direction_index) {
                size_t next = current;
                next = move_index(1, next, count, directions[direction_index]);
                assert(next < count);
                if (!visited[next]) {
                    visited[next] = 1;
                    queue[tail++] = next;
                    ++visited_count;
                }
            }
        }
        assert(visited_count == count);

        if (count == 7) {
            current = 5;
            current = move_index(1, current, count, PSPL_NAV_RIGHT);
            assert(current == 6);
            current = move_index(1, current, count, PSPL_NAV_LEFT);
            assert(current == 5);
        }
        if (count == 13) {
            current = 9;
            current = move_index(1, current, count, PSPL_NAV_DOWN);
            assert(current == 12);
            current = move_index(1, current, count, PSPL_NAV_UP);
            assert(current == 9);
        }
    }

    {
        size_t selected = 0;
        size_t i;
        for (i = 0; i < 99; ++i)
            selected = move_index(0, selected, 100, PSPL_NAV_DOWN);
        assert(selected == 99);
        for (i = 0; i < 99; ++i)
            selected = move_index(0, selected, 100, PSPL_NAV_UP);
        assert(selected == 0);
    }
}

static void test_navigation_repeat(void)
{
    pspl_navigation_repeat_t repeat;

    pspl_navigation_repeat_init(&repeat);
    assert(pspl_navigation_repeat(&repeat, PSPL_NAV_RIGHT, 0) == PSPL_NAV_RIGHT);
    assert(pspl_navigation_repeat(&repeat, PSPL_NAV_RIGHT, 279999) == 0);
    assert(pspl_navigation_repeat(&repeat, PSPL_NAV_RIGHT, 280000) == PSPL_NAV_RIGHT);
    assert(pspl_navigation_repeat(&repeat, PSPL_NAV_RIGHT, 384999) == 0);
    assert(pspl_navigation_repeat(&repeat, PSPL_NAV_RIGHT, 385000) == PSPL_NAV_RIGHT);
    assert(pspl_navigation_repeat(&repeat, 0, 390000) == 0);
    assert(pspl_navigation_repeat(&repeat, 0, 500000) == 0);
    assert(pspl_navigation_repeat(&repeat, PSPL_NAV_RIGHT, 500001) == PSPL_NAV_RIGHT);
}

static void test_events(void)
{
    pspl_library_t library;
    pspl_game_t game;
    pspl_event_t event;

    pspl_library_init(&library);
    make_game(&game, PSPL_PLATFORM_PSP, "A", "a"); assert(pspl_library_add_game(&library, &game) == 0);
    make_game(&game, PSPL_PLATFORM_PSP, "B", "b"); assert(pspl_library_add_game(&library, &game) == 0);
    event.type = PSPL_EVENT_GAME_STARTED; event.game_id = library.games[0].id; event.timestamp = 100;
    assert(pspl_library_handle_event(&library, &event) == 0);
    event.timestamp = 150;
    assert(pspl_library_handle_event(&library, &event) == 0);
    assert(library.games[0].first_started_at == 100 && library.games[0].last_started_at == 100);
    event.type = PSPL_EVENT_GAME_STOPPED; event.game_id = library.games[1].id; event.timestamp = 155;
    assert(pspl_library_handle_event(&library, &event) == -4);
    event.type = PSPL_EVENT_GAME_STOPPED; event.game_id = library.games[0].id; event.timestamp = 160;
    assert(pspl_library_handle_event(&library, &event) == 0);
    assert(library.games[0].total_seconds == 60 && library.games[0].session_count == 1);
    event.timestamp = 200;
    assert(pspl_library_handle_event(&library, &event) == 0);
    assert(library.games[0].total_seconds == 60 && library.games[0].session_count == 1);
    event.type = PSPL_EVENT_GAME_STARTED; event.game_id = library.games[0].id; event.timestamp = 300;
    assert(pspl_library_handle_event(&library, &event) == 0);
    event.type = PSPL_EVENT_GAME_STOPPED; event.timestamp = 350;
    assert(pspl_library_handle_event(&library, &event) == 0);
    assert(library.games[0].total_seconds == 110 && library.games[0].session_count == 2);
    event.type = PSPL_EVENT_GAME_SWITCHED; event.game_id = library.games[0].id; event.timestamp = 200;
    assert(pspl_library_handle_event(&library, &event) == 0);
    event.timestamp = 220;
    assert(pspl_library_handle_event(&library, &event) == 0);
    event.type = PSPL_EVENT_GAME_SWITCHED; event.game_id = library.games[1].id; event.timestamp = 260;
    assert(pspl_library_handle_event(&library, &event) == 0);
    event.type = PSPL_EVENT_GAME_STOPPED; event.timestamp = 300;
    assert(pspl_library_handle_event(&library, &event) == 0);
    assert(library.games[0].total_seconds == 170 && library.games[1].total_seconds == 40);
    assert(library.games[0].session_count == 3 && library.games[1].session_count == 1);
    assert(library.session_count == 4);
    library.games[0].total_seconds = UINT32_MAX - 1;
    library.games[0].session_count = UINT32_MAX;
    event.game_id = library.games[0].id;
    event.type = PSPL_EVENT_GAME_STARTED;
    assert(pspl_library_handle_event(&library, &event) == 0);
    event.timestamp += 45;
    event.type = PSPL_EVENT_GAME_STOPPED;
    assert(pspl_library_handle_event(&library, &event) == 0);
    assert(library.games[0].total_seconds == UINT32_MAX);
    assert(library.games[0].session_count == UINT32_MAX);
    pspl_library_free(&library);
}

static void test_statistics(void)
{
    pspl_library_t library;
    pspl_summary_t summary;
    const pspl_session_t *rows[PSPL_HISTORY_ROWS];
    pspl_game_t game;
    size_t i;
    pspl_demo_populate(&library, 1700000000U);
    pspl_summarize(&library, PSPL_PLATFORM_ALL, &summary);
    assert(summary.games == 5 && summary.sessions == 15 && summary.seconds == 51U * 3600U);
    assert(summary.top[0] == &library.games[0] && summary.top[4] == &library.games[3]);
    pspl_summarize(&library, PSPL_PLATFORM_PSP, &summary);
    assert(summary.games == 2 && summary.sessions == 6 && summary.seconds == 33U * 3600U);
    assert(summary.top[1] == &library.games[1] && summary.top[2] == NULL);
    pspl_summarize(&library, PSPL_PLATFORM_GB, &summary);
    assert(!summary.games && !summary.sessions && !summary.seconds && !summary.top[0]);
    for (i = 0; i < 2; ++i) {
        pspl_event_t event = { PSPL_EVENT_GAME_STARTED, library.games[0].id, 1700000000U + (uint32_t)i * 60U };
        assert(pspl_library_handle_event(&library, &event) == 0);
        event.timestamp += 45;
        event.type = PSPL_EVENT_GAME_STOPPED;
        assert(pspl_library_handle_event(&library, &event) == 0);
    }
    assert(pspl_history(&library, library.games[0].id, 0, rows) == 5);
    assert(rows[0]->started_at == 1700000060U && rows[1]->duration_seconds == 45);
    assert(rows[3] == &library.sessions[1]);
    assert(pspl_history(&library, library.games[0].id, 4, rows) == 5 && rows[0] == library.sessions);
    make_game(&game, PSPL_PLATFORM_PSP, "A", "A");
    game.total_seconds = game.session_count = UINT32_MAX;
    assert(pspl_library_add_game(&library, &game) == 0);
    pspl_summarize(&library, PSPL_PLATFORM_ALL, &summary);
    assert(summary.seconds > UINT32_MAX && summary.sessions > UINT32_MAX);
    assert(summary.top[0] == &library.games[5] && summary.top[4] == &library.games[4]);
    pspl_library_free(&library);
}

static void test_activity(void)
{
    pspl_library_t lib;
    pspl_game_t g;
    activity_report a = {0};
    uint32_t now = local_hour(2024, 3, 1, 16);
    uint32_t times[] = {now, local_hour(2024, 2, 28, 12), local_hour(2024, 2, 29, 11),
                        local_hour(2023, 12, 31, 23), local_hour(2024, 2, 29, 23),
                        local_hour(2024, 2, 23, 18), local_hour(2024, 2, 24, 11)};
    unsigned durations[] = {60, 120, 45, 70, 4000, 100, 30};
    size_t i;
    pspl_library_init(&lib);
    assert(!activity_build(&lib, PSPL_PLATFORM_ALL, STATS_ALL, now, 0, &a) && !a.count);
    make_game(&g, PSPL_PLATFORM_PSP, "A", "A");
    g.total_seconds = 5000; /* Legacy counters can exceed the recorded history. */
    assert(!pspl_library_add_game(&lib, &g));
    make_game(&g, PSPL_PLATFORM_GBA, "B", "B");
    assert(!pspl_library_add_game(&lib, &g));
    for (i = 0; i < sizeof(times)/sizeof(*times); ++i) {
        pspl_session_t s = {{0}, times[i], times[i] + durations[i], durations[i]};
        strcpy(s.game_id, lib.games[i%2].id);
        assert(!pspl_library_append_session(&lib, &s));
    }
    assert(!activity_build(&lib, PSPL_PLATFORM_ALL, STATS_ALL, now, 0, &a));
    assert(a.count == 7 && a.days == 6 && a.totals.seconds == 5000 && a.seconds == 4425);
    assert(a.bins == 2 && a.first_year == 2023 && a.bars[0] == 70 && a.bars[1] == 4355);
    assert(a.rows[0].session == &lib.sessions[0] && a.rows[6].session == &lib.sessions[3]);
    assert(a.best_seconds == 4045 && a.streak == 3 && a.streak_end == now);
    assert(a.streak_start == times[1]);
    assert(a.rows[a.longest].session->duration_seconds == 4000);
    assert(!activity_build(&lib, PSPL_PLATFORM_ALL, STATS_WEEK, now, 0, &a));
    assert(a.totals.seconds == 4255 && a.totals.games == 2 && a.count == 5);
    assert(a.bars[0] == 30 && a.bars[5] == 4045 && a.bars[6] == 60);
    assert(a.totals.top_seconds[0] == 4135 && a.totals.top_seconds[1] == 120);
    assert(!activity_build(&lib, PSPL_PLATFORM_ALL, STATS_MONTH, now, stats_month(now)-1, &a));
    assert(a.bins == 29 && a.first_weekday == 3 && a.bars[28] == 4045 && a.streak == 2);
    assert(!activity_build(&lib, PSPL_PLATFORM_ALL, STATS_TODAY, now, 0, &a));
    assert(a.count == 1 && a.bars[16] == 60 && a.bins == 24);
    assert(!activity_build(&lib, PSPL_PLATFORM_GBA, STATS_YEAR, now, 0, &a));
    assert(a.count == 2 && a.bars[1] == 220 && a.totals.top[0] == &lib.games[1]);
    assert(!activity_build(&lib, PSPL_PLATFORM_GB, STATS_ALL, now, 0, &a));
    assert(!a.count && !a.totals.games && !a.streak);
    activity_free(&a);
    pspl_library_free(&lib);
    puts("Activity periods, leap day, chronology, streaks and platform totals: OK");
}

static void corrupt_first_byte(const char *path)
{
    FILE *file = fopen(path, "r+b");
    int value;
    assert(file != NULL);
    value = fgetc(file);
    assert(value != EOF);
    assert(fseek(file, 0, SEEK_SET) == 0);
    assert(fputc(value == 'P' ? 'X' : 'P', file) != EOF);
    assert(fclose(file) == 0);
}

static void copy_prefix(const char *source_path, const char *destination_path, size_t length)
{
    unsigned char buffer[64];
    FILE *source = fopen(source_path, "rb");
    FILE *destination;
    size_t read_count;
    assert(source != NULL && length <= sizeof(buffer));
    read_count = fread(buffer, 1, length, source);
    assert(read_count == length);
    assert(fclose(source) == 0);
    destination = fopen(destination_path, "wb");
    assert(destination != NULL);
    assert(fwrite(buffer, 1, length, destination) == length);
    assert(fclose(destination) == 0);
}

static uint32_t test_crc32(const unsigned char *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFU;
    size_t i;
    int bit;
    for (i = 0; i < length; ++i) {
        crc ^= data[i];
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320U & (uint32_t)-(int)(crc & 1U));
    }
    return ~crc;
}

static void write_legacy_v1_database(const char *path)
{
    char old_id_1[PSPL_ID_LEN];
    char old_id_2[PSPL_ID_LEN];
    char payload[4096];
    size_t used;
    int written;
    FILE *file;
    assert(pspl_make_game_id(PSPL_PLATFORM_PSP, "PSP:ULUS-10509:1.00", old_id_1) == 0);
    assert(pspl_make_game_id(PSPL_PLATFORM_PSP, "PSP:ULUS-10509:1.01", old_id_2) == 0);
    written = snprintf(payload, sizeof(payload),
                       "PSPLIB 1\nGAMES 2\n"
                       "G|%s|Peace Walker|PSP|PSP:ULUS-10509:1.00|60|1|100|100|1|\n"
                       "G|%s|Peace Walker|PSP|PSP:ULUS-10509:1.01|90|1|200|200|0|\n"
                       "SESSIONS 2\n"
                       "S|%s|100|160|60\n"
                       "S|%s|200|290|90\n",
                       old_id_1, old_id_2, old_id_1, old_id_2);
    assert(written > 0 && (size_t)written < sizeof(payload));
    used = (size_t)written;
    written = snprintf(payload + used, sizeof(payload) - used, "CHECKSUM %08lX\n",
                       (unsigned long)test_crc32((const unsigned char *)payload, used));
    assert(written > 0 && (size_t)written < sizeof(payload) - used);
    file = fopen(path, "wb");
    assert(file != NULL);
    assert(fwrite(payload, 1, used + (size_t)written, file) == used + (size_t)written);
    assert(fclose(file) == 0);
}

static void test_storage(void)
{
    const char *path = "test_storage.db";
    const char *partial_path = "test_storage.partial.db";
    const char *legacy_path = "test_storage_v1.db";
    pspl_library_t original;
    pspl_library_t loaded;
    pspl_library_t recovered;
    pspl_game_t game;
    pspl_library_init(&loaded);
    pspl_library_init(&recovered);
    remove(path);
    remove("test_storage.db.bak");
    remove(partial_path);
    remove(legacy_path);
    pspl_library_init(&original);
    make_game(&game, PSPL_PLATFORM_PS1, "Metal Gear Solid", "mgs|US|1.0");
    strcpy(game.version, "1.00");
    game.file_present = 1;
    strcpy(game.cover_path, "covers/mgs.png");
    assert(pspl_library_add_game(&original, &game) == 0);
    {
        pspl_event_t event = { PSPL_EVENT_GAME_STARTED, original.games[0].id, 100 };
        assert(pspl_library_handle_event(&original, &event) == 0);
        event.type = PSPL_EVENT_GAME_STOPPED;
        event.timestamp = 160;
        assert(pspl_library_handle_event(&original, &event) == 0);
    }
    original.games[0].total_seconds += 1234;
    assert(pspl_storage_save(path, &original) == 0);
    assert(pspl_storage_load(path, &loaded) == 0);
    assert(loaded.game_count == 1);
    assert(strcmp(loaded.games[0].id, original.games[0].id) == 0);
    assert(loaded.games[0].total_seconds == 1294);
    assert(loaded.games[0].session_count == 1 && loaded.session_count == 1);
    assert(strcmp(loaded.games[0].content_key, "mgs|US|1.0") == 0);
    assert(strcmp(loaded.games[0].version, "1.00") == 0);
    assert(strcmp(loaded.games[0].cover_path, "covers/mgs.png") == 0);

    assert(pspl_storage_save(path, &loaded) == 0);
    corrupt_first_byte(path);
    assert(pspl_storage_load(path, &recovered) != 0);
    assert(pspl_storage_load("test_storage.db.bak", &recovered) == 0);
    assert(recovered.game_count == 1 && recovered.games[0].total_seconds == 1294);

    copy_prefix("test_storage.db.bak", partial_path, 20);
    assert(pspl_storage_load(partial_path, &loaded) != 0);

    recovered.games[0].file_present = 0;
    assert(pspl_storage_save(path, &recovered) == 0);
    assert(pspl_storage_load(path, &loaded) == 0);
    assert(loaded.game_count == 1 && loaded.games[0].file_present == 0);
    assert(loaded.session_count == 1 && loaded.games[0].session_count == 1);

    write_legacy_v1_database(legacy_path);
    assert(pspl_storage_load(legacy_path, &loaded) == 0);
    assert(loaded.game_count == 1 && loaded.session_count == 2);
    assert(strcmp(loaded.games[0].content_key, "PSP:ULUS-10509") == 0);
    assert(strcmp(loaded.games[0].version, "1.01") == 0);
    assert(loaded.games[0].total_seconds == 150 && loaded.games[0].session_count == 2);
    assert(strcmp(loaded.sessions[0].game_id, loaded.games[0].id) == 0);
    assert(strcmp(loaded.sessions[1].game_id, loaded.games[0].id) == 0);
    assert(pspl_storage_save(path, &loaded) == 0);
    assert(pspl_storage_load(path, &recovered) == 0);
    assert(recovered.game_count == 1 && recovered.session_count == 2);
    assert(strcmp(recovered.games[0].version, "1.01") == 0);
    /* A field of delimiters needs three bytes per character on disk. */
    memset(loaded.games[0].title, '|', PSPL_TITLE_LEN - 1);
    loaded.games[0].title[PSPL_TITLE_LEN - 1] = 0;
    assert(pspl_storage_save(path, &loaded) == 0);
    assert(pspl_storage_load(path, &recovered) == 0);
    assert(strcmp(recovered.games[0].title, loaded.games[0].title) == 0);
    /* If only the backup survived, the next save must keep it available. */
    assert(remove(path) == 0);
    assert(pspl_storage_save(path, &loaded) == 0);
    assert(pspl_storage_load("test_storage.db.bak", &recovered) == 0);
    remove(path);
    remove("test_storage.db.bak");
    remove(partial_path);
    remove(legacy_path);
    pspl_library_free(&original);
    pspl_library_free(&loaded);
    pspl_library_free(&recovered);
}

static void test_psp_tracker_adapter(void)
{
    const char *source_path = "tracker-source.bin";
    pspl_library_t library;
    pspl_tracker_t tracker;
    pspl_psp_launch_info_t info;
    char first_id[PSPL_ID_LEN];
    char second_id[PSPL_ID_LEN];
    FILE *source;

    remove(source_path);
    source = fopen(source_path, "wb");
    assert(source != NULL);
    assert(fputc('P', source) != EOF);
    assert(fclose(source) == 0);
    assert(pspl_psp_path_present(source_path) == 1);

    pspl_library_init(&library);
    pspl_tracker_init(&tracker, &library);
    info.title = "Metal Gear Solid: Peace Walker";
    info.content_id = "ULUS-10509";
    info.version = "1.00";
    info.path = "ms0:/PSP/GAME/ULUS10509/EBOOT.PBP";
    info.cover_path = "covers/mgs-pw.png";
    info.file_present = pspl_psp_path_present(source_path);
    info.timestamp = 100;
    assert(pspl_psp_tracker_start(&tracker, &info, first_id) == 0);
    assert(library.game_count == 1 && library.games[0].file_present == 1);
    info.timestamp = 150;
    assert(pspl_psp_tracker_start(&tracker, &info, second_id) == 0);
    assert(strcmp(first_id, second_id) == 0 && library.game_count == 1);
    assert(pspl_psp_tracker_stop(&tracker, 200) == 0);
    assert(library.games[0].total_seconds == 100 && library.games[0].session_count == 1);

    remove(source_path);
    info.file_present = pspl_psp_path_present(source_path);
    info.timestamp = 300;
    assert(pspl_psp_tracker_start(&tracker, &info, second_id) == 0);
    assert(library.games[0].file_present == 0);
    assert(pspl_psp_tracker_stop(&tracker, 350) == 0);
    assert(library.games[0].session_count == 2);

    info.version = "1.01";
    info.title = "Metal Gear Solid: Peace Walker (revision)";
    info.path = "ms0:/PSP/GAME/OTHER10509/EBOOT.PBP";
    info.timestamp = 400;
    assert(pspl_psp_tracker_start(&tracker, &info, second_id) == 0);
    assert(library.game_count == 1 && strcmp(first_id, second_id) == 0);
    assert(strcmp(library.games[0].version, "1.01") == 0);
    info.timestamp = 450;
    assert(pspl_psp_tracker_start(&tracker, &info, second_id) == 0);
    assert(library.game_count == 1);
    assert(pspl_psp_tracker_stop(&tracker, 500) == 0);
    assert(library.games[0].total_seconds == 250 && library.games[0].session_count == 3);

    info.content_id = "ULES-10509";
    info.version = "1.00";
    info.timestamp = 600;
    assert(pspl_psp_tracker_start(&tracker, &info, second_id) == 0);
    assert(library.game_count == 2 && strcmp(first_id, second_id) != 0);
    info.timestamp = 650;
    assert(pspl_psp_tracker_start(&tracker, &info, second_id) == 0);
    assert(pspl_psp_tracker_stop(&tracker, 700) == 0);
    assert(library.games[1].total_seconds == 100 && library.games[1].session_count == 1);

    info.content_id = "ULUS-10509";
    info.version = "1.00";
    info.timestamp = 800;
    assert(pspl_psp_tracker_start(&tracker, &info, second_id) == 0);
    info.content_id = "ULES-10509";
    info.timestamp = 850;
    assert(pspl_psp_tracker_start(&tracker, &info, second_id) == 0);
    assert(pspl_psp_tracker_stop(&tracker, 900) == 0);
    assert(library.games[0].total_seconds == 300 && library.games[0].session_count == 4);
    assert(library.games[1].total_seconds == 150 && library.games[1].session_count == 2);

    remove(source_path);
    pspl_library_free(&library);
}

static void populate_scaled_library(pspl_library_t *library, size_t game_count,
                                    size_t session_count)
{
    size_t i;
    for (i = 0; i < game_count; ++i) {
        pspl_game_t game;
        char title[PSPL_TITLE_LEN];
        char key[PSPL_CONTENT_KEY_LEN];
        pspl_platform_t platform = (pspl_platform_t)(PSPL_PLATFORM_PSP + (i % 8));
        snprintf(title, sizeof(title), "Stress Game %04lu", (unsigned long)i);
        snprintf(key, sizeof(key), "STRESS-%04lu|US|1.0", (unsigned long)i);
        make_game(&game, platform, title, key);
        assert(pspl_library_add_game(library, &game) == 0);
    }
    for (i = 0; i < session_count; ++i) {
        pspl_event_t event;
        size_t game_index = i % game_count;
        event.type = PSPL_EVENT_GAME_STARTED;
        event.game_id = library->games[game_index].id;
        event.timestamp = 1000U + (uint32_t)(i * 2U);
        assert(pspl_library_handle_event(library, &event) == 0);
        event.type = PSPL_EVENT_GAME_STOPPED;
        event.timestamp += 1U;
        assert(pspl_library_handle_event(library, &event) == 0);
    }
}

static void test_stress_scaling(void)
{
    const size_t game_counts[] = { 100, 500, 1000 };
    size_t scenario;
    for (scenario = 0; scenario < sizeof(game_counts) / sizeof(game_counts[0]); ++scenario) {
        char path[64];
        pspl_library_t library;
        pspl_library_t loaded;
        pspl_library_t recovered;
        size_t *indices;
        size_t game_count = game_counts[scenario];
        size_t session_count = game_count == 1000 ? 10000 : game_count * 3;
        size_t i;
        int count;

        snprintf(path, sizeof(path), "test_stress_%lu.db", (unsigned long)game_count);
        remove(path);
        {
            char backup[80];
            char temporary[80];
            snprintf(backup, sizeof(backup), "%s.bak", path);
            snprintf(temporary, sizeof(temporary), "%s.tmp", path);
            remove(backup);
            remove(temporary);
        }
        pspl_library_init(&library);
        pspl_library_init(&loaded);
        pspl_library_init(&recovered);
        populate_scaled_library(&library, game_count, session_count);
        {
            activity_report a = {0};
            assert(!activity_build(&library, PSPL_PLATFORM_ALL, STATS_ALL, 50000, 0, &a));
            assert(a.count == session_count && a.seconds == session_count);
            assert(a.rows[0].session == &library.sessions[session_count-1]);
            activity_free(&a);
        }
        assert(library.game_count == game_count && library.session_count == session_count);
        assert(library.game_capacity >= game_count && library.session_capacity >= session_count);
        for (i = 0; i < game_count; ++i)
            assert(library.games[i].session_count == session_count / game_count);
        printf("stress %lu games / %lu sessions: %lu bytes capacity\n",
               (unsigned long)game_count, (unsigned long)session_count,
               (unsigned long)(library.game_capacity * sizeof(pspl_game_t) +
                               library.session_capacity * sizeof(pspl_session_t)));

        indices = (size_t *)malloc(game_count * sizeof(*indices));
        assert(indices != NULL);
        count = pspl_library_filter_sort(&library, PSPL_PLATFORM_ALL,
                                         PSPL_SORT_TITLE, indices, game_count);
        assert(count == (int)game_count);
        assert(strcmp(library.games[indices[0]].title, "Stress Game 0000") == 0);
        free(indices);

        assert(pspl_storage_save(path, &library) == 0);
        assert(pspl_storage_save(path, &library) == 0);
        assert(pspl_storage_load(path, &loaded) == 0);
        assert(loaded.game_count == game_count && loaded.session_count == session_count);
        assert(loaded.games[0].total_seconds == session_count / game_count);
        corrupt_first_byte(path);
        assert(pspl_storage_load(path, &recovered) != 0);
        {
            char backup[80];
            snprintf(backup, sizeof(backup), "%s.bak", path);
            assert(pspl_storage_load(backup, &recovered) == 0);
        }
        assert(recovered.game_count == game_count && recovered.session_count == session_count);
        remove(path);
        {
            char backup[80];
            char temporary[80];
            snprintf(backup, sizeof(backup), "%s.bak", path);
            snprintf(temporary, sizeof(temporary), "%s.tmp", path);
            remove(backup);
            remove(temporary);
        }
        pspl_library_free(&library);
        pspl_library_free(&loaded);
        pspl_library_free(&recovered);
    }
}

static void test_large_demo_fixture(void)
{
    pspl_library_t library;
    size_t i;
    int cover_count = 0;
    pspl_library_init(&library);
    pspl_demo_populate_large(&library, 1700000000U);
    assert(library.game_count == 100);
    assert(library.session_count == 300);
    for (i = 0; i < library.game_count; ++i) {
        if (library.games[i].cover_path[0] != '\0') ++cover_count;
        assert(library.games[i].session_count == 3);
        assert(library.games[i].first_started_at > 0);
        assert(library.games[i].last_started_at > 0);
    }
    assert(cover_count > 0 && cover_count < 100);
    pspl_library_free(&library);
}

static unsigned int read_png_u32(const unsigned char value[4])
{
    return ((unsigned int)value[0] << 24) | ((unsigned int)value[1] << 16) |
           ((unsigned int)value[2] << 8) | (unsigned int)value[3];
}

static void test_cover_assets_are_runtime_sized(void)
{
    static const char *paths[] = {
        "../covers/aurora-quest.png",
        "../covers/ember-tactics.png",
        "../covers/neon-racers.png"
    };
    size_t i;
    for (i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        unsigned char signature[8];
        unsigned char chunk_length[4];
        unsigned char chunk_type[4];
        unsigned char ihdr[13];
        FILE *file = fopen(paths[i], "rb");
        long size;
        assert(file != NULL);
        assert(fread(signature, 1, sizeof(signature), file) == sizeof(signature));
        assert(memcmp(signature, "\x89PNG\r\n\x1a\n", sizeof(signature)) == 0);
        assert(fread(chunk_length, 1, sizeof(chunk_length), file) == sizeof(chunk_length));
        assert(read_png_u32(chunk_length) == 13U);
        assert(fread(chunk_type, 1, sizeof(chunk_type), file) == sizeof(chunk_type));
        assert(memcmp(chunk_type, "IHDR", sizeof(chunk_type)) == 0);
        assert(fread(ihdr, 1, sizeof(ihdr), file) == sizeof(ihdr));
        assert(read_png_u32(ihdr) <= 128U);
        assert(read_png_u32(ihdr + 4) <= 176U);
        assert(fseek(file, 0, SEEK_END) == 0);
        size = ftell(file);
        assert(size > 0 && size < 200000L);
        fclose(file);
    }
}

static void test_visual_polish_helpers(void)
{
    static const char mixed[] = "PSP\xD0\x9B\xD0\xB8\xD0\xB1\xD0\xB0\xD1\x80\xD1\x8C";
    size_t index = 0;
    size_t count = 0;
    uint32_t codepoint = 0;
    int mode;
    int accent;

    while (mixed[index] != '\0') {
        size_t next = pspl_utf8_next(mixed, index, &codepoint);
        assert(next > index);
        index = next;
        ++count;
    }
    assert(count == 9U);
    assert(pspl_utf8_length(mixed) == 9U);
    assert(pspl_utf8_truncate(mixed, 3U) == 3U);
    assert(pspl_utf8_truncate(mixed, 4U) == 3U);
    assert(pspl_utf8_truncate(mixed, 5U) == 5U);

    for (mode = PSPL_THEME_DARK; mode <= PSPL_THEME_LIGHT; ++mode) {
        for (accent = PSPL_THEME_AMBER; accent < PSPL_THEME_ACCENT_COUNT; ++accent) {
            const pspl_theme_t *theme = pspl_theme_get((pspl_theme_mode_t)mode,
                                                       (pspl_theme_accent_t)accent);
            assert(theme->background != theme->surface);
            assert(theme->accent != theme->border);
            assert(pspl_theme_contrast_ok(theme->background, theme->primary_text));
            assert(pspl_theme_contrast_ok(theme->background, theme->secondary_text));
            assert(pspl_theme_contrast_ok(theme->surface, theme->accent));
            assert(pspl_theme_contrast_ok(theme->selected_background, theme->primary_text));
        }
    }
    pspl_theme_set(PSPL_THEME_DARK, PSPL_THEME_AMBER);
    assert(strcmp(pspl_theme_mode_name(PSPL_THEME_DARK), "DARK") == 0);
    assert(strcmp(pspl_theme_accent_name(PSPL_THEME_CRIMSON), "CRIMSON") == 0);
}

static void test_theme_config(void)
{
    const char *path = "test_theme_config.ini";
    pspl_theme_config_t config;
    ui_language language;
    FILE *file;

    remove(path);
    pspl_navigation_t nav;
    pspl_platform_t stats = PSPL_PLATFORM_ALL;
    pspl_navigation_init(&nav);
    assert(view_load(path, &nav, &stats) < 0);
    nav.sort = PSPL_SORT_TOTAL_TIME;
    nav.grid = 0;
    nav.filter = PSPL_PLATFORM_GBA;
    assert(!view_save(path, &nav, PSPL_PLATFORM_NES));
    pspl_navigation_init(&nav);
    assert(!view_load(path, &nav, &stats));
    assert(nav.sort == PSPL_SORT_TOTAL_TIME && !nav.grid);
    assert(nav.filter == PSPL_PLATFORM_GBA && stats == PSPL_PLATFORM_NES);
    nav.sort = PSPL_SORT_LAST_PLAYED;
    assert(!view_save(path, &nav, PSPL_PLATFORM_ALL));
    assert(!view_load(path, &nav, &stats) && stats == PSPL_PLATFORM_ALL);
    file = fopen(path, "wb");
    assert(file);
    fputs("version=1\nsort=title\nview=grid\nfilter=NONSENSE\nstats=GBA\n", file);
    fclose(file);
    assert(view_load(path, &nav, &stats) < 0);
    assert(nav.sort == PSPL_SORT_LAST_PLAYED && !nav.grid && stats == PSPL_PLATFORM_ALL);
    remove(path);
    pspl_theme_config_defaults(&config);
    assert(config.mode == PSPL_THEME_DARK && config.accent == PSPL_THEME_AMBER);
    assert(pspl_theme_config_load(path, &config) == -1);
    assert(config.mode == PSPL_THEME_DARK && config.accent == PSPL_THEME_AMBER);

    config.mode = PSPL_THEME_LIGHT;
    config.accent = PSPL_THEME_VIOLET;
    assert(pspl_theme_config_save(path, &config) == 0);
    pspl_theme_config_defaults(&config);
    assert(pspl_theme_config_load(path, &config) == 0);
    assert(config.mode == PSPL_THEME_LIGHT && config.accent == PSPL_THEME_VIOLET);
    assert(preferences_load(path, &config, &language) == 0 && language == LANG_SYSTEM);
    assert(preferences_save(path, &config, LANG_RU) == 0);
    assert(preferences_load(path, &config, &language) == 0 && language == LANG_RU);
    assert(pspl_theme_config_save(path, &config) == 0);
    assert(preferences_load(path, &config, &language) == 0 && language == LANG_RU);
    assert(config.mode == PSPL_THEME_LIGHT && config.accent == PSPL_THEME_VIOLET);
    assert(preferences_save(path, &config, LANG_EN) == 0);
    assert(preferences_save(path, &config, (ui_language)99) < 0);
    assert(preferences_load(path, &config, &language) == 0 && language == LANG_EN);
    file = fopen(path, "wb");
    assert(file && fputs("version=1\ntheme=light\naccent=forest\nlanguage=bad\n", file) >= 0);
    assert(fclose(file) == 0);
    assert(preferences_load(path, &config, &language) < 0 && language == LANG_SYSTEM);
    assert(config.mode == PSPL_THEME_DARK && config.accent == PSPL_THEME_AMBER);

    file = fopen(path, "wb");
    assert(file != NULL);
    assert(fputs("version=9\ntheme=light\naccent=violet\n", file) >= 0);
    assert(fclose(file) == 0);
    config.mode = PSPL_THEME_LIGHT;
    config.accent = PSPL_THEME_ROSE;
    assert(pspl_theme_config_load(path, &config) == -2);
    assert(config.mode == PSPL_THEME_DARK && config.accent == PSPL_THEME_AMBER);

    file = fopen(path, "wb");
    assert(file != NULL);
    assert(fputs("version=1\ntheme=dark\naccent=unknown\n", file) >= 0);
    assert(fclose(file) == 0);
    assert(pspl_theme_config_load(path, &config) == -2);
    assert(config.mode == PSPL_THEME_DARK && config.accent == PSPL_THEME_AMBER);
    remove(path);
    remove("test_theme_config.ini.tmp");
    remove("test_theme_config.ini.bak");
}

static void test_font_atlas_assets(void)
{
    unsigned char header[28];
    unsigned short *lookup;
    struct font_glyph {
        unsigned int codepoint;
        float u;
        float v;
        float width;
        float height;
        float plane_left;
        float plane_top;
        float plane_width;
        float plane_height;
        float advance;
    } *glyphs;
    FILE *meta = fopen("../assets/fonts/pspl_noto_sans_sdf.meta", "rb");
    FILE *atlas = fopen("../assets/fonts/pspl_noto_sans_sdf.t8", "rb");
    long meta_size;
    long atlas_size;
    unsigned int atlas_width;
    unsigned int atlas_height;
    float line_height;
    float base_size;
    unsigned int glyph_count;
    size_t i;
    const struct font_glyph *space;
    const struct font_glyph *nbsp;
    const struct font_glyph *question;

    assert(meta != NULL && atlas != NULL);
    assert(fread(header, 1, sizeof(header), meta) == sizeof(header));
    assert(memcmp(header, "T8S2", 4) == 0);
    memcpy(&atlas_width, header + 4, sizeof(atlas_width));
    memcpy(&atlas_height, header + 8, sizeof(atlas_height));
    memcpy(&line_height, header + 12, sizeof(line_height));
    memcpy(&base_size, header + 20, sizeof(base_size));
    memcpy(&glyph_count, header + 24, sizeof(glyph_count));
    assert(atlas_width == 512U && atlas_height == 512U);
    assert(line_height > 0.0f && base_size > 0.0f);
    assert(glyph_count >= 192U);
    lookup = (unsigned short *)calloc(65536U, sizeof(*lookup));
    glyphs = (struct font_glyph *)calloc(glyph_count, sizeof(*glyphs));
    assert(lookup != NULL && glyphs != NULL);
    assert(fread(lookup, sizeof(*lookup), 65536U, meta) == 65536U);
    for (i = 0; i < (size_t)glyph_count; ++i) {
        assert(fread(&glyphs[i], sizeof(glyphs[i].codepoint), 1, meta) == 1);
        assert(fread(&glyphs[i].u, sizeof(float), 9, meta) == 9);
    }
    assert(fseek(meta, 0, SEEK_END) == 0);
    meta_size = ftell(meta);
    assert(meta_size == 28L + 65536L * 2L + (long)glyph_count * 40L);
    assert(fseek(atlas, 0, SEEK_END) == 0);
    atlas_size = ftell(atlas);
    assert(atlas_size == 512L * 512L);
    assert(lookup[32] != 0U && lookup[160] != 0U);
    assert(lookup['?'] != 0U);
    space = &glyphs[lookup[32] - 1U];
    nbsp = &glyphs[lookup[160] - 1U];
    question = &glyphs[lookup['?'] - 1U];
    assert(space->codepoint == 32U);
    assert(space->advance > 0.0f);
    assert(space->width == 0.0f && space->height == 0.0f);
    assert(space->plane_width == 0.0f && space->plane_height == 0.0f);
    assert(nbsp->advance > 0.0f);
    assert(question->advance > 0.0f);
    {
        const char *with_spaces = "Metal Gear Solid";
        const char *without_spaces = "MetalGearSolid";
        const char *library_with_space = "PSP LIBRARY";
        const char *library_without_space = "PSPLIBRARY";
        size_t width_with_spaces = 0;
        size_t width_without_spaces = 0;
        size_t library_width_with_space = 0;
        size_t library_width_without_space = 0;
        const char *samples[4] = {
            with_spaces, without_spaces, library_with_space, library_without_space
        };
        size_t sample;
        for (sample = 0; sample < 4U; ++sample) {
            size_t position = 0;
            while (samples[sample][position] != '\0') {
                uint32_t codepoint;
                unsigned short index;
                position = pspl_utf8_next(samples[sample], position, &codepoint);
                index = codepoint < 65536U ? lookup[codepoint] : 0U;
                if (index == 0U) index = lookup['?'];
                assert(index > 0U && index <= glyph_count);
                if (sample == 0U) width_with_spaces += (size_t)(glyphs[index - 1U].advance * 12.0f + 0.5f);
                if (sample == 1U) width_without_spaces += (size_t)(glyphs[index - 1U].advance * 12.0f + 0.5f);
                if (sample == 2U) library_width_with_space += (size_t)(glyphs[index - 1U].advance * 12.0f + 0.5f);
                if (sample == 3U) library_width_without_space += (size_t)(glyphs[index - 1U].advance * 12.0f + 0.5f);
            }
        }
        assert(width_with_spaces > width_without_spaces);
        assert(library_width_with_space > library_width_without_space);
    }
    free(glyphs);
    free(lookup);
    fclose(meta);
    fclose(atlas);
}

void test_tracker_import(void);

int main(void)
{
    test_ids_and_sorting();
    test_navigation();
    test_adjacent_filters();
    test_statistics();
    test_activity();
    test_page_navigation();
    test_navigation_repeat();
    test_events();
    test_storage();
    test_psp_tracker_adapter();
    test_tracker_import();
    test_stress_scaling();
    test_large_demo_fixture();
    test_cover_assets_are_runtime_sized();
    test_visual_polish_helpers();
    test_theme_config();
    test_font_atlas_assets();
    puts("PSP Library core tests: OK");
    return 0;
}
