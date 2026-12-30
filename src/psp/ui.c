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
    if (tracker_state.failed || tracker_state.skipped) {
        pspl_text_draw(left, 9, TR("! Tracker", "! Трекер"), 1, COLOR_ACCENT);
    } else {
        snprintf(text, sizeof(text), "%s%s%lu %s", mode, demo_mode ? "   " : "",
                 (unsigned long)count, game_unit(count));
        pspl_text_draw_clipped(left, 9, right - 20 - left, text, 1, COLOR_MUTED);
    }
}

static void draw_footer(void)
{
    footbar();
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
                           TR("Tracker", "Трекер"), TR("Exit PSP Library", "Выйти из PSP Library")};
    size_t i;
    pspl_gfx_fill_rect(0, 0, 480, 272, 0xAA000000U);
    pspl_gfx_fill_rect(115, 24, 250, 224, COLOR_PANEL);
    pspl_gfx_fill_rect(115, 24, 250, 2, COLOR_ACCENT);
    mark(BOOKS, 134, 39);
    pspl_text_draw(162, 35, TR("Menu", "Меню"), 2, COLOR_TEXT);
    right_text(347, 41, "v1.4.1", 1, COLOR_MUTED);
    for (i = 0; i < 4; ++i) {
        int selected = i == state->menu_selected;
        float y = 71 + i * 33;
        focus(127, y, 226, 31, selected);
        pspl_text_draw(140, y + 7, items[i], 1, COLOR_TEXT);
        if (selected) right_text(343, y + 6, ">", 1, COLOR_ACCENT);
    }
    pspl_gfx_fill_rect(127, 209, 226, 1, COLOR_BORDER);
    mark(CROSS, 139, 223);
    pspl_text_draw(157, 220, TR("Select", "Выбрать"), 1, COLOR_TEXT);
    mark(CIRCLE, 262, 223);
    pspl_text_draw(280, 220, TR("Close", "Закрыть"), 1, COLOR_TEXT);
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
    right_text(466, 9, "PSP Library   v1.4.1", 1, COLOR_MUTED);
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

static void draw_tracker(int demo_mode)
{
    const tracker_status *t = &tracker_state;
    char value[16];
    const char *message = demo_mode == 2 ? TR("Test mode skips imports. Remove test100.flag to resume.",
        "Импорт отключён в тестовом режиме. Уберите test100.flag.") :
        t->failed ? TR("Import failed. Check free space and the database backup.",
                       "Ошибка импорта. Проверьте свободное место и резервную копию базы.") :
        t->skipped ? TR("Damaged files were kept in the inbox.", "Повреждённые файлы оставлены в очереди.") :
        t->pending ? TR("Open the library again to finish the import.", "Откройте библиотеку ещё раз для завершения импорта.") :
        t->backup ? TR("Loaded the backup copy of your library.", "Загружена резервная копия библиотеки.") :
        t->imported ? TR("New sessions saved.", "Новые сеансы сохранены.") :
        TR("Open the library after playing to import your sessions.", "После игры откройте библиотеку для импорта сеансов.");
    const char *found = TR("Found", "Найден"), *missing = TR("Missing", "Нет файла");
    const char *unchecked = TR("Not checked", "Без проверки");
    title_bar(TR("Tracker", "Трекер"));
    right_text(466, 9, TR("Last import", "Последний импорт"), 1, COLOR_MUTED);
    snprintf(value, sizeof(value), "%u", t->imported);
    draw_stat(12, 45, 148, TR("Added", "Добавлено"), value, 1);
    snprintf(value, sizeof(value), "%u", t->pending);
    draw_stat(166, 45, 148, TR("Pending", "В очереди"), value, 0);
    snprintf(value, sizeof(value), "%u", t->skipped);
    draw_stat(320, 45, 148, TR("Damaged", "Повреждено"), value, 0);
    pspl_text_draw_wrapped(15, 103, 449, message, 1, 2, COLOR_TEXT);
    pspl_gfx_fill_rect(12, 143, 456, 1, COLOR_BORDER);
    pspl_text_draw(15, 153, TR("Tracker file   GAME / POPS", "Файл трекера   GAME / POPS"), 1, COLOR_MUTED);
    right_text(463, 153, demo_mode == 2 ? unchecked : t->installed ? found : missing, 1, COLOR_TEXT);
    pspl_text_draw(15, 180, TR("XMB launcher file", "Файл запуска из XMB"), 1, COLOR_MUTED);
    right_text(463, 180, demo_mode == 2 ? unchecked : t->xmb ? found : missing, 1, COLOR_TEXT);
    pspl_text_draw(15, 217, TR("ROM tracking   FrogGBA and RetroArch", "Учёт ROM   FrogGBA и RetroArch"), 1, COLOR_ACCENT);
    footbar();
    prompt(12, CIRCLE, TR("Back", "Назад"));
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
    title_bar(TR("Statistics", "Статистика"));
    badge(468, 7, platform_label(pspl_platform_name(filter)));
    draw_stat(12, 42, 183, TR("Play time", "Время в игре"), total, 1);
    draw_stat(201, 42, 155, TR("Sessions", "Сеансы"), sessions, 0);
    draw_stat(362, 42, 106, TR("Games", "Игры"), games, 0);
    pspl_text_draw(14, 96, TR("Most played", "Больше всего времени"), 1, COLOR_MUTED);
    if (!summary.top[0])
        pspl_text_draw_centered(12, 147, 456, TR("No play time yet", "Пока нет данных"), 2, COLOR_TEXT);
    for (i = 0; i < PSPL_TOP_GAMES && summary.top[i]; ++i) {
        const pspl_game_t *game = summary.top[i];
        float y = 117 + 25 * i;
        float bar = 430.0f * game->total_seconds / summary.top[0]->total_seconds;
        char rank[2] = { (char)('1' + i), 0 };
        format_playtime(game->total_seconds, total);
        pspl_text_draw(14, y, rank, 1, COLOR_ACCENT);
        pspl_text_draw_clipped(35, y, 270, game->title, 1, COLOR_TEXT);
        pspl_text_draw_clipped(314, y, 55, platform_label(game->platform), 1, COLOR_MUTED);
        right_text(465, y, total, 1, COLOR_TEXT);
        pspl_gfx_fill_rect(35, y + 18, 430, 3, COLOR_ACCENT_SOFT);
        pspl_gfx_fill_rect(35, y + 18, bar < 1 ? 1 : bar, 3, COLOR_ACCENT);
    }
    footbar();
    prompt(12, CIRCLE, TR("Back", "Назад"));
    key_hint(363, "L/R", TR("Platform", "Платформа"));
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
            pspl_image_cache_begin_frame(&images);
            if (pspl_gfx_begin(&gfx) != 0) break;
            pspl_gfx_clear(COLOR_BG);
            if (state.overlay == UI_OVERLAY_SETTINGS) draw_settings(&state);
            else if (state.overlay == UI_OVERLAY_STATS) draw_statistics(library, state.stats_filter);
            else if (state.overlay == UI_OVERLAY_TRACKER) draw_tracker(demo_mode);
            else if (state.overlay == UI_OVERLAY_SAVE_ERROR) {
                pspl_text_draw_centered(10, 106, 460, TR("Could not save", "Не удалось сохранить"), 2, COLOR_TEXT);
                pspl_text_draw_centered(10, 146, 460, TR("Check Memory Stick    O Back", "Проверьте карту памяти    O Назад"), 1, COLOR_ACCENT);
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
                if (state.overlay == UI_OVERLAY_SETTINGS) {
                    language = state.saved_language;
                    pspl_theme_set(state.saved_theme.mode, state.saved_theme.accent);
                }
                state.overlay = UI_OVERLAY_NONE;
            }
            dirty = 1;
        } else if (state.overlay == UI_OVERLAY_STATS) {
            view_changed = pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER);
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
            view_save(VIEW_PATH, &state.navigation, state.stats_filter) != 0)
            state.overlay = UI_OVERLAY_SAVE_ERROR;
        sceKernelDelayThread(16000);
    }
    free(indices);
    pspl_image_cache_free(&images);
    pspl_text_shutdown();
    pspl_gfx_shutdown(&gfx);
    return 0;
}
