#include "psplibrary/ui.h"
#include "../core/statistics.h"
#include "../tracker/import.h"

#include <pspctrl.h>
#include <psputility.h>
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
#include "../core/preferences.h"
#include "artwork.h"

#define VIEW_PATH DATA_DIR "view.ini"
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
    UI_OVERLAY_SAVE_ERROR
} ui_overlay_t;

enum { OVERVIEW, GRAPH, CALENDAR, RECORDS, HISTORY, TAB_COUNT, FEED_ROWS = 5 };

typedef struct {
    int detail;
    size_t history_offset;
    size_t history_count;
    pspl_platform_t stats_filter;
    activity_report report;
    stats_period period;
    int tab, month, rebuild, report_error;
    const char *notice;
    size_t feed_offset;
    ui_overlay_t overlay;
    size_t menu_selected;
    size_t settings_selected;
    int settings_error;
    ui_language saved_language;
    pspl_theme_config_t saved_theme;
    pspl_theme_config_t preview_theme;
    pspl_navigation_t navigation;
} ui_state_t;

/* Language follows the same preview/apply lifecycle as the active palette. */
static ui_language language;
#define TR(en, ru) (language == LANG_RU ? (ru) : (en))

static const char *platform_label(const char *platform)
{
    if (!strcmp(platform, "ALL")) return TR("All", "Все");
    if (!strcmp(platform, "OTHER")) return TR("Other", "Прочее");
    return platform;
}

static const char *game_unit(size_t count)
{
    if (language != LANG_RU) return count == 1 ? "game" : "games";
    if (count % 100 >= 11 && count % 100 <= 14) return "игр";
    if (count % 10 == 1) return "игра";
    return (count % 10 >= 2 && count % 10 <= 4) ? "игры" : "игр";
}

static void format_date(uint32_t timestamp, char output[16])
{
    time_t value = (time_t)timestamp;
    struct tm *local = timestamp && value > 0 ? localtime(&value) : NULL;
    if (local == NULL || strftime(output, 16, TR("%d/%m/%Y", "%d.%m.%Y"), local) == 0)
        strcpy(output, "--");
}

static void format_playtime(uint64_t seconds, char output[24])
{
    if (seconds < 60)
        snprintf(output, 24, TR("%u sec", "%u сек"), (unsigned)seconds);
    else if (seconds < 3600)
        snprintf(output, 24, TR("%um %02us", "%uм %02uс"), (unsigned)(seconds / 60),
                 (unsigned)(seconds % 60));
    else if (seconds / 3600 > 99999)
        snprintf(output, 24, TR("%lluh", "%lluч"), (unsigned long long)(seconds / 3600));
    else
        snprintf(output, 24, TR("%lluh %02um", "%lluч %02uм"), (unsigned long long)(seconds / 3600),
                 (unsigned)(seconds / 60 % 60));
}

static float ui_text_width(const char *text, int scale)
{
    return (float)pspl_text_width(text, scale);
}

static float right_text(float right, float y, const char *text, int scale, uint32_t color)
{
    float x = right - ui_text_width(text, scale);
    pspl_text_draw(x, y, text, scale, color);
    return x;
}

static float badge(float right, float y, const char *text)
{
    float width = ui_text_width(text, 1) + 18;
    float x = right - width;
    pspl_gfx_fill_rect(x + 2, y, width - 4, 20, COLOR_ACCENT_SOFT);
    pspl_gfx_fill_rect(x, y + 2, width, 16, COLOR_ACCENT_SOFT);
    pspl_text_draw_centered(x, y + 2, width, text, 1, COLOR_TEXT);
    return x;
}

/* Tiny native-size button marks. No dependency on symbol glyphs. */
typedef enum { CROSS, CIRCLE, TRIANGLE, SQUARE, BOOKS } mark_t;
static void mark(mark_t type, float x, float y)
{
    static const unsigned short shapes[][11] = {
        {0, 0x303,0x186,0x0cc,0x078,0x030,0x078,0x0cc,0x186,0x303,0},
        {0x0f8,0x18c,0x306,0x603,0x603,0x603,0x603,0x603,0x306,0x18c,0x0f8},
        {0,0x020,0x070,0x050,0x0d8,0x088,0x18c,0x104,0x306,0x202,0x7ff},
        {0x7ff,0x401,0x401,0x401,0x401,0x401,0x401,0x401,0x401,0x401,0x7ff}
    };
    int j;
    if (type == BOOKS) {
        pspl_gfx_fill_rect(x, y + 3, 4, 12, COLOR_TEXT);
        pspl_gfx_fill_rect(x + 6, y, 4, 15, COLOR_TEXT);
        for (j = 0; j < 4; ++j) pspl_gfx_fill_rect(x + 11 + j, y + 3 + j * 3, 4, 3, COLOR_ACCENT);
        pspl_gfx_fill_rect(x, y + 17, 18, 1, COLOR_MUTED);
        return;
    }
    for (j = 0; j < 11; ++j) {
        unsigned bits = shapes[type][j];
        int i = 0;
        while (bits) {
            int start;
            while (!(bits & 1U)) { ++i; bits >>= 1; }
            start = i;
            while (bits & 1U) { ++i; bits >>= 1; }
            pspl_gfx_fill_rect(x + start, y + j, i - start, 1, COLOR_ACCENT);
        }
    }
}

static void footbar(void)
{
    pspl_gfx_fill_rect(0, 247, 480, 25, COLOR_PANEL);
    pspl_gfx_fill_rect(0, 247, 480, 1, COLOR_BORDER);
}

static void prompt(float x, mark_t button, const char *label)
{
    mark(button, x, 254);
    pspl_text_draw(x + 17, 251, label, 1, COLOR_TEXT);
}

static void key_hint(float x, const char *button, const char *label)
{
    pspl_text_draw(x, 251, button, 1, COLOR_ACCENT);
    pspl_text_draw(x + ui_text_width(button, 1) + 5, 251, label, 1, COLOR_TEXT);
}

static void title_bar(const char *title)
{
    pspl_gfx_fill_rect(0, 0, 480, 35, COLOR_PANEL);
    pspl_gfx_fill_rect(0, 34, 480, 1, COLOR_BORDER);
    mark(BOOKS, 11, 8);
    pspl_text_draw(39, 4, title, 2, COLOR_TEXT);
}

static void draw_header(const ui_state_t *state, int demo_mode, size_t count,
                        size_t page, size_t pages)
{
    const char *sorts[] = {TR("Title", "Название"), TR("Time", "Время"), TR("Recent", "Недавние")};
    const char *platform = platform_label(pspl_platform_name(state->navigation.filter));
    const char *mode = demo_mode == 2 ? TR("Test", "Тест") : demo_mode ? TR("Demo", "Демо") : "";
    const char *title = TR("Library", "Библиотека");
    char text[64];
    float right = 470;
    float left = 39 + ui_text_width(title, 2) + 10;
    title_bar(title);
    if (pages > 1) {
        snprintf(text, sizeof(text), "%lu/%lu", (unsigned long)page, (unsigned long)pages);
        right = right_text(right, 9, text, 1, COLOR_MUTED) - 12;
    }
    right = badge(right, 7, platform) - 12;
    right = right_text(right, 9, sorts[state->navigation.sort], 1, COLOR_TEXT) - 6;
    pspl_gfx_fill_rect(right - 12, 12, 12, 2, COLOR_ACCENT);
    pspl_gfx_fill_rect(right - 12, 16, 8, 2, COLOR_ACCENT);
    pspl_gfx_fill_rect(right - 12, 20, 4, 2, COLOR_ACCENT);
    snprintf(text, sizeof(text), "%s%s%lu %s", mode, demo_mode ? "   " : "",
             (unsigned long)count, game_unit(count));
    pspl_text_draw_clipped(left, 9, right - 20 - left, text, 1, COLOR_MUTED);
}

static const char *import_notice(void)
{
    const tracker_status *t = &tracker_state;
    if (t->failed) return TR("Import failed. Check free space and the backup.",
                              "Ошибка импорта. Проверьте место на карте и копию базы.");
    if (t->skipped) return TR("Damaged sessions kept in inbox. Check your card.",
                               "Повреждённые сеансы оставлены в inbox. Проверьте карту.");
    if (t->pending) return TR("Reopen the library to finish importing sessions.",
                               "Откройте библиотеку ещё раз для завершения импорта.");
    if (t->backup) return TR("Library loaded from backup. Check library.db.",
                              "Загружена резервная копия. Проверьте library.db.");
    /* A standalone PPSSPP package has no CFW launcher or plugin lists. */
    if (!t->installed && (t->xmb || pspl_storage_exists("ms0:/seplugins/GAME.TXT") ||
                          pspl_storage_exists("ms0:/seplugins/POPS.TXT")))
        return TR("Recording unavailable. Restore seplugins/pspltracker.prx.",
                  "Запись недоступна. Верните seplugins/pspltracker.prx.");
    return NULL;
}

static void draw_footer(const char *notice)
{
    footbar();
    if (notice) {
        pspl_gfx_fill_rect(0, 248, 4, 24, COLOR_ACCENT);
        pspl_text_draw_clipped(13, 251, 455, notice, 1, COLOR_TEXT);
        return;
    }
    prompt(11, CROSS, TR("Open", "Открыть"));
    key_hint(103, "SELECT", TR("View", "Вид"));
    key_hint(192, "START", TR("Sort", "Порядок"));
    key_hint(303, "L/R", TR("Filter", "Фильтр"));
    prompt(406, TRIANGLE, TR("Menu", "Меню"));
}

static void focus(float x, float y, float width, float height, int selected)
{
    pspl_gfx_fill_rect(x, y, width, height, selected ? COLOR_SELECTED : COLOR_PANEL);
    if (selected) pspl_gfx_fill_rect(x, y, 3, height, COLOR_SELECTED_BORDER);
}

static void draw_main_menu(const ui_state_t *state)
{
    const char *items[] = {TR("Settings", "Настройки"), TR("Statistics", "Статистика"),
                           TR("Exit PSP Library", "Выйти из PSP Library")};
    size_t i;
    pspl_gfx_fill_rect(0, 0, 480, 272, 0xAA000000U);
    pspl_gfx_fill_rect(115, 42, 250, 188, COLOR_PANEL);
    pspl_gfx_fill_rect(115, 42, 250, 2, COLOR_ACCENT);
    mark(BOOKS, 134, 57);
    pspl_text_draw(162, 53, TR("Menu", "Меню"), 2, COLOR_TEXT);
    right_text(347, 59, "v1.5", 1, COLOR_MUTED);
    for (i = 0; i < 3; ++i) {
        int selected = i == state->menu_selected;
        float y = 89 + i * 33;
        focus(127, y, 226, 31, selected);
        pspl_text_draw(140, y + 7, items[i], 1, COLOR_TEXT);
        if (selected) right_text(343, y + 6, ">", 1, COLOR_ACCENT);
    }
    pspl_gfx_fill_rect(127, 193, 226, 1, COLOR_BORDER);
    mark(CROSS, 139, 207);
    pspl_text_draw(157, 204, TR("Select", "Выбрать"), 1, COLOR_TEXT);
    mark(CIRCLE, 262, 207);
    pspl_text_draw(280, 204, TR("Close", "Закрыть"), 1, COLOR_TEXT);
}

static void draw_settings(const ui_state_t *state)
{
    static const char *const accents[2][PSPL_THEME_ACCENT_COUNT] = {
        {"Amber", "Ocean", "Mint", "Forest", "Violet", "Rose", "Crimson"},
        {"Янтарь", "Океан", "Мята", "Лес", "Фиолетовый", "Роза", "Малиновый"}
    };
    const char *labels[] = {TR("Language", "Язык"), TR("Theme", "Тема"), TR("Accent", "Цвет"),
                            TR("Apply", "Применить"), TR("Cancel", "Отмена")};
    const char *values[] = {TR("English", "Русский"),
        state->preview_theme.mode == PSPL_THEME_LIGHT ? TR("Light", "Светлая") : TR("Dark", "Тёмная"),
        accents[language == LANG_RU][state->preview_theme.accent]};
    size_t i;
    title_bar(TR("Settings", "Настройки"));
    right_text(466, 9, "PSP Library   v1.4.2", 1, COLOR_MUTED);
    for (i = 0; i < 5; ++i) {
        float y = 45 + i * 36 + (i >= 3 ? 15 : 0);
        int selected = i == state->settings_selected;
        focus(22, y, 436, 34, selected);
        pspl_text_draw(36, y + 9, labels[i], 1, selected || i >= 3 ? COLOR_TEXT : COLOR_MUTED);
        if (i < 3) {
            pspl_text_draw(171, y + 9, values[i], 1, COLOR_TEXT);
            if (selected) {
                pspl_text_draw(151, y + 9, "<", 1, COLOR_ACCENT);
                pspl_text_draw(438, y + 9, ">", 1, COLOR_ACCENT);
            }
        } else if (selected) mark(i == 3 ? CROSS : CIRCLE, 429, y + 11);
    }
    for (i = 0; i < PSPL_THEME_ACCENT_COUNT; ++i) {
        float x = 278 + i * 21;
        const pspl_theme_t *sample = pspl_theme_get(state->preview_theme.mode, (pspl_theme_accent_t)i);
        pspl_gfx_fill_rect(x, 128, 14, 13, sample->accent);
        if (i == (size_t)state->preview_theme.accent)
            pspl_gfx_rect(x - 2, 126, 18, 17, COLOR_TEXT, 1);
    }
    footbar();
    if (state->settings_error) {
        pspl_text_draw_centered(0, 251, 480, TR("Could not save. Try again.", "Не удалось сохранить. Повторите попытку."), 1, COLOR_ACCENT);
    } else {
        key_hint(12, "L/R", TR("Change", "Изменить"));
        prompt(197, CROSS, TR("Select", "Выбрать"));
        prompt(393, CIRCLE, TR("Cancel", "Отмена"));
    }
}

static void empty_filter(void)
{
    pspl_text_draw_centered(10, 106, 460, TR("No games here", "Здесь пока нет игр"), 2, COLOR_TEXT);
    pspl_text_draw_centered(10, 139, 460, TR("Use L/R to switch platforms", "Смените платформу кнопками L/R"), 1, COLOR_MUTED);
}

static void draw_grid(const pspl_library_t *library, const ui_state_t *state,
                      const size_t *indices, size_t count, pspl_image_cache_t *images)
{
    size_t start = (state->navigation.selected / PSPL_GRID_VISIBLE_ITEMS) * PSPL_GRID_VISIBLE_ITEMS;
    size_t i;
    if (!count) empty_filter();
    for (i = start; i < count && i < start + PSPL_GRID_VISIBLE_ITEMS; ++i) {
        const pspl_game_t *game = &library->games[indices[i]];
        const char *platform = platform_label(game->platform);
        size_t slot = i - start;
        float x = 9 + (slot % PSPL_GRID_COLUMNS) * 157;
        float y = 42 + (slot / PSPL_GRID_COLUMNS) * 102;
        int selected = i == state->navigation.selected;
        char duration[24];
        format_playtime(game->total_seconds, duration);
        pspl_gfx_fill_rect(x, y, 148, 95, selected ? COLOR_SELECTED : COLOR_PANEL);
        if (selected) pspl_gfx_rect(x - 2, y - 2, 152, 99, COLOR_SELECTED_BORDER, 2);
        if (artwork_uses_wide_layout(images, game->cover_path)) {
            /* Keep the same title position for landscape art and placeholders. */
            float info = ui_text_width(duration, 1);
            float name = ui_text_width(platform, 1);
            if (info < name) info = name;
            if (info < 37) info = 37;
            if (info > 87) info = 87;
            pspl_image_draw(images, game, x + 5, y + 5, 134 - info, 53);
            pspl_text_draw_centered(x + 142 - info, y + 8, info, platform, 1, selected ? COLOR_TEXT : COLOR_ACCENT);
            pspl_text_draw_centered(x + 142 - info, y + 31, info, duration, 1, COLOR_TEXT);
            pspl_text_draw_wrapped(x + 6, y + 60, 137, game->title, 1, 2, COLOR_TEXT);
        } else {
            pspl_image_draw(images, game, x + 5, y + 6, 55, 83);
            pspl_text_draw_wrapped(x + 67, y + 5, 77, game->title, 1, 3, COLOR_TEXT);
            pspl_text_draw_clipped(x + 67, y + 55, 76, platform, 1, selected ? COLOR_TEXT : COLOR_ACCENT);
            pspl_text_draw_clipped(x + 67, y + 73, 76, duration, 1, COLOR_TEXT);
        }
    }
}

static void draw_list(const pspl_library_t *library, const ui_state_t *state,
                      const size_t *indices, size_t count, pspl_image_cache_t *images)
{
    size_t start = (state->navigation.selected / PSPL_LIST_VISIBLE_ROWS) * PSPL_LIST_VISIBLE_ROWS;
    size_t i;
    if (!count) empty_filter();
    for (i = start; i < count && i < start + PSPL_LIST_VISIBLE_ROWS; ++i) {
        const pspl_game_t *game = &library->games[indices[i]];
        float y = 40 + (i - start) * 34;
        char duration[24];
        int selected = i == state->navigation.selected;
        focus(9, y, 462, 32, selected);
        pspl_image_draw_compact(images, game, 18, y + 3, 32, 26);
        pspl_text_draw_clipped(59, y + 8, 249, game->title, 1, COLOR_TEXT);
        pspl_text_draw_clipped(316, y + 8, 55, platform_label(game->platform), 1, selected ? COLOR_TEXT : COLOR_ACCENT);
        format_playtime(game->total_seconds, duration);
        right_text(461, y + 8, duration, 1, COLOR_TEXT);
    }
}

static void draw_stat(float x, float y, float width, const char *label, const char *value, int main)
{
    int scale = ui_text_width(value, 2) <= width - 12 ? 2 : 1;
    pspl_gfx_fill_rect(x, y, width, 49, COLOR_PANEL);
    pspl_text_draw_clipped(x + 8, y + 4, width - 12, label, 1, COLOR_MUTED);
    pspl_text_draw_clipped(x + 8, y + (scale == 2 ? 19 : 24), width - 12, value, scale,
                           main ? COLOR_ACCENT : COLOR_TEXT);
}

static const char *month_label(int month, int full)
{
    static const char *const names[2][12] = {
        {"January","February","March","April","May","June","July","August","September","October","November","December"},
        {"Январь","Февраль","Март","Апрель","Май","Июнь","Июль","Август","Сентябрь","Октябрь","Ноябрь","Декабрь"}
    };
    static const char *const short_names[2][12] = {
        {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"},
        {"Янв","Фев","Мар","Апр","Май","Июн","Июл","Авг","Сен","Окт","Ноя","Дек"}
    };
    return full ? names[language == LANG_RU][month % 12] : short_names[language == LANG_RU][month % 12];
}

static const char *weekday(int i)
{
    static const char *const days[2][7] = {
        {"Mon","Tue","Wed","Thu","Fri","Sat","Sun"},
        {"Пн","Вт","Ср","Чт","Пт","Сб","Вс"}
    };
    return days[language == LANG_RU][i % 7];
}

static void draw_overview(const pspl_summary_t *s)
{
    char total[24], sessions[24], games[16];
    size_t i;
    format_playtime(s->seconds, total);
    snprintf(sessions, sizeof(sessions), "%llu", (unsigned long long)s->sessions);
    snprintf(games, sizeof(games), "%lu", (unsigned long)s->games);
    draw_stat(12, 72, 179, TR("Play time", "Время в игре"), total, 1);
    draw_stat(197, 72, 138, TR("Sessions", "Сеансы"), sessions, 0);
    draw_stat(341, 72, 127, TR("Games", "Игры"), games, 0);
    if (!s->top[0])
        pspl_text_draw_centered(12, 164, 456, TR("No play time yet", "Пока нет данных"), 2, COLOR_MUTED);
    for (i = 0; i < PSPL_TOP_GAMES && s->top[i]; ++i) {
        const pspl_game_t *g = s->top[i];
        float y = 127 + 23 * i;
        float bar = 430.0f * s->top_seconds[i] / s->top_seconds[0];
        char rank[2] = { (char)('1' + i), 0 };
        format_playtime(s->top_seconds[i], total);
        pspl_text_draw(14, y, rank, 1, COLOR_ACCENT);
        pspl_text_draw_clipped(35, y, 261, g->title, 1, COLOR_TEXT);
        pspl_text_draw_clipped(303, y, 53, platform_label(g->platform), 1, COLOR_MUTED);
        right_text(465, y, total, 1, COLOR_TEXT);
        pspl_gfx_fill_rect(35, y + 18, 430, 2, COLOR_ACCENT_SOFT);
        pspl_gfx_fill_rect(35, y + 18, bar < 1 ? 1 : bar, 2, COLOR_ACCENT);
    }
}

static void draw_chart(const activity_report *a, stats_period period)
{
    unsigned i, peak = 0;
    float step = 456.0f / a->bins;
    char text[32];
    for (i = 1; i < a->bins; ++i)
        if (a->bars[i] > a->bars[peak]) peak = i;
    format_playtime(a->seconds, text);
    pspl_text_draw(15, 73, text, 2, COLOR_TEXT);
    if (period == STATS_ALL && !a->year_step) {
        snprintf(text, sizeof(text), "%d", a->first_year);
        right_text(464, 78, text, 1, COLOR_MUTED);
    }
    pspl_gfx_fill_rect(12, 216, 456, 1, COLOR_BORDER);
    for (i = 0; i < a->bins; ++i) {
        float x = 12 + (i + 0.5f) * step;
        int w = step > 60 ? 32 : (int)(step * 0.62f);
        int h = (int)(91.0f * a->bars[i] / a->bars[peak]);
        if (a->bars[i]) {
            if (h < 3) h = 3;
            pspl_gfx_fill_rect((int)x - w/2, 216 - h, w, h, COLOR_ACCENT);
            if (i != peak) pspl_gfx_fill_rect((int)x - w/2, 216 - h, w, h, (COLOR_BG & 0xFFFFFFU) | 0x77000000U);
        }
        if (i == peak) {
            float left;
            format_playtime(a->bars[i], text);
            left = x - ui_text_width(text, 1) / 2;
            if (left < 12) left = 12;
            if (left + ui_text_width(text, 1) > 468) left = 468 - ui_text_width(text, 1);
            pspl_text_draw(left, 103, text, 1, COLOR_ACCENT);
        }
        if (period == STATS_WEEK)
            snprintf(text, sizeof(text), "%s", weekday(a->weekday + 1 + (int)i));
        else if (period == STATS_MONTH) {
            if (i && (i + 1) % 5 && i != a->bins - 1) continue;
            if (i != a->bins - 1 && i + 3 >= a->bins) continue;
            snprintf(text, sizeof(text), "%u", i + 1);
        } else if (period == STATS_TODAY) {
            if (i % 3) continue;
            snprintf(text, sizeof(text), "%02u", i);
        } else if (a->year_step) {
            if (step < 36 && i % 2) continue;
            snprintf(text, sizeof(text), "%d", a->first_year + (int)i * a->year_step);
        } else {
            snprintf(text, sizeof(text), "%s", month_label((int)i, 0));
        }
        pspl_text_draw_centered(x - 18, 221, 36, text, 1, i == peak ? COLOR_ACCENT : COLOR_MUTED);
    }
}

static void draw_calendar(const activity_report *a)
{
    unsigned i;
    char text[32];
    for (i = 0; i < 7; ++i)
        pspl_text_draw_centered(12 + i*40, 72, 36, weekday((int)i), 1, COLOR_MUTED);
    for (i = 0; i < a->bins; ++i) {
        unsigned cell = (unsigned)a->first_weekday + i;
        int x = 12 + 40 * (cell % 7), y = 94 + 24 * (cell / 7);
        uint32_t ink = COLOR_MUTED;
        pspl_gfx_fill_rect(x, y, 36, 21, COLOR_ACCENT_SOFT);
        if (a->bars[i]) {
            float intensity = (float)a->bars[i] / a->best_seconds;
            unsigned alpha = intensity > 0.65f ? 255 : intensity > 0.25f ? 211 : 90;
            pspl_gfx_fill_rect(x, y, 36, 21, (alpha << 24) | (COLOR_ACCENT & 0xFFFFFFU));
            ink = alpha < 150 ? COLOR_TEXT : pspl_theme_current()->accent_text;
        }
        snprintf(text, sizeof(text), "%u", i+1);
        pspl_text_draw_centered(x, y + 2, 36, text, 1, ink);
    }
    pspl_gfx_fill_rect(307, 79, 1, 150, COLOR_BORDER);
    format_playtime(a->seconds, text);
    pspl_text_draw(326, 77, TR("Play time", "Время в игре"), 1, COLOR_MUTED);
    pspl_text_draw_clipped(326, 94, 143, text, 2, COLOR_ACCENT);
    pspl_text_draw(326, 131, TR("Active days", "Дней в игре"), 1, COLOR_MUTED);
    snprintf(text, sizeof(text), "%u", a->days);
    pspl_text_draw(326, 148, text, 2, COLOR_TEXT);
    pspl_text_draw(326, 185, TR("Sessions", "Сеансы"), 1, COLOR_MUTED);
    snprintf(text, sizeof(text), "%lu", (unsigned long)a->count);
    pspl_text_draw(326, 202, text, 2, COLOR_TEXT);
}

static void draw_records(const activity_report *a)
{
    const activity_row *longest = &a->rows[a->longest];
    const char *labels[] = {TR("Longest session", "Самый долгий сеанс"),
        TR("Most active day", "Самый активный день"), TR("Longest streak", "Лучшая серия")};
    char value[24], date[16], end[16], range[40];
    int i;
    for (i = 0; i < 3; ++i) {
        float y = 75 + i*56;
        if (i == 0) format_playtime(longest->session->duration_seconds, value);
        else if (i == 1) format_playtime(a->best_seconds, value);
        else {
            unsigned n = a->streak;
            const char *unit = n % 100 >= 11 && n % 100 <= 14 ? "дней" :
                               n % 10 == 1 ? "день" : n % 10 >= 2 && n % 10 <= 4 ? "дня" : "дней";
            snprintf(value, sizeof(value), "%u %s", n, TR(n == 1 ? "day" : "days", unit));
        }
        pspl_text_draw(16, y, labels[i], 1, COLOR_MUTED);
        if (!i) {
            format_date(longest->session->started_at, date);
            pspl_text_draw(16, y + 20, date, 1, COLOR_TEXT);
            pspl_text_draw_clipped(102, y + 20, 208, longest->game->title, 1, COLOR_TEXT);
        } else {
            format_date(i == 1 ? a->best_day : a->streak_start, date);
            if (i == 2 && a->streak > 1) {
                format_date(a->streak_end, end);
                snprintf(range, sizeof(range), "%s - %s", date, end);
                pspl_text_draw(16, y + 20, range, 1, COLOR_TEXT);
            } else pspl_text_draw(16, y + 20, date, 1, COLOR_TEXT);
        }
        right_text(463, y + 5, value, 2, COLOR_ACCENT);
        if (i < 2) pspl_gfx_fill_rect(16, y + 45, 448, 1, COLOR_BORDER);
    }
}

static void draw_feed(const activity_report *a, size_t offset)
{
    size_t i;
    char text[32];
    pspl_text_draw(14, 70, TR("Recent sessions", "Последние сеансы"), 1, COLOR_MUTED);
    snprintf(text, sizeof(text), "%lu/%lu", (unsigned long)(offset / FEED_ROWS + 1),
             (unsigned long)((a->count - 1) / FEED_ROWS + 1));
    right_text(464, 70, text, 1, COLOR_MUTED);
    for (i = 0; i < FEED_ROWS && offset + i < a->count; ++i) {
        const activity_row *r = a->rows + offset + i;
        time_t start = (time_t)r->session->started_at;
        struct tm *d = localtime(&start);
        float y = 95 + 30*i;
        if (!d || !strftime(text, sizeof(text), TR("%d/%m/%y  %H:%M", "%d.%m.%y  %H:%M"), d)) strcpy(text, "--");
        pspl_text_draw(14, y, text, 1, COLOR_MUTED);
        pspl_text_draw_clipped(120, y, 186, r->game->title, 1, COLOR_TEXT);
        pspl_text_draw_clipped(313, y, 51, platform_label(r->game->platform), 1, COLOR_ACCENT);
        format_playtime(r->session->duration_seconds, text);
        right_text(465, y, text, 1, COLOR_TEXT);
        if (i + 1 < FEED_ROWS && offset + i + 1 < a->count)
            pspl_gfx_fill_rect(14, y + 23, 451, 1, COLOR_BORDER);
    }
}

static void draw_statistics(const ui_state_t *state)
{
    const char *tabs[] = {TR("Overview","Обзор"), TR("Chart","График"), TR("Calendar","Календарь"),
                          TR("Records","Рекорды"), TR("History","История")};
    const char *periods[] = {TR("All time","Всё время"), TR("Last 7 days","7 дней"),
                             TR("This month","Этот месяц"), TR("This year","Этот год"), TR("Today","Сегодня")};
    const activity_report *a = &state->report;
    int i, calendar = state->tab == CALENDAR;
    char label[48];
    float right;
    title_bar(TR("Statistics", "Статистика"));
    right = badge(468, 7, platform_label(pspl_platform_name(state->stats_filter))) - 14;
    if (calendar) {
        snprintf(label, sizeof(label), "%s %d", month_label(state->month, 1), state->month / 12);
        right_text(right, 9, label, 1, COLOR_TEXT);
    } else right_text(right, 9, periods[state->period], 1, COLOR_TEXT);
    pspl_gfx_fill_rect(0, 62, 480, 1, COLOR_BORDER);
    for (i = 0; i < TAB_COUNT; ++i) {
        int x = 5 + i * 94;
        pspl_text_draw_centered(x, 40, 94, tabs[i], 1, i == state->tab ? COLOR_ACCENT : COLOR_MUTED);
        if (i == state->tab) pspl_gfx_fill_rect(x + 10, 61, 74, 2, COLOR_ACCENT);
    }
    if (state->report_error)
        pspl_text_draw_centered(0, 138, 480, TR("Not enough memory", "Недостаточно памяти"), 2, COLOR_TEXT);
    else if (state->tab == OVERVIEW) draw_overview(&a->totals);
    else if (calendar) draw_calendar(a);
    else if (!a->count)
        pspl_text_draw_centered(0, 138, 480, TR("No sessions in this period", "За этот период сеансов нет"), 2, COLOR_MUTED);
    else if (state->tab == GRAPH) draw_chart(a, state->period);
    else if (state->tab == RECORDS) draw_records(a);
    else draw_feed(a, state->feed_offset);
    footbar();
    prompt(11, CIRCLE, TR("Back", "Назад"));
    key_hint(92, "< >", TR("Tab", "Раздел"));
    if (!calendar) prompt(187, SQUARE, TR("Period","Период"));
    if (calendar || (state->tab == HISTORY && a->count > FEED_ROWS)) {
        int x = calendar ? 186 : 273;
        for (i = 0; i < 4; ++i) {
            pspl_gfx_fill_rect(x+4-i, 254+i, 2+i*2, 1, COLOR_ACCENT);
            pspl_gfx_fill_rect(x+4-i, 264-i, 2+i*2, 1, COLOR_ACCENT);
        }
        pspl_text_draw(x+15, 251, calendar ? TR("Month","Месяц") : TR("Page","Стр."), 1, COLOR_TEXT);
    }
    key_hint(371, "L/R", TR("Filter", "Фильтр"));
}

static int stats_input(ui_state_t *state, unsigned pressed, unsigned direction)
{
    if (pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) {
        int step = pressed & PSP_CTRL_LTRIGGER ? -1 : 1;
        state->stats_filter = (pspl_platform_t)(((int)state->stats_filter + step + PSPL_PLATFORM_OTHER + 1)
                                               % (PSPL_PLATFORM_OTHER + 1));
        state->rebuild = 1;
    } else if (direction & (PSPL_NAV_LEFT | PSPL_NAV_RIGHT)) {
        int old = state->tab;
        int step = direction & PSPL_NAV_LEFT ? -1 : 1;
        state->tab = (old + step + TAB_COUNT) % TAB_COUNT;
        if (old == CALENDAR || state->tab == CALENDAR) state->rebuild = 1;
    } else if (state->tab == CALENDAR) {
        if ((direction & PSPL_NAV_UP) && state->month > 1970 * 12) --state->month;
        else if ((direction & PSPL_NAV_DOWN) && state->month < stats_month(pspl_library_now())) ++state->month;
        else return 0;
        state->rebuild = 1;
    } else if (pressed & PSP_CTRL_SQUARE) {
        state->period = (stats_period)((state->period + 1) % STATS_PERIODS);
        state->rebuild = 1;
    } else if (state->tab == HISTORY) {
        if ((direction & PSPL_NAV_UP) && state->feed_offset) state->feed_offset -= FEED_ROWS;
        else if ((direction & PSPL_NAV_DOWN) && state->feed_offset + FEED_ROWS < state->report.count)
            state->feed_offset += FEED_ROWS;
        else return 0;
    } else return 0;
    if (state->rebuild) state->feed_offset = 0;
    return 1;
}

static void draw_detail(const pspl_library_t *library, ui_state_t *state,
                        const size_t *indices, int demo_mode, pspl_image_cache_t *images)
{
    const pspl_game_t *game = &library->games[indices[state->navigation.selected]];
    const pspl_session_t *rows[PSPL_HISTORY_ROWS] = { NULL };
    char duration[24], date[16], sessions[16], page[32];
    int wide = artwork_uses_wide_layout(images, game->cover_path);
    float title_width = 383;
    float title_y = ui_text_width(game->title, 2) <= title_width ? 13 : 1;
    size_t i;
    pspl_gfx_fill_rect(0, 0, 480, 51, COLOR_PANEL);
    pspl_gfx_fill_rect(0, 50, 480, 1, COLOR_BORDER);
    pspl_text_draw_wrapped(12, title_y, title_width, game->title, 2, 2, COLOR_TEXT);
    badge(468, 15, platform_label(game->platform));
    if (wide) pspl_image_draw(images, game, 12, 63, 144, 81);
    else pspl_image_draw(images, game, 43, 59, 82, 116);
    format_playtime(game->total_seconds, duration);
    draw_stat(168, 59, 113, TR("Play time", "Время в игре"), duration, 1);
    snprintf(sessions, sizeof(sessions), "%lu", (unsigned long)game->session_count);
    draw_stat(285, 59, 77, TR("Sessions", "Сеансы"), sessions, 0);
    format_playtime(game->session_count ? game->total_seconds / game->session_count : 0, duration);
    draw_stat(366, 59, 102, TR("Average", "В среднем"), duration, 0);
    if (wide) {
        format_date(game->first_started_at, date);
        pspl_text_draw(12, 159, TR("First played", "Первый запуск"), 1, COLOR_MUTED);
        pspl_text_draw(12, 176, date, 1, COLOR_TEXT);
        format_date(game->last_started_at, date);
        pspl_text_draw(12, 201, TR("Last played", "Последний запуск"), 1, COLOR_MUTED);
        pspl_text_draw(12, 218, date, 1, COLOR_TEXT);
    } else {
        format_date(game->first_started_at, date);
        pspl_text_draw(12, 188, TR("First", "Впервые"), 1, COLOR_MUTED);
        right_text(155, 188, date, 1, COLOR_TEXT);
        format_date(game->last_started_at, date);
        pspl_text_draw(12, 212, TR("Latest", "Последний"), 1, COLOR_MUTED);
        right_text(155, 212, date, 1, COLOR_TEXT);
    }
    state->history_count = pspl_history(library, game->id, state->history_offset, rows);
    pspl_text_draw(168, 117, TR("Session history", "История сеансов"), 1, COLOR_TEXT);
    if (!state->history_count) {
        pspl_text_draw(168, 159, TR("No completed sessions", "Сеансов пока нет"), 1, COLOR_MUTED);
    } else if (state->history_count > PSPL_HISTORY_ROWS) {
        snprintf(page, sizeof(page), "%lu/%lu", (unsigned long)(state->history_offset / PSPL_HISTORY_ROWS + 1),
                 (unsigned long)((state->history_count - 1) / PSPL_HISTORY_ROWS + 1));
        right_text(466, 117, page, 1, COLOR_MUTED);
    }
    for (i = 0; i < PSPL_HISTORY_ROWS && rows[i]; ++i) {
        float y = 142 + 25 * i;
        const pspl_session_t *record = rows[i];
        time_t start = (time_t)record->started_at;
        struct tm *local = start > 0 ? localtime(&start) : NULL;
        char clock[8];
        if (!local || !strftime(clock, sizeof(clock), "%H:%M", local)) strcpy(clock, "--:--");
        format_date(record->started_at, date);
        snprintf(duration, sizeof(duration), "%02lu:%02u:%02u",
                 (unsigned long)(record->duration_seconds / 3600),
                 (unsigned)(record->duration_seconds / 60 % 60), (unsigned)(record->duration_seconds % 60));
        pspl_gfx_fill_rect(168, y - 4, 300, 1, COLOR_BORDER);
        pspl_gfx_fill_rect(169, y + 6, 5, 5, !i && !state->history_offset ? COLOR_ACCENT : COLOR_MUTED);
        pspl_text_draw(183, y, date, 1, COLOR_TEXT);
        pspl_text_draw(287, y, clock, 1, COLOR_MUTED);
        right_text(465, y, duration, 1, COLOR_TEXT);
    }
    footbar();
    prompt(12, CIRCLE, TR("Back", "Назад"));
    if (state->history_count > PSPL_HISTORY_ROWS)
        key_hint(103, "< >", TR("History", "История"));
    if (demo_mode) prompt(247, SQUARE, TR("+45 sec", "+45 сек"));
    prompt(406, TRIANGLE, TR("Menu", "Меню"));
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
    if (demo_mode != 2)
        (void)view_load(VIEW_PATH, &state.navigation, &state.stats_filter);
    (void)preferences_load(PSPL_THEME_CONFIG_PATH, &state.saved_theme, &language);
    if (language == LANG_SYSTEM) {
        int system = 0;
        language = sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &system) == 0 &&
                   system == PSP_SYSTEMPARAM_LANGUAGE_RUSSIAN ? LANG_RU : LANG_EN;
    }
    state.saved_language = language;
    if (demo_mode != 2) state.notice = import_notice();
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
        int view_changed = 0;
        size_t visible;
        size_t pages;
        size_t page;
        count = (int)count_size;
        visible = state.navigation.grid ? PSPL_GRID_VISIBLE_ITEMS : PSPL_LIST_VISIBLE_ROWS;
        pages = count == 0 ? 1U : ((size_t)count + visible - 1U) / visible;
        page = count == 0 ? 1U : state.navigation.selected / visible + 1U;
        if (dirty) {
            if (state.overlay == UI_OVERLAY_STATS && state.rebuild) {
                stats_period period = state.tab == CALENDAR ? STATS_MONTH : state.period;
                state.report_error = activity_build(library, state.stats_filter, period, pspl_library_now(),
                    state.tab == CALENDAR ? state.month : 0, &state.report) != 0;
                state.rebuild = 0;
            }
            pspl_image_cache_begin_frame(&images);
            if (pspl_gfx_begin(&gfx) != 0) break;
            pspl_gfx_clear(COLOR_BG);
            if (state.overlay == UI_OVERLAY_SETTINGS) draw_settings(&state);
            else if (state.overlay == UI_OVERLAY_STATS) draw_statistics(&state);
            else if (state.overlay == UI_OVERLAY_SAVE_ERROR) {
                pspl_text_draw_centered(10, 106, 460, TR("Could not save", "Не удалось сохранить"), 2, COLOR_TEXT);
                pspl_text_draw_centered(10, 146, 460, TR("Check Memory Stick    O Back", "Проверьте карту памяти    O Назад"), 1, COLOR_ACCENT);
            } else {
                if (state.detail) draw_detail(library, &state, indices, demo_mode, &images);
                else {
                    draw_header(&state, demo_mode, (size_t)count, page, pages);
                    if (state.navigation.grid) draw_grid(library, &state, indices, (size_t)count, &images);
                    else draw_list(library, &state, indices, (size_t)count, &images);
                    draw_footer(state.notice);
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
        if (state.notice && pressed) {
            state.notice = NULL;
            dirty = 1;
        }
        previous_buttons = pad.Buttons;
        direction = pspl_navigation_repeat(&repeat, navigation_direction(pad.Buttons), input_time_us());

        if ((pressed & PSP_CTRL_TRIANGLE) ||
            (state.overlay != UI_OVERLAY_NONE && (pressed & PSP_CTRL_CIRCLE))) {
            if (state.overlay == UI_OVERLAY_NONE) {
                state.overlay = UI_OVERLAY_MENU;
                state.menu_selected = 0;
            } else {
                if (state.overlay == UI_OVERLAY_SETTINGS) {
                    language = state.saved_language;
                    pspl_theme_set(state.saved_theme.mode, state.saved_theme.accent);
                }
                if (state.overlay == UI_OVERLAY_STATS) activity_free(&state.report);
                state.overlay = UI_OVERLAY_NONE;
            }
            dirty = 1;
        } else if (state.overlay == UI_OVERLAY_STATS) {
            view_changed = pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER);
            dirty = stats_input(&state, pressed, direction);
        } else if (state.overlay == UI_OVERLAY_MENU) {
            if ((direction & PSPL_NAV_UP) && state.menu_selected > 0) {
                --state.menu_selected;
                dirty = 1;
            } else if ((direction & PSPL_NAV_DOWN) && state.menu_selected < 2) {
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
                    state.overlay = UI_OVERLAY_STATS;
                    state.tab = OVERVIEW;
                    state.month = stats_month(pspl_library_now());
                    state.feed_offset = 0;
                    state.rebuild = 1;
                } else break;
                dirty = 1;
            }
        } else if (state.overlay == UI_OVERLAY_SETTINGS) {
            int change = 0;
            if ((direction & PSPL_NAV_UP) && state.settings_selected > 0) {
                --state.settings_selected;
                dirty = 1;
            } else if ((direction & PSPL_NAV_DOWN) && state.settings_selected < 4) {
                ++state.settings_selected;
                dirty = 1;
            }
            if ((direction & PSPL_NAV_LEFT) || (pressed & PSP_CTRL_LTRIGGER)) change = -1;
            else if ((direction & PSPL_NAV_RIGHT) || (pressed & PSP_CTRL_RTRIGGER) ||
                     (pressed & PSP_CTRL_CROSS)) change = 1;
            if (change && state.settings_selected < 3) {
                if (state.settings_selected == 0) {
                    language = language == LANG_EN ? LANG_RU : LANG_EN;
                } else if (state.settings_selected == 1) {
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
                if (state.settings_selected == 3 &&
                    preferences_save(PSPL_THEME_CONFIG_PATH, &state.preview_theme, language) != 0) {
                    state.settings_error = 1;
                } else {
                    if (state.settings_selected == 3) {
                        state.saved_theme = state.preview_theme;
                        state.saved_language = language;
                    }
                    language = state.saved_language;
                    pspl_theme_set(state.saved_theme.mode, state.saved_theme.accent);
                    state.overlay = UI_OVERLAY_NONE;
                }
                dirty = 1;
            }
        } else if (state.overlay == UI_OVERLAY_SAVE_ERROR) {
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
            dirty = view_changed = 1;
        } else if (pressed & PSP_CTRL_START) {
            if (pspl_navigation_change_sort(&state.navigation, library, indices,
                                            indices_capacity, count_size, &count_size) != 0) break;
            dirty = view_changed = 1;
        } else if (pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) {
            int step = (pressed & PSP_CTRL_LTRIGGER) ? -1 : 1;
            if (pspl_navigation_change_filter(&state.navigation, step, library, indices,
                                              indices_capacity, count_size, &count_size) != 0) break;
            dirty = view_changed = 1;
        } else if ((pressed & PSP_CTRL_CROSS) && count) {
            state.history_offset = 0;
            state.detail = 1;
            dirty = 1;
        } else if (direction) {
            size_t current = state.navigation.selected;
            pspl_navigation_move(&state.navigation, library, indices, count_size, direction);
            if (current != state.navigation.selected) dirty = 1;
        }
        /* HOME can exit without another iteration. Save only explicit changes,
           outside GU drawing, and keep TEST 100 isolated. */
        if (view_changed && demo_mode != 2 &&
            view_save(VIEW_PATH, &state.navigation, state.stats_filter) != 0) {
            activity_free(&state.report);
            state.overlay = UI_OVERLAY_SAVE_ERROR;
            dirty = 1;
        }
        sceKernelDelayThread(16000);
    }
    activity_free(&state.report);
    free(indices);
    pspl_image_cache_free(&images);
    pspl_text_shutdown();
    pspl_gfx_shutdown(&gfx);
    return 0;
}
