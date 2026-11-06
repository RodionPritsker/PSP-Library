#ifndef PSPLIBRARY_THEME_CONFIG_H
#define PSPLIBRARY_THEME_CONFIG_H

#include "theme.h"

#define PSPL_THEME_CONFIG_PATH "ms0:/PSP/SAVEDATA/PSPLIBRARY/config.ini"

typedef struct {
    pspl_theme_mode_t mode;
    pspl_theme_accent_t accent;
} pspl_theme_config_t;

void pspl_theme_config_defaults(pspl_theme_config_t *config);
int pspl_theme_config_load(const char *path, pspl_theme_config_t *config);
int pspl_theme_config_save(const char *path, const pspl_theme_config_t *config);

#endif
