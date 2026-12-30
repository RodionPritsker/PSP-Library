#include "preferences.h"

#include <stdio.h>
#include <string.h>

#define PSPL_THEME_CONFIG_LINE_SIZE 64
#define PSPL_THEME_CONFIG_PATH_SIZE 256

void pspl_theme_config_defaults(pspl_theme_config_t *config)
{
    if (config == NULL) return;
    config->mode = PSPL_THEME_DARK;
    config->accent = PSPL_THEME_AMBER;
}

static int parse_mode(const char *value, pspl_theme_mode_t *mode)
{
    if (value == NULL || mode == NULL) return -1;
    if (strcmp(value, "dark") == 0) {
        *mode = PSPL_THEME_DARK;
        return 0;
    }
    if (strcmp(value, "light") == 0) {
        *mode = PSPL_THEME_LIGHT;
        return 0;
    }
    return -1;
}

static int parse_accent(const char *value, pspl_theme_accent_t *accent)
{
    static const char *const names[PSPL_THEME_ACCENT_COUNT] = {
        "amber", "ocean", "mint", "forest", "violet", "rose", "crimson"
    };
    pspl_theme_accent_t candidate;
    if (value == NULL || accent == NULL) return -1;
    for (candidate = PSPL_THEME_AMBER; candidate < PSPL_THEME_ACCENT_COUNT; ++candidate) {
        if (strcmp(value, names[candidate]) == 0) {
            *accent = candidate;
            return 0;
        }
    }
    return -1;
}

static int read_line(FILE *file, char line[PSPL_THEME_CONFIG_LINE_SIZE])
{
    size_t length;
    if (fgets(line, PSPL_THEME_CONFIG_LINE_SIZE, file) == NULL) return 0;
    length = strlen(line);
    if (length > 0U && line[length - 1U] == '\n') {
        line[--length] = '\0';
        if (length > 0U && line[length - 1U] == '\r') line[--length] = '\0';
    } else if (!feof(file)) {
        return -1;
    }
    return 1;
}

int preferences_load(const char *path, pspl_theme_config_t *config, ui_language *language)
{
    FILE *file;
    char version[PSPL_THEME_CONFIG_LINE_SIZE];
    char theme[PSPL_THEME_CONFIG_LINE_SIZE];
    char accent[PSPL_THEME_CONFIG_LINE_SIZE];
    char extra[PSPL_THEME_CONFIG_LINE_SIZE];
    pspl_theme_config_t parsed;
    int result;
    ui_language choice = LANG_SYSTEM;

    if (language) *language = LANG_SYSTEM;

    if (config == NULL) return -1;
    pspl_theme_config_defaults(config);
    if (path == NULL) return -1;
    file = fopen(path, "rb");
    if (file == NULL) return -1;
    pspl_theme_config_defaults(&parsed);
    if (read_line(file, version) != 1 || strcmp(version, "version=1") != 0 ||
        read_line(file, theme) != 1 || strncmp(theme, "theme=", 6) != 0 ||
        parse_mode(theme + 6, &parsed.mode) != 0 ||
        read_line(file, accent) != 1 || strncmp(accent, "accent=", 7) != 0 ||
        parse_accent(accent + 7, &parsed.accent) != 0) {
        fclose(file);
        return -2;
    }
    result = read_line(file, extra);
    if (result == 1) {
        if (!strcmp(extra, "language=ru")) choice = LANG_RU;
        else if (!strcmp(extra, "language=en")) choice = LANG_EN;
        else result = -1;
        if (result == 1) result = read_line(file, extra);
    }
    if (ferror(file)) result = -1;
    fclose(file);
    if (result != 0) return -2;
    *config = parsed;
    if (language) *language = choice;
    return 0;
}

int pspl_theme_config_load(const char *path, pspl_theme_config_t *config)
{
    return preferences_load(path, config, NULL);
}

static int path_pair(const char *path, char temporary[PSPL_THEME_CONFIG_PATH_SIZE],
                     char backup[PSPL_THEME_CONFIG_PATH_SIZE])
{
    int length;
    if (path == NULL) return -1;
    length = snprintf(temporary, PSPL_THEME_CONFIG_PATH_SIZE, "%s.tmp", path);
    if (length < 0 || (size_t)length >= PSPL_THEME_CONFIG_PATH_SIZE) return -1;
    length = snprintf(backup, PSPL_THEME_CONFIG_PATH_SIZE, "%s.bak", path);
    if (length < 0 || (size_t)length >= PSPL_THEME_CONFIG_PATH_SIZE) return -1;
    return 0;
}

static int file_exists(const char *path)
{
    FILE *file;
    if (path == NULL) return 0;
    file = fopen(path, "rb");
    if (file == NULL) return 0;
    fclose(file);
    return 1;
}

static int save_text(const char *path, const char *text, int length, size_t capacity)
{
    char temporary[PSPL_THEME_CONFIG_PATH_SIZE];
    char backup[PSPL_THEME_CONFIG_PATH_SIZE];
    FILE *file;
    int had_existing;
    if (path_pair(path, temporary, backup) != 0 || length < 0 || (size_t)length >= capacity) return -1;
    file = fopen(temporary, "wb");
    if (file == NULL) return -3;
    length = fputs(text, file);
    {
        int flush_result = fflush(file);
        int close_result = fclose(file);
        if (length < 0 || flush_result != 0 || close_result != 0) {
            remove(temporary);
            return -4;
        }
    }
    had_existing = file_exists(path);
    if (had_existing) {
        if (file_exists(backup) && remove(backup) != 0) {
            remove(temporary);
            return -5;
        }
        if (rename(path, backup) != 0) {
            remove(temporary);
            return -5;
        }
    }
    if (rename(temporary, path) != 0) {
        if (had_existing) (void)rename(backup, path);
        remove(temporary);
        return -6;
    }
    if (had_existing) remove(backup);
    return 0;
}

int preferences_save(const char *path, const pspl_theme_config_t *config, ui_language language)
{
    char text[128];
    const char *mode;
    const char *accent;
    int length;

    if (config == NULL) return -1;
    if (config->mode != PSPL_THEME_DARK && config->mode != PSPL_THEME_LIGHT) return -2;
    if (config->accent < PSPL_THEME_AMBER || config->accent >= PSPL_THEME_ACCENT_COUNT)
        return -2;
    if (language != LANG_SYSTEM && language != LANG_RU && language != LANG_EN) return -2;
    mode = config->mode == PSPL_THEME_LIGHT ? "light" : "dark";
    /* The config uses lowercase values even though display names are uppercase. */
    {
        static const char *const names[PSPL_THEME_ACCENT_COUNT] = {
            "amber", "ocean", "mint", "forest", "violet", "rose", "crimson"
        };
        accent = names[config->accent];
    }
    length = snprintf(text, sizeof(text), "version=1\ntheme=%s\naccent=%s\n%s", mode, accent,
                     language == LANG_RU ? "language=ru\n" :
                     language == LANG_EN ? "language=en\n" : "");
    return save_text(path, text, length, sizeof(text));
}

int pspl_theme_config_save(const char *path, const pspl_theme_config_t *config)
{
    pspl_theme_config_t prior;
    ui_language language;
    (void)preferences_load(path, &prior, &language);
    return preferences_save(path, config, language);
}

static const char *const orders[] = {"title", "time", "recent"};

static int parse_platform(const char *name, pspl_platform_t *out)
{
    for (int i = PSPL_PLATFORM_ALL; i <= PSPL_PLATFORM_OTHER; ++i) {
        if (!strcmp(name, pspl_platform_name((pspl_platform_t)i))) {
            *out = (pspl_platform_t)i;
            return 1;
        }
    }
    return 0;
}

int view_load(const char *path, pspl_navigation_t *nav, pspl_platform_t *stats)
{
    char line[PSPL_THEME_CONFIG_LINE_SIZE];
    pspl_platform_t filter, stat;
    int sort, grid, result = -1;
    FILE *file = fopen(path, "rb");
    if (!file) return -1;
    if (read_line(file, line) != 1 || strcmp(line, "version=1") ||
        read_line(file, line) != 1 || strncmp(line, "sort=", 5)) goto done;
    for (sort = 0; sort <= PSPL_SORT_LAST_PLAYED; ++sort)
        if (!strcmp(line + 5, orders[sort])) break;
    if (sort > PSPL_SORT_LAST_PLAYED || read_line(file, line) != 1) goto done;
    grid = !strcmp(line, "view=grid");
    if (!grid && strcmp(line, "view=list")) goto done;
    if (read_line(file, line) != 1 || strncmp(line, "filter=", 7) ||
        !parse_platform(line + 7, &filter) ||
        read_line(file, line) != 1 || strncmp(line, "stats=", 6) ||
        !parse_platform(line + 6, &stat) ||
        read_line(file, line) != 0 || ferror(file)) goto done;
    nav->sort = (pspl_sort_t)sort;
    nav->grid = grid;
    nav->filter = filter;
    *stats = stat;
    result = 0;
done:
    fclose(file);
    return result;
}

int view_save(const char *path, const pspl_navigation_t *nav, pspl_platform_t stats)
{
    char text[128];
    int n;
    if ((unsigned)nav->sort > PSPL_SORT_LAST_PLAYED ||
        (unsigned)nav->filter > PSPL_PLATFORM_OTHER || (unsigned)stats > PSPL_PLATFORM_OTHER)
        return -1;
    n = snprintf(text, sizeof(text), "version=1\nsort=%s\nview=%s\nfilter=%s\nstats=%s\n",
                 orders[nav->sort], nav->grid ? "grid" : "list",
                 pspl_platform_name(nav->filter), pspl_platform_name(stats));
    return save_text(path, text, n, sizeof(text));
}
