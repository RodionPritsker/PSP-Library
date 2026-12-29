#ifndef PSPL_ARTWORK_H
#define PSPL_ARTWORK_H
#include "psplibrary/image.h"

/* Size of the cached image only. Never starts a decode during a GU list. */
int artwork_is_wide(pspl_image_cache_t *cache, const char *path);
#endif
