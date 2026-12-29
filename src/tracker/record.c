#include "record.h"
#include "../core/crc.h"
#include <stdio.h>
#include <string.h>

uint32_t record_checksum(const tracker_record *record)
{
    return ~crc32_update(UINT32_MAX, (const unsigned char *)record, offsetof(tracker_record, checksum));
}

/* The SFO often omits the dash used by UMD_DATA.BIN. */
int normalize_disc_id(const char *text, char id[12])
{
    unsigned i;
    for (i = 0; i < 4; ++i) {
        char c = *text++;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c < 'A' || c > 'Z') return 0;
        id[i] = c;
    }
    if (*text == '-' || *text == '_') ++text;
    id[4] = '-';
    for (i = 5; i < 10; ++i) {
        if (*text < '0' || *text > '9') return 0;
        id[i] = *text++;
    }
    id[10] = 0;
    return !*text && strcmp(id + 5, "00000") != 0;
}

int record_valid(const tracker_record *r)
{
    char id[12];
    return r->magic == RECORD_MAGIC && r->start && r->seconds &&
           r->seconds <= UINT32_MAX - r->start &&
           (r->platform == PSPL_PLATFORM_PSP || r->platform == PSPL_PLATFORM_PS1) &&
           r->title[0] && !r->title[sizeof(r->title)-1] && !r->version[sizeof(r->version)-1] &&
           !r->disc_id[10] && normalize_disc_id(r->disc_id, id) && !strcmp(r->disc_id, id) &&
           r->checksum == record_checksum(r);
}

void record_icon_path(const tracker_record *r, char path[PSPL_COVER_PATH_LEN])
{
    snprintf(path, PSPL_COVER_PATH_LEN, ICON_DIR "/%s-%s.png",
             r->platform == PSPL_PLATFORM_PS1 ? "PS1" : "PSP", r->disc_id);
}

/* Wake every second. Never charge time spent suspended, or a wall-clock jump.
 * PSPLIB 2 stores elapsed play as end minus start, so the end excludes gaps. */
void record_sample(tracker_record *r, uint32_t *last, uint32_t now)
{
    uint32_t delta;
    if (!now) return;
    delta = now - *last;
    if (*last && delta <= 3 && delta <= UINT32_MAX - r->start - r->seconds)
        r->seconds += delta;
    *last = now;
}
