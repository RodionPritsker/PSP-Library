#include <pspiofilemgr.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include "../tracker/import.h"
#include "psplibrary/storage.h"

#define LIBRARY DATA_DIR "library.db"
#define BATCH 128
tracker_status tracker_state;

typedef struct {
    char name[13];
    uint32_t start;
} pending_file;
static pending_file batch[BATCH];

static int earlier(const void *a, const void *b)
{
    uint32_t left = ((const pending_file *)a)->start, right = ((const pending_file *)b)->start;
    return (left > right) - (left < right);
}

static unsigned list_batch(void)
{
    SceUID dir = sceIoDopen(QUEUE_DIR);
    SceIoDirent entry;
    unsigned count = 0;
    int status;
    if (dir < 0) return 0;
    for (;;) {
        char *end;
        unsigned long start;
        memset(&entry, 0, sizeof(entry));
        status = sceIoDread(dir, &entry);
        if (status <= 0) break;
        if (FIO_S_ISDIR(entry.d_stat.st_mode) || strlen(entry.d_name) != 12 ||
            strspn(entry.d_name, "0123456789ABCDEFabcdef") != 8 ||
            (strcmp(entry.d_name + 8, ".run") && strcmp(entry.d_name + 8, ".RUN"))) continue;
        start = strtoul(entry.d_name, &end, 16);
        if (end != entry.d_name + 8 || !start) continue;
        if (count == BATCH) {
            tracker_state.pending++;
            continue;
        }
        memcpy(batch[count].name, entry.d_name, 13);
        batch[count++].start = (uint32_t)start;
    }
    sceIoDclose(dir);
    if (status < 0) tracker_state.failed = 1;
    qsort(batch, count, sizeof(batch[0]), earlier);
    return count;
}

static int read_record(const char *path, uint32_t start, tracker_record *result)
{
    tracker_record slots[2];
    const tracker_record *best;
    FILE *file = fopen(path, "rb");
    size_t bytes;
    int ok;
    if (!file) return 0;
    bytes = fread(slots, 1, sizeof(slots), file);
    ok = !ferror(file) && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    best = newest_slot(slots, bytes);
    if (!ok || !best || best->start != start) return 0;
    *result = *best;
    return 1;
}

static int missing(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return errno == ENOENT;
    fclose(file);
    return 0;
}

static int load_user(pspl_library_t *lib)
{
    int result = pspl_storage_load(LIBRARY, lib);
    if (result == 0) return 1;
    if (pspl_storage_load(LIBRARY ".bak", lib) == 0) {
        tracker_state.backup = 1;
        return 1;
    }
    if (!missing(LIBRARY) || !missing(LIBRARY ".bak")) tracker_state.failed = 1;
    return 0;
}

static int commit_batch(pspl_library_t *lib)
{
    pspl_library_t check;
    int ok;
    /* Do not rotate a bad primary on top of the only good backup. */
    if (tracker_state.backup && !missing(LIBRARY) &&
        (!missing(LIBRARY ".bad") || rename(LIBRARY, LIBRARY ".bad"))) return 0;
    if (pspl_storage_save(LIBRARY, lib) != 0) return 0;
    pspl_library_init(&check);
    ok = pspl_storage_load(LIBRARY, &check) == 0 &&
         check.game_count == lib->game_count && check.session_count == lib->session_count;
    pspl_library_free(&check);
    return ok;
}

int import_inbox(pspl_library_t *lib)
{
    int loaded;
    unsigned count, i, added = 0;
    char path[96];
    tracker_record r;
    tracker_state.installed = pspl_storage_exists("ms0:/seplugins/pspltracker.prx");
    tracker_state.xmb = pspl_storage_exists("ms0:/seplugins/psplxmb.prx");
    loaded = load_user(lib);
    count = list_batch();
    if (tracker_state.failed) {
        tracker_state.pending += count;
        return loaded;
    }
    for (i = 0; i < count; ++i) {
        int result;
        snprintf(path, sizeof(path), QUEUE_DIR "/%.12s", batch[i].name);
        if (!read_record(path, batch[i].start, &r)) {
            ++tracker_state.skipped;
            batch[i].name[0] = 0;
            continue;
        }
        result = import_record(lib, &r);
        if (result < 0) break;
        added += result;
    }
    if (i != count || (added && !commit_batch(lib))) {
        tracker_state.failed = 1;
        tracker_state.pending += count;
        pspl_library_free(lib);
        pspl_library_init(lib);
        return load_user(lib);
    }
    tracker_state.imported = added;
    /* Duplicate records can survive a reboot between commit and cleanup. */
    for (i = 0; i < count; ++i) {
        if (!batch[i].name[0]) continue;
        snprintf(path, sizeof(path), QUEUE_DIR "/%.12s", batch[i].name);
        if (remove(path) != 0) tracker_state.pending++;
    }
    return loaded || added;
}
