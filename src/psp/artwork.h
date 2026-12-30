#ifndef PSPL_ARTWORK_H
#define PSPL_ARTWORK_H
#include "psplibrary/image.h"

/* Missing and pending covers share the landscape layout. Cache lookup only. */
int artwork_uses_wide_layout(pspl_image_cache_t *cache, const char *path);
#endif
