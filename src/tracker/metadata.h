#ifndef PSPL_METADATA_H
#define PSPL_METADATA_H
#include "record.h"

#define SFO_LIMIT 8192U
#define ICON_LIMIT (512U * 1024U)

int read_sfo(const unsigned char *data, size_t size, tracker_record *record);
int pbp_sections(const unsigned char header[40], uint32_t length,
                 uint32_t *sfo, uint32_t *icon, uint32_t *end);
int launch_platform(int key, int api, const char *path);

#endif
