#ifndef PSPL_PREFERENCES_H
#define PSPL_PREFERENCES_H
#include "psplibrary/theme_config.h"
#include "psplibrary/navigation.h"

typedef enum { LANG_SYSTEM, LANG_EN, LANG_RU } ui_language;

/* The original three-line config has no explicit language. */
int preferences_load(const char *path, pspl_theme_config_t *theme, ui_language *language);
int preferences_save(const char *path, const pspl_theme_config_t *theme, ui_language language);

int view_load(const char *path, pspl_navigation_t *nav, pspl_platform_t *stats);
int view_save(const char *path, const pspl_navigation_t *nav, pspl_platform_t stats);
#endif
