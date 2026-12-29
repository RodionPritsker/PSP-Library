#include "rom.h"
#include "../core/crc.h"
#include <stdio.h>
#include <string.h>

static int prefix(const char *p, const char *lower)
{
    while (*lower) {
        char c = *p++;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != *lower++) return 0;
    }
    return 1;
}

int rom_source_path(const char *boot, char out[256])
{
    const char *file = NULL, *p;
    int frog = 0;
    out[0] = 0;
    if (!prefix(boot, "ms0:/psp/game/")) return ROM_NONE;
    for (p = boot; *p; ++p) {
        if (prefix(p, "/retroarch/") || prefix(p, "_libretro.pbp")) {
            strcpy(out, "ms0:/PSP/RETROARCH/content_history.lpl");
            return ROM_RETRO;
        }
        if (prefix(p, "/froggba") || prefix(p, "/gameboy advance/")) frog = 1;
        if (*p == '/') file = p + 1;
    }
    if (!file || !prefix(file, "eboot.pbp") || file[9] ||
        (size_t)(file - boot) > 256 - sizeof("lastPlayed")) return ROM_NONE;
    memcpy(out, boot, (size_t)(file - boot));
    strcpy(out + (file - boot), "lastPlayed");
    /* Other folders are checked for FrogGBA.CFG by the caller. */
    return frog ? ROM_LAST : ROM_NONE;
}

static int platform_for(const char *path)
{
    static const struct { const char *ext; int platform; } types[] = {
        {".gb", PSPL_PLATFORM_GB}, {".gbc", PSPL_PLATFORM_GBC},
        {".gba", PSPL_PLATFORM_GBA}, {".nes", PSPL_PLATFORM_NES},
        {".sfc", PSPL_PLATFORM_SNES}, {".smc", PSPL_PLATFORM_SNES}
    };
    const char *p, *ext = NULL;
    unsigned i;
    if (!prefix(path, "ms0:/") || strstr(path, "/../") || strstr(path, "/./")) return 0;
    for (p = path + 5; *p; ++p) {
        if ((unsigned char)*p < 32 || *p == ':' || *p == '\\' || *p == '#' || *p == '|') return 0;
        if (*p == '/') ext = NULL;
        if (*p == '.') ext = p;
    }
    if (!ext || ext[-1] == '/') return 0;
    for (i = 0; i < sizeof(types)/sizeof(*types); ++i) {
        if (prefix(ext, types[i].ext) && strlen(ext) == strlen(types[i].ext))
            return types[i].platform;
    }
    return 0;
}

static const char *spaces(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    return p;
}

/* Read only the first entry. Never fall through to an older supported game. */
int rom_path(const char *data, int mode, tracker_record *r)
{
    const char *p = spaces(data), *name, *end;
    size_t n = 0;
    int json = 0;
    if (!strncmp(p, "\xef\xbb\xbf", 3)) p = spaces(p + 3);
    if (mode == ROM_FROG_LOG) {
        const char *event = NULL;
        const char *load = "load_gamepak: Starting to load game: ";
        const char *save = "load_gamepak: Saving last played game with full path: ";
        while (*p) {
            if (!strncmp(p, load, strlen(load))) event = p + strlen(load);
            if (!strncmp(p, save, strlen(save))) event = p + strlen(save);
            while (*p && *p != '\n') ++p;
            if (*p) ++p;
        }
        if (!event) return 0;
        p = event;
    }
    if (mode == ROM_RETRO && *p == '{') {
        const char *k = strstr(p, "\"items\"");
        if (!k || *(p = spaces(k + 7)) != ':' || *(p = spaces(p + 1)) != '[' ||
            *(p = spaces(p + 1)) != '{') return 0;
        k = strstr(p, "\"path\"");
        end = strstr(p, "}");
        if (!k || (end && k > end) || *(p = spaces(k + 6)) != ':' ||
            *(p = spaces(p + 1)) != '"') return 0;
        ++p;
        json = 1;
    }
    while (*p && *p != '\n' && *p != '\r' && (!json || *p != '"')) {
        if (n + 1 >= sizeof(r->pbp_path)) return 0;
        if (json && *p == '\\' && p[1] == '/') ++p;
        r->pbp_path[n++] = *p++;
    }
    if (json && *p != '"') return 0;
    r->pbp_path[n] = 0;
    r->platform = platform_for(r->pbp_path);
    if (!r->platform) return 0;
    memcpy(r->pbp_path, "ms0:", 4);
    name = r->pbp_path + 5;
    end = name;
    for (p = name; *p; ++p) {
        if (*p == '/') name = p + 1;
        if (*p == '.') end = p;
    }
    n = (size_t)(end - name);
    if (n >= sizeof(r->title)) {
        n = sizeof(r->title) - 1;
        while (n && ((unsigned char)name[n] & 0xC0) == 0x80) --n;
    }
    if (!n) return 0;
    memcpy(r->title, name, n);
    r->title[n] = 0;
    return 1;
}

void rom_identity(tracker_record *r, const unsigned char *sample, size_t count, uint32_t size)
{
    uint32_t crc = crc32_update(UINT32_MAX, (const unsigned char *)&size, sizeof(size));
    crc = ~crc32_update(crc, sample, count);
    snprintf(r->disc_id, sizeof(r->disc_id), "R%08X", (unsigned)crc);
}

int rom_valid(const tracker_record *r)
{
    int i;
    if (r->disc_id[0] != 'R' || r->disc_id[9] || !r->pbp_path[0] ||
        !r->platform || (uint32_t)platform_for(r->pbp_path) != r->platform) return 0;
    for (i = 1; i < 9; ++i) {
        char c = r->disc_id[i];
        if (!(c >= '0' && c <= '9') && !(c >= 'A' && c <= 'F')) return 0;
    }
    return 1;
}
