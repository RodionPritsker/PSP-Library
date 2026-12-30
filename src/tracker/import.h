#ifndef PSPL_IMPORT_H
#define PSPL_IMPORT_H
#include "record.h"

typedef struct {
    unsigned imported;
    unsigned skipped;
    unsigned pending;
    int failed;
    int backup;
    int installed;
    int xmb;
} tracker_status;

const tracker_record *newest_slot(const tracker_record slots[2], size_t bytes);
int import_record(pspl_library_t *lib, const tracker_record *r);
int import_inbox(pspl_library_t *lib);
void apply_rom_catalog(pspl_library_t *lib, const char *path);
extern tracker_status tracker_state;
#endif
