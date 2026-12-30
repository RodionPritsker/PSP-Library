#ifndef PSPL_CAPTURE_H
#define PSPL_CAPTURE_H

#include "metadata.h"

typedef struct {
    int platform;
    int disc;
    char path[256]; /* PBP, or the PSP_GAME directory of a mounted disc. */
} tracker_source;

/* One recorder per module. Prepare before starting its worker, dispose after join. */
int capture_prepare(void);
int capture_run(const tracker_source *source);
void capture_stop(void);
void capture_dispose(void);

#endif
