#ifndef PSPL_CAPTURE_H
#define PSPL_CAPTURE_H

#include "metadata.h"

typedef struct {
    int platform;
    int disc;
    char path[256]; /* PBP, or the PSP_GAME directory of a mounted disc. */
} tracker_source;

int capture_run(const tracker_source *source, volatile int *stop);

#endif
