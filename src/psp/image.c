#include "psplibrary/image.h"

#include <png.h>
#include <malloc.h>
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "psplibrary/gfx.h"
#include "psplibrary/theme.h"
#include "artwork.h"

#define PSPL_IMAGE_MAX_WIDTH 128
#define PSPL_IMAGE_MAX_HEIGHT 176
#define PSPL_IMAGE_PATH_LEN 256

struct pspl_image_entry {
    char path[PSPL_IMAGE_PATH_LEN];
    unsigned char *pixels;
    int texture_width;
    int texture_height;
    int image_width;
    int image_height;
    unsigned int last_used;
    int failed;
};

static int next_power_of_two(int value)
{
    int result = 1;
    while (result < value && result < 4096) result <<= 1;
    return result;
}

static void placeholder(const char *label, float x, float y, float width, float height,
                        int compact)
{
    const pspl_theme_t *t = pspl_theme_current();
    float cx = x + (int)(width / 2), cy = y + (int)(height / 2);
    int i;
    pspl_gfx_fill_rect(x, y, width, height, t->surface_secondary);
    if (compact || width < 46 || height < 46) {
        if (width < 18 || height < 18) return;
        pspl_gfx_fill_rect(cx - 7, cy - 8, 14, 16, t->secondary_text);
        pspl_gfx_fill_rect(cx - 5, cy - 6, 10, 7, t->surface);
        pspl_gfx_fill_rect(cx - 4, cy + 5, 8, 3, t->surface);
        return;
    }
    /* Draw the device once, leaving the platform name to the UI. */
    if (label && (!strcmp(label, "GB") || !strcmp(label, "GBC"))) {
        pspl_gfx_fill_rect(cx - 16, cy - 23, 32, 42, t->secondary_text);
        pspl_gfx_fill_rect(cx - 16, cy + 19, 28, 4, t->secondary_text);
        pspl_gfx_fill_rect(cx - 12, cy - 19, 24, 21, t->surface);
        pspl_gfx_fill_rect(cx - 8, cy - 16, 16, 14, t->accent);
        pspl_gfx_fill_rect(cx - 13, cy + 9, 10, 4, t->background);
        pspl_gfx_fill_rect(cx - 10, cy + 6, 4, 10, t->background);
        pspl_gfx_fill_rect(cx + 3, cy + 11, 4, 4, t->surface);
        pspl_gfx_fill_rect(cx + 9, cy + 7, 4, 4, t->surface);
    } else if (label && (!strcmp(label, "PSP") || !strcmp(label, "GBA"))) {
        pspl_gfx_fill_rect(cx - 20, cy - 12, 40, 24, t->secondary_text);
        pspl_gfx_fill_rect(cx - 22, cy - 8, 44, 16, t->secondary_text);
        pspl_gfx_fill_rect(cx - 11, cy - 9, 22, 18, t->surface);
        pspl_gfx_fill_rect(cx - 8, cy - 6, 16, 12, t->accent);
        pspl_gfx_fill_rect(cx - 20, cy - 1, 7, 2, t->background);
        pspl_gfx_fill_rect(cx - 18, cy - 3, 3, 6, t->background);
        pspl_gfx_fill_rect(cx + 13, cy, 3, 3, t->background);
        pspl_gfx_fill_rect(cx + 17, cy - 3, 3, 3, t->background);
    } else if (label && !strcmp(label, "PS1")) {
        static const int half[] = {7, 13, 16, 18, 19, 20, 20, 19, 18, 16, 13, 7};
        for (i = 0; i < 12; ++i)
            pspl_gfx_fill_rect(cx - half[i], cy - 18 + i * 3, 2 * half[i], 3, t->secondary_text);
        pspl_gfx_fill_rect(cx - 5, cy - 7, 10, 14, t->accent);
        pspl_gfx_fill_rect(cx - 7, cy - 5, 14, 10, t->accent);
        pspl_gfx_fill_rect(cx - 3, cy - 3, 6, 6, t->surface);
    } else {
        pspl_gfx_fill_rect(cx - 18, cy - 22, 32, 44, t->secondary_text);
        pspl_gfx_fill_rect(cx + 14, cy - 18, 4, 40, t->secondary_text);
        pspl_gfx_fill_rect(cx - 14, cy - 16, 28, 23, t->surface);
        pspl_gfx_fill_rect(cx - 14, cy - 16, 28, 3, t->accent);
        pspl_gfx_fill_rect(cx - 5, cy - 8, 10, 3, t->accent);
        pspl_gfx_fill_rect(cx - 2, cy - 11, 4, 9, t->accent);
        pspl_gfx_fill_rect(cx - 13, cy + 14, 26, 8, t->surface);
        for (i = 0; i < 6; ++i)
            pspl_gfx_fill_rect(cx - 11 + i * 4, cy + 16, 2, 6, t->accent);
    }
}

static void resolve_path(const char *path, char output[PSPL_IMAGE_PATH_LEN])
{
    snprintf(output, PSPL_IMAGE_PATH_LEN, "%s", path ? path : "");
}

static int load_png(const char *path, pspl_image_entry_t *entry)
{
    /* libpng may longjmp after either allocation. Keep cleanup pointers valid. */
    FILE *volatile file = NULL;
    png_structp png = NULL;
    png_infop info = NULL;
    unsigned char *volatile row = NULL;
    unsigned char *volatile pixels = NULL;
    png_uint_32 source_width;
    png_uint_32 source_height;
    int color_type;
    int bit_depth;
    int rowbytes;
    int width;
    int height;
    int target_width;
    int target_height;
    int texture_width;
    int texture_height;
    int passes;

    file = fopen(path, "rb");
    if (file == NULL) return -1;
    png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    info = png == NULL ? NULL : png_create_info_struct(png);
    if (png == NULL || info == NULL) goto fail;
    if (setjmp(png_jmpbuf(png)) != 0) goto fail;
    png_init_io(png, file);
    png_read_info(png, info);
    png_get_IHDR(png, info, &source_width, &source_height, &bit_depth,
                 &color_type, NULL, NULL, NULL);
    if (source_width == 0 || source_height == 0 || source_width > 2048 || source_height > 2048)
        goto fail;
    if (bit_depth == 16) png_set_strip_16(png);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    else if (!(color_type & PNG_COLOR_MASK_ALPHA)) png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    passes = png_set_interlace_handling(png);
    png_read_update_info(png, info);
    rowbytes = (int)png_get_rowbytes(png, info);
    if (rowbytes != (int)source_width * 4) goto fail;
    width = (int)source_width;
    height = (int)source_height;
    target_width = width;
    target_height = height;
    if (target_width > PSPL_IMAGE_MAX_WIDTH || target_height > PSPL_IMAGE_MAX_HEIGHT) {
        float scale_x = (float)PSPL_IMAGE_MAX_WIDTH / (float)target_width;
        float scale_y = (float)PSPL_IMAGE_MAX_HEIGHT / (float)target_height;
        float scale = scale_x < scale_y ? scale_x : scale_y;
        target_width = (int)((float)target_width * scale);
        target_height = (int)((float)target_height * scale);
        if (target_width < 1) target_width = 1;
        if (target_height < 1) target_height = 1;
    }
    texture_width = next_power_of_two(target_width);
    texture_height = next_power_of_two(target_height);
    {
        size_t pixel_bytes = (size_t)texture_width * (size_t)texture_height * 4U;
        pixels = (unsigned char *)memalign(16, pixel_bytes);
        if (pixels != NULL) memset(pixels, 0, pixel_bytes);
    }
    row = (unsigned char *)calloc(1, (size_t)rowbytes);
    if (pixels == NULL || row == NULL) goto fail;
    /* Adam7 fills only part of each expanded row per pass. Copy just those
       samples into the final texture so we can reuse one scanline. */
    for (int pass = 0; pass < passes; ++pass) {
        for (int y = 0; y < height; ++y) {
            int target_y = y * target_height / height;
            png_read_row(png, row, NULL);
            if (passes > 1 && !PNG_ROW_IN_INTERLACE_PASS(y, pass)) continue;
            if (y > 0 && (y - 1) * target_height / height == target_y) continue;
            for (int x = 0; x < target_width; ++x) {
                int source_x = x * width / target_width;
                if (passes > 1 && !PNG_COL_IN_INTERLACE_PASS(source_x, pass)) continue;
                unsigned char *destination = pixels + ((size_t)target_y * texture_width + x) * 4U;
                memcpy(destination, row + source_x * 4, 4);
            }
        }
    }
    png_read_end(png, NULL);
    fclose(file);
    png_destroy_read_struct(&png, &info, NULL);
    free(row);
    /* Publish the decoded texture before the next GU_DIRECT list can use it. */
    sceKernelDcacheWritebackRange(pixels, (unsigned)texture_width * texture_height * 4U);
    entry->pixels = pixels;
    entry->texture_width = texture_width;
    entry->texture_height = texture_height;
    entry->image_width = target_width;
    entry->image_height = target_height;
    entry->failed = 0;
    return 0;

fail:
    if (file != NULL) fclose(file);
    if (png != NULL) png_destroy_read_struct(&png, &info, NULL);
    free(row);
    free(pixels);
    return -1;
}

int pspl_image_cache_init(pspl_image_cache_t *cache, size_t capacity)
{
    if (cache == NULL || capacity == 0) return -1;
    memset(cache, 0, sizeof(*cache));
    cache->entries = (pspl_image_entry_t *)calloc(capacity, sizeof(*cache->entries));
    if (cache->entries == NULL) return -1;
    cache->capacity = capacity;
    return 0;
}

void pspl_image_cache_free(pspl_image_cache_t *cache)
{
    size_t i;
    if (cache == NULL) return;
    for (i = 0; i < cache->capacity; ++i) free(cache->entries[i].pixels);
    free(cache->entries);
    memset(cache, 0, sizeof(*cache));
}

void pspl_image_cache_begin_frame(pspl_image_cache_t *cache)
{
    if (cache != NULL) ++cache->frame;
}

static pspl_image_entry_t *cache_entry(pspl_image_cache_t *cache, const char *path)
{
    size_t i;
    size_t free_index = cache->capacity;
    size_t oldest_index = cache->capacity;
    unsigned int oldest = (unsigned int)-1;
    char resolved[PSPL_IMAGE_PATH_LEN];
    resolve_path(path, resolved);
    if (resolved[0] == '\0') return NULL;
    for (i = 0; i < cache->capacity; ++i) {
        if (cache->entries[i].path[0] != '\0' && strcmp(cache->entries[i].path, resolved) == 0) {
            cache->entries[i].last_used = cache->frame;
            return &cache->entries[i];
        }
        if (cache->entries[i].path[0] == '\0' && free_index == cache->capacity) free_index = i;
        /* A texture used by this frame is still referenced by the GU list. */
        if (cache->entries[i].path[0] != '\0' &&
            cache->entries[i].last_used != cache->frame &&
            cache->entries[i].last_used < oldest) {
            oldest = cache->entries[i].last_used;
            oldest_index = i;
        }
    }
    if (free_index != cache->capacity) {
        i = free_index;
    } else if (oldest_index != cache->capacity) {
        i = oldest_index;
    } else {
        /* The caller can draw a placeholder without invalidating the frame. */
        return NULL;
    }
    if (cache->entries[i].path[0] == '\0') ++cache->count;
    free(cache->entries[i].pixels);
    memset(&cache->entries[i], 0, sizeof(cache->entries[i]));
    snprintf(cache->entries[i].path, sizeof(cache->entries[i].path), "%s", resolved);
    cache->entries[i].last_used = cache->frame;
    if (load_png(resolved, &cache->entries[i]) != 0) cache->entries[i].failed = 1;
    return &cache->entries[i];
}

static pspl_image_entry_t *cache_find(pspl_image_cache_t *cache, const char *path)
{
    size_t i;
    char resolved[PSPL_IMAGE_PATH_LEN];
    if (cache == NULL || path == NULL || path[0] == '\0') return NULL;
    resolve_path(path, resolved);
    if (resolved[0] == '\0') return NULL;
    for (i = 0; i < cache->capacity; ++i) {
        if (cache->entries[i].path[0] != '\0' &&
            strcmp(cache->entries[i].path, resolved) == 0) {
            cache->entries[i].last_used = cache->frame;
            return &cache->entries[i];
        }
    }
    return NULL;
}

int pspl_image_cache_load_path(pspl_image_cache_t *cache, const char *path)
{
    if (cache == NULL || path == NULL || path[0] == '\0') return 0;
    if (cache_find(cache, path) != NULL) return 0;
    return cache_entry(cache, path) != NULL ? 1 : 0;
}

int artwork_uses_wide_layout(pspl_image_cache_t *cache, const char *path)
{
    pspl_image_entry_t *entry = cache_find(cache, path);
    /* Square cartridge boxes keep the same title position as a missing icon. */
    return !entry || entry->failed || !entry->pixels || entry->image_width >= entry->image_height;
}

static void image_draw_path_mode(pspl_image_cache_t *cache, const char *path,
                                 float x, float y, float width, float height,
                                 const char *fallback_label, int compact)
{
    pspl_image_entry_t *entry;
    if (cache == NULL || path == NULL || path[0] == '\0') {
        placeholder(fallback_label, x, y, width, height, compact);
        return;
    }
    /* PNG decoding stays outside the GU command list. */
    entry = cache_find(cache, path);
    if (entry == NULL || entry->failed || entry->pixels == NULL) {
        placeholder(fallback_label, x, y, width, height, compact);
        return;
    }
    {
        float sx = width / entry->image_width;
        float sy = height / entry->image_height;
        float scale = sx < sy ? sx : sy;
        pspl_gfx_fill_rect(x, y, width, height, pspl_theme_current()->surface_secondary);
        x += (width - scale * entry->image_width) * 0.5f;
        y += (height - scale * entry->image_height) * 0.5f;
        width = scale * entry->image_width;
        height = scale * entry->image_height;
    }
    pspl_gfx_draw_texture(entry->pixels, entry->texture_width, entry->texture_height,
                          entry->image_width, entry->image_height,
                          x, y, width, height, 0xFFFFFFFFU);
}

void pspl_image_draw_path(pspl_image_cache_t *cache, const char *path,
                          float x, float y, float width, float height,
                          const char *fallback_label)
{
    image_draw_path_mode(cache, path, x, y, width, height, fallback_label, 0);
}

void pspl_image_draw(pspl_image_cache_t *cache, const pspl_game_t *game,
                     float x, float y, float width, float height)
{
    if (game == NULL) {
        placeholder("GAME", x, y, width, height, 0);
    } else {
        image_draw_path_mode(cache, game->cover_path, x, y, width, height, game->platform, 0);
    }
}

void pspl_image_draw_compact(pspl_image_cache_t *cache, const pspl_game_t *game,
                             float x, float y, float width, float height)
{
    if (game == NULL) {
        placeholder(NULL, x, y, width, height, 1);
    } else {
        image_draw_path_mode(cache, game->cover_path, x, y, width, height, NULL, 1);
    }
}
