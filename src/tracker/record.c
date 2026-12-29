#include "record.h"
#include "import.h"
#include "rom.h"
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
           r->title[0] && !r->title[sizeof(r->title)-1] && !r->version[sizeof(r->version)-1] &&
           !r->pbp_path[sizeof(r->pbp_path)-1] &&
           ((r->platform == PSPL_PLATFORM_PSP || r->platform == PSPL_PLATFORM_PS1) ?
            ((!r->pbp_path[0] || (!strncmp(r->pbp_path, "ms0:/", 5) && !strstr(r->pbp_path, ".."))) &&
             !r->disc_id[10] && normalize_disc_id(r->disc_id, id) && !strcmp(r->disc_id, id)) :
            rom_valid(r)) &&
           r->checksum == record_checksum(r);
}

void record_icon_path(const tracker_record *r, char path[PSPL_COVER_PATH_LEN])
{
    snprintf(path, PSPL_COVER_PATH_LEN, ICON_DIR "/%s-%s.png",
             r->platform == PSPL_PLATFORM_PS1 ? "PS1" : "PSP", r->disc_id);
}

/* Ignore long gaps between samples, including suspend and wall-clock jumps.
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

const tracker_record *newest_slot(const tracker_record slots[2], size_t bytes)
{
    const tracker_record *best = NULL;
    if (bytes >= sizeof(*slots) && record_valid(slots)) best = slots;
    if (bytes >= 2 * sizeof(*slots) && record_valid(slots + 1)) {
        if (best && (best->start != slots[1].start || best->platform != slots[1].platform ||
                     strcmp(best->disc_id, slots[1].disc_id))) return NULL;
        if (!best || slots[1].seconds > best->seconds) best = slots + 1;
    }
    return best;
}
