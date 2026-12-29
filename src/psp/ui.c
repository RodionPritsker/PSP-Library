#include "psplibrary/ui.h"
#include "../core/statistics.h"
#include "../tracker/import.h"

#include <pspctrl.h>
#include <pspkernel.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "psplibrary/gfx.h"
#include "psplibrary/image.h"
#include "psplibrary/navigation.h"
#include "psplibrary/storage.h"
#include "psplibrary/text.h"
#include "psplibrary/theme.h"
#include "psplibrary/theme_config.h"

#define PSPL_GRID_COLUMNS 3
#define PSPL_GRID_ROWS 2
#define PSPL_GRID_VISIBLE_ITEMS (PSPL_GRID_COLUMNS * PSPL_GRID_ROWS)
#define PSPL_LIST_VISIBLE_ROWS 6
#define PSPL_IMAGE_CACHE_CAPACITY 8

#if PSPL_IMAGE_CACHE_CAPACITY < PSPL_GRID_VISIBLE_ITEMS
#error "The image cache must hold every texture referenced by one grid frame"
#endif

#define COLOR_BG (pspl_theme_current()->background)
#define COLOR_PANEL (pspl_theme_current()->surface)
#define COLOR_TEXT (pspl_theme_current()->primary_text)
#define COLOR_MUTED (pspl_theme_current()->secondary_text)
#define COLOR_ACCENT (pspl_theme_current()->accent)
#define COLOR_ACCENT_SOFT (pspl_theme_current()->surface_secondary)
#define COLOR_SELECTED (pspl_theme_current()->selected_background)
#define COLOR_SELECTED_BORDER (pspl_theme_current()->selected_border)
#define COLOR_BORDER (pspl_theme_current()->border)

typedef enum {
    UI_OVERLAY_NONE = 0,
    UI_OVERLAY_MENU,
    UI_OVERLAY_SETTINGS,
    UI_OVERLAY_STATS,
    UI_OVERLAY_TRACKER,
    UI_OVERLAY_SAVE_ERROR
} ui_overlay_t;

typedef struct {
    int detail;
    size_t history_offset;
    size_t history_count;
    pspl_platform_t stats_filter;
    ui_overlay_t overlay;
    size_t menu_selected;
    size_t settings_selected;
    int settings_error;
    pspl_theme_config_t saved_theme;
    pspl_theme_config_t preview_theme;
    pspl_navigation_t navigation;
} ui_state_t;

static void format_date(uint32_t timestamp, char output[16])
{
    time_t value = (time_t)timestamp;
    struct tm *local = timestamp && value > 0 ? localtime(&value) : NULL;
    if (local == NULL || strftime(output, 16, "%d/%m/%Y", local) == 0)
        strcpy(output, "--/--/----");
}

static void format_playtime(uint64_t seconds, char output[24])
{
    if (seconds && seconds < 60)
        snprintf(output, 24, "%u SEC", (unsigned)seconds);
    else if (seconds >= 60 && seconds < 3600)
        snprintf(output, 24, "%uM %02uS", (unsigned)(seconds / 60), (unsigned)(seconds % 60));
    else if (seconds <= UINT32_MAX)
        pspl_format_duration((uint32_t)seconds, output, 24);
    else
        snprintf(output, 24, "%02llu:%02u", (unsigned long long)(seconds / 3600),
                 (unsigned)(seconds / 60 % 60));
}

static void draw_pill(float x, float y, float width, const char *label, uint32_t color)
{
    pspl_gfx_fill_rect(x, y, width, 20.0f, color);
    pspl_text_draw_centered(x, y + 2.0f, width, label, 1, COLOR_TEXT);
}

static float ui_text_width(const char *text, int scale)
{
    return (float)pspl_text_width(text, scale);
}

static float list_platform_column_width(void)
{
    pspl_platform_t platform;
    float width = 0.0f;
    for (platform = PSPL_PLATFORM_PSP; platform <= PSPL_PLATFORM_OTHER; ++platform) {
        float measured = ui_text_width(pspl_platform_name(platform), 1);
        if (measured > width) width = measured;
    }
    /* Keep a pixel of spare room beyond the widest known platform label. */
    return width + 4.0f;
}

static float list_duration_column_width(void)
{
    char maximum[16];
    pspl_format_duration(UINT32_MAX, maximum, sizeof(maximum));
    /* The column is sized from the largest representable duration, not the
     * current row, so platform and time columns cannot squeeze each other. */
    return ui_text_width(maximum, 1) + 4.0f;
}

static void draw_header(const ui_state_t *state, int demo_mode, size_t count,
                        size_t page, size_t pages)
{
    static const char *const sorts[] = { "TITLE", "TIME", "RECENT" };
    const char *platform = pspl_platform_name(state->navigation.filter);
    const char *mode = demo_mode == 2 ? "TEST 100" : demo_mode ? "DEMO" : "MY LIBRARY";
    char page_text[36];
    float right = 470.0f;
    float width;
    pspl_gfx_fill_rect(0, 0, 480, 34, COLOR_PANEL);
    pspl_gfx_fill_rect(0, 33, 480, 1, COLOR_BORDER);
    pspl_text_draw(10, 4, "PSP LIBRARY", 2, COLOR_TEXT);
    snprintf(page_text, sizeof(page_text), "%lu %s   %lu/%lu", (unsigned long)count,
             count == 1 ? "GAME" : "GAMES", (unsigned long)page, (unsigned long)pages);
    right -= ui_text_width(page_text, 1);
    pspl_text_draw(right, 9, page_text, 1, COLOR_TEXT);
    right -= 12 + ui_text_width(mode, 1);
    pspl_text_draw(right, 9, mode, 1, COLOR_MUTED);
    width = ui_text_width(platform, 1) + 18;
    right -= 10 + width;
    draw_pill(right, 7, width, platform, COLOR_ACCENT_SOFT);
    right -= 12 + ui_text_width(sorts[state->navigation.sort], 1);
    pspl_text_draw(right, 9, sorts[state->navigation.sort], 1, COLOR_ACCENT);
    if (tracker_state.failed || tracker_state.skipped)
        pspl_text_draw(130, 9, "!", 1, COLOR_ACCENT);
    else if (right > 169) pspl_text_draw(130, 9, "V1.0", 1, COLOR_MUTED);
}

static void draw_footer(void)
{
    const char *full_labels[6] = {
        "D-PAD MOVE", "X OPEN", "SELECT GRID/LIST", "START SORT", "L/R FILTER", "TRI MENU"
    };
    const char *compact_labels[6] = {
        "D-PAD", "X OPEN", "SELECT VIEW", "START SORT", "L/R FILTER", "TRI MENU"
    };
    const char *minimal_labels[6] = { "D-PAD", "X", "SELECT", "START", "L/R", "TRI" };
    const char **labels = full_labels;
    float widths[6];
    float total = 0.0f;
    float gap;
    float x = 8.0f;
    size_t i;

    pspl_gfx_fill_rect(0.0f, 250.0f, 480.0f, 22.0f, COLOR_PANEL);
    pspl_gfx_fill_rect(0.0f, 250.0f, 480.0f, 1.0f, COLOR_BORDER);
    for (i = 0; i < 6U; ++i) {
        widths[i] = ui_text_width(labels[i], 1);
        total += widths[i];
    }
    if (total + 5.0f * 4.0f > 464.0f) {
        labels = compact_labels;
        total = 0.0f;
        for (i = 0; i < 6U; ++i) {
            widths[i] = ui_text_width(labels[i], 1);
            total += widths[i];
        }
    }
    if (total + 5.0f * 4.0f > 464.0f) {
        labels = minimal_labels;
        total = 0.0f;
        for (i = 0; i < 6U; ++i) {
            widths[i] = ui_text_width(labels[i], 1);
            total += widths[i];
        }
    }
    gap = (464.0f - total) / 5.0f;
    if (gap < 4.0f) gap = 4.0f;
    for (i = 0; i < 6U; ++i) {
        pspl_text_draw(x, 253.0f, labels[i], 1,
                       i == 1U ? COLOR_TEXT : (i == 2U ? COLOR_ACCENT : COLOR_MUTED));
        x += widths[i] + gap;
    }
}

static void draw_main_menu(const ui_state_t *state)
{
    const float panel_x = 112.0f;
    const float panel_y = 30.0f;
    const float panel_width = 256.0f;
    const float panel_height = 212.0f;
    const char *items[4] = { "SETTINGS", "STATISTICS", "TRACKER", "EXIT PSP LIBRARY" };
    size_t i;

    /* A translucent black veil separates the compact menu without allocating a texture. */
    pspl_gfx_fill_rect(0.0f, 0.0f, 480.0f, 272.0f, 0x90000000U);
    pspl_gfx_fill_rect(panel_x, panel_y, panel_width, panel_height, COLOR_PANEL);
    pspl_gfx_rect(panel_x, panel_y, panel_width, panel_height, COLOR_SELECTED_BORDER, 2.0f);
    pspl_text_draw_centered(panel_x, panel_y + 12.0f, panel_width, "MAIN MENU", 2, COLOR_TEXT);
    for (i = 0; i < 4U; ++i) {
        float y = panel_y + 48.0f + (float)i * 32.0f;
        if (i == state->menu_selected)
            pspl_gfx_fill_rect(panel_x + 16.0f, y, panel_width - 32.0f, 26.0f,
                               COLOR_SELECTED);
        pspl_text_draw_centered(panel_x + 16.0f, y + 5.0f, panel_width - 32.0f,
                                items[i], 1, i == state->menu_selected ? COLOR_TEXT : COLOR_MUTED);
    }
    pspl_text_draw_centered(panel_x, panel_y + 188.0f, panel_width,
                            "X SELECT   O CLOSE", 1, COLOR_ACCENT);
}

static void draw_settings_row(float y, float height, int selected)
{
    if (selected)
        pspl_gfx_fill_rect(36.0f, y, 408.0f, height, COLOR_SELECTED);
    pspl_gfx_rect(36.0f, y, 408.0f, height, selected ? COLOR_SELECTED_BORDER : COLOR_BORDER,
                  1.0f);
}

static void draw_settings(const ui_state_t *state)
{
    const float left = 36.0f;
    const float value_x = 190.0f;
    size_t i;

    pspl_gfx_fill_rect(0.0f, 0.0f, 480.0f, 34.0f, COLOR_PANEL);
    pspl_gfx_fill_rect(0.0f, 33.0f, 480.0f, 1.0f, COLOR_BORDER);
    pspl_text_draw(12.0f, 4.0f, "SETTINGS", 2, COLOR_TEXT);
    pspl_text_draw(468.0f - ui_text_width("O CANCEL", 1), 9.0f,
                   "O CANCEL", 1, COLOR_ACCENT);
    pspl_gfx_fill_rect(20.0f, 44.0f, 440.0f, 193.0f, COLOR_PANEL);
    pspl_gfx_rect(20.0f, 44.0f, 440.0f, 193.0f, COLOR_BORDER, 1.0f);

    draw_settings_row(55.0f, 34.0f, state->settings_selected == 0U);
    pspl_text_draw(left + 10.0f, 64.0f, "THEME MODE", 1,
                   state->settings_selected == 0 ? COLOR_TEXT : COLOR_MUTED);
    pspl_text_draw(value_x, 64.0f,
                   state->preview_theme.mode == PSPL_THEME_LIGHT ? "LIGHT" : "DARK",
                   1, COLOR_TEXT);
    pspl_text_draw(349.0f, 64.0f, "LEFT/RIGHT", 1,
                   state->settings_selected == 0 ? COLOR_TEXT : COLOR_ACCENT);

    draw_settings_row(96.0f, 53.0f, state->settings_selected == 1U);
    pspl_text_draw(left + 10.0f, 105.0f, "ACCENT COLOR", 1,
                   state->settings_selected == 1 ? COLOR_TEXT : COLOR_MUTED);
    pspl_text_draw(value_x, 105.0f,
                   pspl_theme_accent_name(state->preview_theme.accent), 1, COLOR_TEXT);
    for (i = 0; i < PSPL_THEME_ACCENT_COUNT; ++i) {
        float x = 190.0f + (float)i * 28.0f;
        const pspl_theme_t *sample = pspl_theme_get(state->preview_theme.mode,
                                                     (pspl_theme_accent_t)i);
        pspl_gfx_fill_rect(x, 127.0f, 22.0f, 15.0f, sample->accent);
        pspl_gfx_rect(x, 127.0f, 22.0f, 15.0f,
                      i == (size_t)state->preview_theme.accent ? COLOR_TEXT : COLOR_BORDER,
                      i == (size_t)state->preview_theme.accent ? 2.0f : 1.0f);
    }
    pspl_text_draw(349.0f, 105.0f, "LEFT/RIGHT", 1,
                   state->settings_selected == 1 ? COLOR_TEXT : COLOR_ACCENT);

    if (state->settings_error)
        pspl_text_draw_centered(36.0f, 154.0f, 408.0f, "SAVE FAILED - TRY AGAIN", 1, COLOR_ACCENT);
    draw_settings_row(176.0f, 27.0f, state->settings_selected == 2U);
    pspl_text_draw_centered(36.0f, 182.0f, 408.0f, "APPLY", 1,
                            state->settings_selected == 2U ? COLOR_TEXT : COLOR_MUTED);
    draw_settings_row(207.0f, 27.0f, state->settings_selected == 3U);
    pspl_text_draw_centered(36.0f, 213.0f, 408.0f, "CANCEL", 1,
                            state->settings_selected == 3U ? COLOR_TEXT : COLOR_MUTED);
    pspl_gfx_fill_rect(0.0f, 250.0f, 480.0f, 22.0f, COLOR_PANEL);
    pspl_gfx_fill_rect(0.0f, 250.0f, 480.0f, 1.0f, COLOR_BORDER);
    pspl_text_draw(12.0f, 253.0f, "D-PAD MOVE", 1, COLOR_MUTED);
    pspl_text_draw(130.0f, 253.0f, "L/R CHANGE", 1, COLOR_ACCENT);
    pspl_text_draw(246.0f, 253.0f, "X SELECT", 1, COLOR_TEXT);
    pspl_text_draw(334.0f, 253.0f, "O CANCEL", 1, COLOR_MUTED);
}

static void draw_grid(const pspl_library_t *library, const ui_state_t *state,
                      const size_t *indices, size_t count, pspl_image_cache_t *images)
{
    const size_t visible = PSPL_GRID_VISIBLE_ITEMS;
    size_t page_start = count == 0 ? 0 : (state->navigation.selected / visible) * visible;
    size_t page_end = page_start + visible;
    size_t i;
    char duration[24];
    if (page_end > count) page_end = count;
    for (i = page_start; i < page_end; ++i) {
        const pspl_game_t *game = &library->games[indices[i]];
        size_t slot = i - page_start;
        int column = (int)(slot % PSPL_GRID_COLUMNS);
        int row = (int)(slot / PSPL_GRID_COLUMNS);
        float x = 8.0f + column * 158.0f;
        float y = 39.0f + row * 104.0f;
        int selected = i == state->navigation.selected;
        pspl_gfx_fill_rect(x, y, 150.0f, 98.0f, selected ? COLOR_SELECTED : COLOR_PANEL);
        pspl_gfx_rect(x, y, 150.0f, 98.0f, selected ? COLOR_SELECTED_BORDER : COLOR_BORDER,
                      selected ? 2.0f : 1.0f);
        pspl_image_draw(images, game, x + 6.0f, y + 7.0f, 58.0f, 84.0f);
        pspl_text_draw_wrapped(x + 69.0f, y + 7.0f, 74.0f, game->title, 1, 3, COLOR_TEXT);
        pspl_text_draw_clipped(x + 69.0f, y + 56.0f, 74.0f, game->platform, 1, selected ? COLOR_TEXT : COLOR_ACCENT);
        format_playtime(game->total_seconds, duration);
        pspl_text_draw_clipped(x + 69.0f, y + 73.0f, 76.0f, duration, 1, COLOR_TEXT);
    }
    if (count == 0) {
        pspl_gfx_fill_rect(30.0f, 78.0f, 420.0f, 106.0f, COLOR_PANEL);
        pspl_text_draw_centered(30.0f, 104.0f, 420.0f, "NO GAMES IN THIS FILTER", 2, COLOR_TEXT);
        pspl_text_draw_centered(30.0f, 137.0f, 420.0f, "L/R CHANGES PLATFORM", 1, COLOR_MUTED);
    }
}

static void draw_list(const pspl_library_t *library, const ui_state_t *state,
                      const size_t *indices, size_t count, pspl_image_cache_t *images)
{
    const size_t visible = PSPL_LIST_VISIBLE_ROWS;
    size_t page_start = count == 0 ? 0 : (state->navigation.selected / visible) * visible;
    size_t page_end = page_start + visible;
    size_t i;
    char duration[24];
    const float platform_column_width = list_platform_column_width();
    const float duration_column_width = list_duration_column_width();
    const float column_gap = 10.0f;
    const float duration_column_left = 464.0f - duration_column_width;
    const float platform_x = duration_column_left - column_gap - platform_column_width;
    const float title_width = platform_x - column_gap - 47.0f;
    if (page_end > count) page_end = count;
    for (i = page_start; i < page_end; ++i) {
        const pspl_game_t *game = &library->games[indices[i]];
        float y = 45.0f + (float)(i - page_start) * 33.0f;
        float duration_width;
        float duration_x;
        float platform_width;
        int selected = i == state->navigation.selected;
        pspl_gfx_fill_rect(8.0f, y, 464.0f, 29.0f, selected ? COLOR_SELECTED : COLOR_PANEL);
        pspl_gfx_rect(8.0f, y, 464.0f, 29.0f, selected ? COLOR_SELECTED_BORDER : COLOR_BORDER, 1.0f);
        pspl_image_draw_compact(images, game, 14.0f, y + 3.0f, 23.0f, 23.0f);
        format_playtime(game->total_seconds, duration);
        duration_width = ui_text_width(duration, 1);
        duration_x = 464.0f - duration_width;
        platform_width = ui_text_width(game->platform, 1);
        pspl_text_draw_clipped(47.0f, y + 5.0f, title_width, game->title, 1, COLOR_TEXT);
        if (platform_width + 1.0f <= platform_column_width)
            pspl_text_draw(platform_x, y + 5.0f, game->platform, 1, selected ? COLOR_TEXT : COLOR_ACCENT);
        else
            pspl_text_draw_clipped(platform_x, y + 5.0f, platform_column_width,
                                   game->platform, 1, COLOR_ACCENT);
        pspl_text_draw(duration_x, y + 5.0f, duration, 1, COLOR_TEXT);
    }
    if (count == 0) pspl_text_draw_centered(20.0f, 112.0f, 440.0f, "NO GAMES IN THIS FILTER", 2, COLOR_TEXT);
}

static void draw_stat(float x, float y, float width, const char *label, const char *value)
{
    pspl_gfx_fill_rect(x, y, width, 43, COLOR_PANEL);
    pspl_text_draw(x + 8, y + 3, label, 1, COLOR_MUTED);
    pspl_text_draw_clipped(x + 8, y + 18, width - 12, value,
                           ui_text_width(value, 2) <= width - 12 ? 2 : 1, COLOR_TEXT);
}

static void draw_tracker(int demo_mode)
{
    const tracker_status *t = &tracker_state;
    char value[16];
    const char *message = demo_mode == 2 ? "TEST 100 skips imports. Remove test100.flag to resume." :
        t->failed ? "Import failed. Check free space and the database backup." :
        t->skipped ? "Damaged files were left in the inbox." :
        t->pending ? "Reopen the library to process the remaining files." :
        t->backup ? "Loaded the backup copy of your library." :
        t->imported ? "Saved new sessions to your library." :
        "Play a game, then reopen the library to import its session.";
    pspl_gfx_fill_rect(0, 0, 480, 34, COLOR_PANEL);
    pspl_text_draw(12, 4, "TRACKER", 2, COLOR_TEXT);
    pspl_text_draw(410, 9, "O BACK", 1, COLOR_ACCENT);
    pspl_text_draw(14, 46, "LAST IMPORT", 1, COLOR_ACCENT);
    snprintf(value, sizeof(value), "%u", t->imported);
    draw_stat(12, 68, 148, "ADDED", value);
    snprintf(value, sizeof(value), "%u", t->pending);
    draw_stat(166, 68, 148, "PENDING", value);
    snprintf(value, sizeof(value), "%u", t->skipped);
    draw_stat(320, 68, 148, "DAMAGED", value);
    pspl_text_draw_wrapped(14, 120, 450, message, 1, 2, COLOR_TEXT);
    pspl_gfx_fill_rect(12, 163, 456, 1, COLOR_BORDER);
    pspl_text_draw(14, 175, "GAME / POPS", 1, COLOR_MUTED);
    pspl_text_draw(120, 175, demo_mode == 2 ? "NOT CHECKED" :
                   t->installed ? "FOUND" : "NOT FOUND", 1, COLOR_TEXT);
    pspl_text_draw(14, 199, "XMB FILE", 1, COLOR_MUTED);
    pspl_text_draw(120, 199, demo_mode == 2 ? "NOT CHECKED" :
                   t->xmb ? "FOUND" : "NOT FOUND", 1, COLOR_TEXT);
    pspl_text_draw(14, 231, "ROM sources: FrogGBA and RetroArch history", 1, COLOR_MUTED);
}

static void draw_statistics(const pspl_library_t *library, pspl_platform_t filter)
{
    pspl_summary_t summary;
    char total[24], sessions[24], games[16];
    size_t i;
    pspl_summarize(library, filter, &summary);
    format_playtime(summary.seconds, total);
    snprintf(sessions, sizeof(sessions), "%llu", (unsigned long long)summary.sessions);
    snprintf(games, sizeof(games), "%lu", (unsigned long)summary.games);
    pspl_gfx_fill_rect(0, 0, 480, 34, COLOR_PANEL);
    pspl_text_draw(12, 4, "STATISTICS", 2, COLOR_TEXT);
    draw_pill(393, 7, 75, pspl_platform_name(filter), COLOR_ACCENT_SOFT);
    draw_stat(12, 41, 183, "PLAY TIME", total);
    draw_stat(201, 41, 155, "SESSIONS", sessions);
    draw_stat(362, 41, 106, "GAMES", games);
    pspl_text_draw(14, 89, "MOST PLAYED", 1, COLOR_ACCENT);
    if (summary.top[0] == NULL)
        pspl_text_draw_centered(12, 148, 456, "NO PLAY TIME YET", 2, COLOR_MUTED);
    for (i = 0; i < PSPL_TOP_GAMES && summary.top[i]; ++i) {
        const pspl_game_t *game = summary.top[i];
        float y = 110 + 27 * i;
        float bar = 450.0f * game->total_seconds / summary.top[0]->total_seconds;
        char rank[2] = { (char)('1' + i), 0 };
        format_playtime(game->total_seconds, total);
        pspl_text_draw(14, y, rank, 1, COLOR_ACCENT);
        pspl_text_draw_clipped(35, y, 275, game->title, 1, COLOR_TEXT);
        pspl_text_draw_clipped(320, y, 55, game->platform, 1, COLOR_MUTED);
        pspl_text_draw(465 - ui_text_width(total, 1), y, total, 1, COLOR_TEXT);
        pspl_gfx_fill_rect(15, y + 18, 450, 3, COLOR_ACCENT_SOFT);
        pspl_gfx_fill_rect(15, y + 18, bar < 1 ? 1 : bar, 3, COLOR_ACCENT);
    }
    pspl_gfx_fill_rect(0, 250, 480, 22, COLOR_PANEL);
    pspl_text_draw(12, 253, "L/R PLATFORM", 1, COLOR_ACCENT);
    pspl_text_draw(416, 253, "O BACK", 1, COLOR_TEXT);
}

static void draw_detail(const pspl_library_t *library, ui_state_t *state,
                        const size_t *indices, int demo_mode, pspl_image_cache_t *images)
{
    const pspl_game_t *game = &library->games[indices[state->navigation.selected]];
    const pspl_session_t *rows[PSPL_HISTORY_ROWS] = { NULL };
    char duration[24], date[16], sessions[16], page[32];
    size_t i;
    pspl_gfx_fill_rect(0, 0, 480, 34, COLOR_PANEL);
    pspl_text_draw(12, 4, "GAME DETAILS", 2, COLOR_TEXT);
    draw_pill(393, 7, 75, game->platform, COLOR_ACCENT_SOFT);
    pspl_image_draw(images, game, 14, 43, 110, 158);
    pspl_text_draw_wrapped(140, 37, 325, game->title, 2, 2, COLOR_TEXT);
    format_playtime(game->total_seconds, duration);
    draw_stat(140, 90, 118, "PLAY TIME", duration);
    snprintf(sessions, sizeof(sessions), "%lu", (unsigned long)game->session_count);
    draw_stat(264, 90, 100, "SESSIONS", sessions);
    format_playtime(game->session_count ? game->total_seconds / game->session_count : 0, duration);
    draw_stat(370, 90, 98, "AVERAGE", duration);
    format_date(game->first_started_at, date);
    pspl_text_draw(14, 206, "FIRST", 1, COLOR_MUTED);
    pspl_text_draw(53, 206, date, 1, COLOR_TEXT);
    format_date(game->last_started_at, date);
    pspl_text_draw(14, 224, "LAST", 1, COLOR_MUTED);
    pspl_text_draw(53, 224, date, 1, COLOR_TEXT);
    state->history_count = pspl_history(library, game->id, state->history_offset, rows);
    pspl_text_draw(140, 141, "SESSION HISTORY", 1, COLOR_ACCENT);
    if (!state->history_count) pspl_text_draw(140, 172, "NO COMPLETED SESSIONS", 1, COLOR_MUTED);
    else {
        snprintf(page, sizeof(page), "%lu/%lu", (unsigned long)(state->history_offset / PSPL_HISTORY_ROWS + 1),
                 (unsigned long)((state->history_count - 1) / PSPL_HISTORY_ROWS + 1));
        pspl_text_draw(466 - ui_text_width(page, 1), 141, page, 1, COLOR_MUTED);
    }
    for (i = 0; i < PSPL_HISTORY_ROWS && rows[i]; ++i) {
        float y = 162 + 20 * i;
        const pspl_session_t *record = rows[i];
        time_t start = (time_t)record->started_at;
        struct tm *local = start > 0 ? localtime(&start) : NULL;
        char clock[8];
        if (!local || !strftime(clock, sizeof(clock), "%H:%M", local)) strcpy(clock, "--:--");
        format_date(record->started_at, date);
        snprintf(duration, sizeof(duration), "%02lu:%02u:%02u",
                 (unsigned long)(record->duration_seconds / 3600),
                 (unsigned)(record->duration_seconds / 60 % 60), (unsigned)(record->duration_seconds % 60));
        pspl_gfx_fill_rect(140, y - 2, 328, 19, COLOR_PANEL);
        pspl_text_draw(147, y, date, 1, COLOR_TEXT);
        pspl_text_draw(241, y, clock, 1, COLOR_MUTED);
        pspl_text_draw(461 - ui_text_width(duration, 1), y, duration, 1, COLOR_TEXT);
    }
    pspl_gfx_fill_rect(0, 250, 480, 22, COLOR_PANEL);
    pspl_text_draw(12, 253, "O BACK", 1, COLOR_TEXT);
    if (state->history_count > PSPL_HISTORY_ROWS)
        pspl_text_draw(86, 253, "LEFT/RIGHT HISTORY", 1, COLOR_ACCENT);
    if (demo_mode) pspl_text_draw(252, 253, "SQUARE +45 SEC", 1, COLOR_MUTED);
    pspl_text_draw(400, 253, "TRI MENU", 1, COLOR_TEXT);
}

static int preload_next_cover(const pspl_library_t *library, const ui_state_t *state,
                              const size_t *indices, size_t count,
                              pspl_image_cache_t *images)
{
    size_t visible = state->detail ? 1U :
        (state->navigation.grid ? PSPL_GRID_VISIBLE_ITEMS : PSPL_LIST_VISIBLE_ROWS);
    size_t page_start = count == 0 ? 0 : (state->navigation.selected / visible) * visible;
    size_t page_end = page_start + visible;
    size_t i;
    if (page_end > count) page_end = count;
    for (i = page_start; i < page_end; ++i) {
        const pspl_game_t *game = &library->games[indices[i]];
        if (pspl_image_cache_load_path(images, game->cover_path) != 0) return 1;
    }
    return 0;
}

static int generate_test_session(pspl_library_t *library, pspl_game_t *game, const char *path)
{
    uint32_t now = pspl_library_now();
    pspl_event_t event = { PSPL_EVENT_GAME_STARTED, game->id, now - 45U };
    pspl_game_t before = *game;
    size_t count = library->session_count;
    if (now < 45U || library->active_game_id[0]) return -1;
    if (pspl_library_handle_event(library, &event) != 0) return -1;
    event.type = PSPL_EVENT_GAME_STOPPED;
    event.timestamp = now;
    if (pspl_library_handle_event(library, &event) == 0 &&
        pspl_storage_save(path, library) == 0) return 0;
    *game = before;
    library->session_count = count;
    library->active_game_id[0] = 0;
    library->active_started_at = 0;
    return -1;
}

static uint64_t input_time_us(void)
{
    return (uint64_t)sceKernelGetSystemTimeWide();
}

static unsigned int navigation_direction(unsigned int buttons)
{
    unsigned int direction = 0;
    if ((buttons & PSP_CTRL_UP) != 0) direction |= PSPL_NAV_UP;
    if ((buttons & PSP_CTRL_DOWN) != 0) direction |= PSPL_NAV_DOWN;
    if ((buttons & PSP_CTRL_LEFT) != 0) direction |= PSPL_NAV_LEFT;
    if ((buttons & PSP_CTRL_RIGHT) != 0) direction |= PSPL_NAV_RIGHT;
    return direction;
}

int pspl_ui_run(pspl_library_t *library, const char *database_path, int demo_mode)
{
    pspl_gfx_t gfx;
    pspl_image_cache_t images;
    ui_state_t state;
    size_t *indices = NULL;
    size_t indices_capacity = 0;
    int count;
    size_t count_size;
    int dirty = 1;
    unsigned int previous_buttons = 0;
    pspl_navigation_repeat_t repeat;
    SceCtrlData pad;

    memset(&gfx, 0, sizeof(gfx));
    if (library == NULL || pspl_gfx_init(&gfx) != 0) {
        pspl_text_shutdown();
        pspl_gfx_shutdown(&gfx);
        return -1;
    }
    /* A missing package asset is non-fatal: the text module has a safe outline fallback. */
    (void)pspl_text_init();
    if (pspl_image_cache_init(&images, PSPL_IMAGE_CACHE_CAPACITY) != 0) {
        pspl_text_shutdown();
        pspl_gfx_shutdown(&gfx);
        return -1;
    }
    memset(&state, 0, sizeof(state));
    pspl_navigation_init(&state.navigation);
    (void)pspl_theme_config_load(PSPL_THEME_CONFIG_PATH, &state.saved_theme);
    pspl_theme_set(state.saved_theme.mode, state.saved_theme.accent);
    state.preview_theme = state.saved_theme;
    pspl_navigation_repeat_init(&repeat);
    if (library->game_count > indices_capacity) {
        indices = (size_t *)realloc(indices, library->game_count * sizeof(*indices));
        if (indices == NULL) {
            pspl_image_cache_free(&images);
            pspl_text_shutdown();
            pspl_gfx_shutdown(&gfx);
            return -1;
        }
        indices_capacity = library->game_count;
    }
    if (pspl_navigation_refresh(&state.navigation, library, indices,
                                indices_capacity, &count_size) != 0) {
        free(indices);
        pspl_image_cache_free(&images);
        pspl_text_shutdown();
        pspl_gfx_shutdown(&gfx);
        return -1;
    }
    for (;;) {
        unsigned int pressed, direction;
        size_t visible;
        size_t pages;
        size_t page;
        count = (int)count_size;
        visible = state.navigation.grid ? PSPL_GRID_VISIBLE_ITEMS : PSPL_LIST_VISIBLE_ROWS;
        pages = count == 0 ? 1U : ((size_t)count + visible - 1U) / visible;
        page = count == 0 ? 1U : state.navigation.selected / visible + 1U;
        if (dirty) {
            pspl_image_cache_begin_frame(&images);
            if (pspl_gfx_begin(&gfx) != 0) break;
            pspl_gfx_clear(COLOR_BG);
            if (state.overlay == UI_OVERLAY_SETTINGS) draw_settings(&state);
            else if (state.overlay == UI_OVERLAY_STATS) draw_statistics(library, state.stats_filter);
            else if (state.overlay == UI_OVERLAY_TRACKER) draw_tracker(demo_mode);
            else if (state.overlay == UI_OVERLAY_SAVE_ERROR) {
                pspl_text_draw_centered(10, 106, 460, "SESSION NOT SAVED", 2, COLOR_TEXT);
                pspl_text_draw_centered(10, 146, 460, "CHECK MEMORY STICK    O BACK", 1, COLOR_ACCENT);
            } else {
                if (state.detail) draw_detail(library, &state, indices, demo_mode, &images);
                else {
                    draw_header(&state, demo_mode, (size_t)count, page, pages);
                    if (state.navigation.grid) draw_grid(library, &state, indices, (size_t)count, &images);
                    else draw_list(library, &state, indices, (size_t)count, &images);
                    draw_footer();
                }
                if (state.overlay == UI_OVERLAY_MENU) draw_main_menu(&state);
            }
            pspl_gfx_end(&gfx);
            dirty = 0;

            /*
             * The GU frame is synchronized now. Decode one uncached cover
             * while the stable frame remains visible, then redraw it on the
             * next loop. This prevents large PNGs from blocking a half-built
             * frame during startup or navigation.
             */
            if (state.overlay == UI_OVERLAY_NONE &&
                preload_next_cover(library, &state, indices, (size_t)count, &images))
                dirty = 1;
        }
        if (sceCtrlReadBufferPositive(&pad, 1) <= 0) {
            sceKernelDelayThread(16000);
            continue;
        }
        pressed = pad.Buttons & ~previous_buttons;
        previous_buttons = pad.Buttons;
        direction = pspl_navigation_repeat(&repeat, navigation_direction(pad.Buttons), input_time_us());

        if ((pressed & PSP_CTRL_TRIANGLE) ||
            (state.overlay != UI_OVERLAY_NONE && (pressed & PSP_CTRL_CIRCLE))) {
            if (state.overlay == UI_OVERLAY_NONE) {
                state.overlay = UI_OVERLAY_MENU;
                state.menu_selected = 0;
            } else {
                if (state.overlay == UI_OVERLAY_SETTINGS)
                    pspl_theme_set(state.saved_theme.mode, state.saved_theme.accent);
                state.overlay = UI_OVERLAY_NONE;
            }
            dirty = 1;
        } else if (state.overlay == UI_OVERLAY_STATS) {
            if (pressed & PSP_CTRL_LTRIGGER) {
                state.stats_filter = state.stats_filter == PSPL_PLATFORM_ALL
                    ? PSPL_PLATFORM_OTHER : state.stats_filter - 1;
                dirty = 1;
            } else if (pressed & PSP_CTRL_RTRIGGER) {
                state.stats_filter = state.stats_filter == PSPL_PLATFORM_OTHER
                    ? PSPL_PLATFORM_ALL : state.stats_filter + 1;
                dirty = 1;
            }
        } else if (state.overlay == UI_OVERLAY_MENU) {
            if ((direction & PSPL_NAV_UP) && state.menu_selected > 0) {
                --state.menu_selected;
                dirty = 1;
            } else if ((direction & PSPL_NAV_DOWN) && state.menu_selected < 3) {
                ++state.menu_selected;
                dirty = 1;
            }
            if (pressed & PSP_CTRL_CROSS) {
                if (state.menu_selected == 0) {
                    state.preview_theme = state.saved_theme;
                    state.settings_selected = 0;
                    state.settings_error = 0;
                    state.overlay = UI_OVERLAY_SETTINGS;
                } else if (state.menu_selected == 1) {
                    state.stats_filter = state.navigation.filter;
                    state.overlay = UI_OVERLAY_STATS;
                } else if (state.menu_selected == 2) {
                    state.overlay = UI_OVERLAY_TRACKER;
                } else break;
                dirty = 1;
            }
        } else if (state.overlay == UI_OVERLAY_SETTINGS) {
            int change = 0;
            if ((direction & PSPL_NAV_UP) && state.settings_selected > 0) {
                --state.settings_selected;
                dirty = 1;
            } else if ((direction & PSPL_NAV_DOWN) && state.settings_selected < 3) {
                ++state.settings_selected;
                dirty = 1;
            }
            if ((direction & PSPL_NAV_LEFT) || (pressed & PSP_CTRL_LTRIGGER)) change = -1;
            else if ((direction & PSPL_NAV_RIGHT) || (pressed & PSP_CTRL_RTRIGGER) ||
                     (pressed & PSP_CTRL_CROSS)) change = 1;
            if (change && state.settings_selected < 2) {
                if (state.settings_selected == 0) {
                    state.preview_theme.mode = state.preview_theme.mode == PSPL_THEME_DARK
                        ? PSPL_THEME_LIGHT : PSPL_THEME_DARK;
                } else {
                    int next = (int)state.preview_theme.accent + change;
                    if (next < PSPL_THEME_AMBER) next = PSPL_THEME_ACCENT_COUNT - 1;
                    if (next >= PSPL_THEME_ACCENT_COUNT) next = PSPL_THEME_AMBER;
                    state.preview_theme.accent = (pspl_theme_accent_t)next;
                }
                pspl_theme_set(state.preview_theme.mode, state.preview_theme.accent);
                state.settings_error = 0;
                dirty = 1;
            } else if (pressed & PSP_CTRL_CROSS) {
                if (state.settings_selected == 2 &&
                    pspl_theme_config_save(PSPL_THEME_CONFIG_PATH, &state.preview_theme) != 0) {
                    state.settings_error = 1;
                } else {
                    if (state.settings_selected == 2) state.saved_theme = state.preview_theme;
                    pspl_theme_set(state.saved_theme.mode, state.saved_theme.accent);
                    state.overlay = UI_OVERLAY_NONE;
                }
                dirty = 1;
            }
        } else if (state.overlay == UI_OVERLAY_SAVE_ERROR || state.overlay == UI_OVERLAY_TRACKER) {
            /* Only dismiss buttons handled above are active. */
        } else if ((pressed & PSP_CTRL_SQUARE) && demo_mode && count) {
            pspl_game_t *game = &library->games[indices[state.navigation.selected]];
            if (generate_test_session(library, game, database_path) != 0) {
                state.overlay = UI_OVERLAY_SAVE_ERROR;
            } else {
                state.history_offset = 0;
                if (pspl_navigation_refresh(&state.navigation, library, indices,
                                            indices_capacity, &count_size) != 0) break;
            }
            dirty = 1;
        } else if (state.detail) {
            if (pressed & PSP_CTRL_CIRCLE) {
                state.detail = 0;
                dirty = 1;
            } else if ((direction & PSPL_NAV_RIGHT) &&
                       state.history_offset + PSPL_HISTORY_ROWS < state.history_count) {
                state.history_offset += PSPL_HISTORY_ROWS;
                dirty = 1;
            } else if ((direction & PSPL_NAV_LEFT) && state.history_offset) {
                state.history_offset -= PSPL_HISTORY_ROWS;
                dirty = 1;
            }
        } else if (pressed & PSP_CTRL_SELECT) {
            pspl_navigation_toggle_view(&state.navigation);
            dirty = 1;
        } else if (pressed & PSP_CTRL_START) {
            if (pspl_navigation_change_sort(&state.navigation, library, indices,
                                            indices_capacity, count_size, &count_size) != 0) break;
            dirty = 1;
        } else if (pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) {
            int step = (pressed & PSP_CTRL_LTRIGGER) ? -1 : 1;
            if (pspl_navigation_change_filter(&state.navigation, step, library, indices,
                                              indices_capacity, count_size, &count_size) != 0) break;
            dirty = 1;
        } else if ((pressed & PSP_CTRL_CROSS) && count) {
            state.history_offset = 0;
            state.detail = 1;
            dirty = 1;
        } else if (direction) {
            size_t current = state.navigation.selected;
            pspl_navigation_move(&state.navigation, library, indices, count_size, direction);
            if (current != state.navigation.selected) dirty = 1;
        }
        sceKernelDelayThread(16000);
    }
    free(indices);
    pspl_image_cache_free(&images);
    pspl_text_shutdown();
    pspl_gfx_shutdown(&gfx);
    return 0;
}
