#include "metadata.h"
#include <string.h>

/* PSP SDK boot categories. Do not treat an unrelated mounted UMD as the
 * source of a homebrew launch, including PSP Library itself. */
int launch_platform(int key, int api, const char *path)
{
    if (key == 0x300) return PSPL_PLATFORM_PS1;
    if (key != 0x200) return 0;
    if (api == 0x144 || api == 0x155) return PSPL_PLATFORM_PS1;
    if ((api >= 0x110 && api <= 0x116) || api == 0x118 || api == 0x120 ||
        (api >= 0x123 && api <= 0x126) || api == 0x160) return PSPL_PLATFORM_PSP;
    if (api == 0x141 && path && (!strncmp(path, "ms0:/", 5) || !strncmp(path, "disc0:/", 7)))
        return PSPL_PLATFORM_PSP; /* SFO must also identify a retail game. */
    return 0;
}

static uint32_t le16(const unsigned char *p)
{
    return p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t le32(const unsigned char *p)
{
    return le16(p) | (le16(p + 2) << 16);
}

int pbp_sections(const unsigned char h[40], uint32_t size,
                 uint32_t *sfo, uint32_t *icon, uint32_t *end)
{
    if (memcmp(h, "\0PBP", 4)) return 0;
    *sfo = le32(h + 8);
    *icon = le32(h + 12);
    *end = le32(h + 16);
    return *sfo >= 40 && *sfo < *icon && *icon <= *end && *end <= size &&
           *icon - *sfo <= SFO_LIMIT;
}

static int extract(const unsigned char *bytes, size_t n, char *out, size_t cap)
{
    size_t i = 0, used = 0;
    while (i < n && bytes[i]) {
        unsigned char c = bytes[i];
        unsigned count = c < 128 ? 1 : c >= 194 && c <= 223 ? 2 :
                         c >= 224 && c <= 239 ? 3 : c >= 240 && c <= 244 ? 4 : 0;
        unsigned j;
        if (!count || count > n - i) return 0;
        for (j = 1; j < count; ++j)
            if ((bytes[i + j] & 0xC0) != 0x80) return 0;
        if (used + count >= cap) break;
        if (c < 32) out[used] = ' ';
        else memcpy(out + used, bytes + i, count);
        i += count;
        used += count;
    }
    out[used] = 0;
    return 1;
}

int read_sfo(const unsigned char *data, size_t size, tracker_record *r)
{
    uint32_t keys, values, n, i;
    char disc[32] = {0}, category[8] = {0};
    r->disc_id[0] = r->title[0] = r->version[0] = 0;
    if (size < 20 || size > SFO_LIMIT || memcmp(data, "\0PSF", 4)) return 0;
    keys = le32(data + 8);
    values = le32(data + 12);
    n = le32(data + 16);
    if (keys < 20 || values < keys || values > size || n > (keys - 20) / 16) return 0;
    for (i = 0; i < n; ++i) {
        const unsigned char *entry = data + 20 + i * 16;
        uint32_t k = keys + le16(entry), len = le32(entry + 4), offset = le32(entry + 12);
        const char *name;
        const unsigned char *value;
        uint32_t j;
        if (k >= values || offset > size - values || len > size - values - offset) return 0;
        for (j = k; j < values && data[j]; ++j) {}
        if (j == values) return 0;
        if (entry[3] != 2) continue;
        name = (const char *)(data + k);
        value = data + values + offset;
        if (!strcmp(name, "DISC_ID")) {
            if (!extract(value, len, disc, sizeof(disc))) return 0;
        } else if (!strcmp(name, "TITLE")) {
            if (!extract(value, len, r->title, sizeof(r->title))) return 0;
        } else if (!strcmp(name, "DISC_VERSION")) {
            if (!extract(value, len, r->version, sizeof(r->version))) return 0;
        } else if (!strcmp(name, "CATEGORY")) {
            if (!extract(value, len, category, sizeof(category))) return 0;
        }
    }
    if (!normalize_disc_id(disc, r->disc_id)) return 0;
    if (!strcmp(r->title, "PSP Library")) return 0;
    if (r->platform == PSPL_PLATFORM_PSP && !strcmp(category, "MG")) return 0;
    if (!r->title[0]) memcpy(r->title, r->disc_id, 11);
    return 1;
}
