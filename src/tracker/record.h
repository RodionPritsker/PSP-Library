#ifndef PSPL_RECORD_H
#define PSPL_RECORD_H

#include "psplibrary/core.h"

#define DATA_DIR "ms0:/PSP/SAVEDATA/PSPLIBRARY/"
#define QUEUE_DIR DATA_DIR "inbox"
#define ICON_DIR DATA_DIR "icons"
#define RECORD_MAGIC 0x31524c50U
#define RECORD_INTERVAL 60U

/* Private little-endian interchange, two independent sectors per launch.
 * This is not a PSPLIB database or a persisted pointer to a game. */
typedef struct {
    uint32_t magic;
    uint32_t start;
    uint32_t seconds;
    uint32_t platform;
    char disc_id[12];
    char title[PSPL_TITLE_LEN];
    char version[PSPL_VERSION_LEN];
    char pbp_path[256];
    unsigned char reserved[128];
    uint32_t checksum;
} tracker_record;
typedef char record_is_one_sector[sizeof(tracker_record) == 512 ? 1 : -1];

uint32_t record_checksum(const tracker_record *record);
int record_valid(const tracker_record *record);
void record_icon_path(const tracker_record *record, char path[PSPL_COVER_PATH_LEN]);
int normalize_disc_id(const char *text, char id[12]);
void record_sample(tracker_record *record, uint32_t *last, uint32_t now);

#endif
