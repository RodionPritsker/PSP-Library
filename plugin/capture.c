#include <pspkernel.h>
#include <pspkerror.h>
#include <psprtc.h>
#include <stdio.h>
#include <string.h>
#include "capture.h"
#include "rom.h"

/* Single worker. No heap, no file handles held across checkpoints. */
static unsigned char scratch[SFO_LIMIT] __attribute__((aligned(64)));
static volatile int stop;
static SceUID wake;

int capture_prepare(void)
{
    stop = 0;
    wake = sceKernelCreateSema("PSPLibStop", 0, 0, 1, NULL);
    return wake < 0 ? -1 : 0;
}

void capture_stop(void)
{
    stop = 1;
    sceKernelSignalSema(wake, 1);
}

void capture_dispose(void)
{
    sceKernelDeleteSema(wake);
}

/* A normal exit must wake the worker before module_stop's two-second limit.
 * The semaphore also covers a stop arriving just before the wait. */
static void wait_sample(unsigned seconds)
{
    SceUInt timeout = seconds * 1000000U;
    if (sceKernelWaitSema(wake, 1, &timeout) != (int)SCE_KERNEL_ERROR_WAIT_TIMEOUT)
        stop = 1;
}

static uint32_t now_seconds(void)
{
    u64 tick;
    const u64 epoch = 62135596800000000ULL;
    if (sceRtcGetCurrentTick(&tick) < 0 || tick <= epoch) return 0;
    return (uint32_t)((tick - epoch) / 1000000ULL);
}

static int read_exact(SceUID fd, void *dest, unsigned size)
{
    unsigned char *p = dest;
    while (size) {
        int n = sceIoRead(fd, p, size);
        if (n <= 0) return 0;
        p += n;
        size -= (unsigned)n;
    }
    return 1;
}

/* Return 0 for media still loading and -1 for an unsupported title. */
static int metadata(const tracker_source *s, tracker_record *r, uint32_t *offset, uint32_t *length)
{
    char name[280];
    unsigned char h[40];
    SceUID fd;
    SceOff size;
    uint32_t begin = 0, end;
    int result = 0;
    snprintf(name, sizeof(name), "%s%s", s->path, s->disc ? "/PARAM.SFO" : "");
    fd = sceIoOpen(name, PSP_O_RDONLY, 0);
    if (fd < 0) return 0;
    size = sceIoLseek(fd, 0, PSP_SEEK_END);
    if (size <= 0 || (u64)size > UINT32_MAX || sceIoLseek(fd, 0, PSP_SEEK_SET) < 0) goto done;
    if (s->disc) {
        *offset = (uint32_t)size;
        *length = 0;
        if (size > SFO_LIMIT) goto done;
    } else {
        if (!read_exact(fd, h, sizeof(h)) || !pbp_sections(h, (uint32_t)size, &begin, offset, &end)) {
            result = -1;
            goto done;
        }
        *length = end - *offset;
        if (sceIoLseek(fd, begin, PSP_SEEK_SET) != begin) goto done;
    }
    if (read_exact(fd, scratch, *offset - begin))
        result = read_sfo(scratch, *offset - begin, r) ? 1 : -1;
done:
    sceIoClose(fd);
    return result;
}

static void copy_icon(const tracker_source *s, const tracker_record *r, uint32_t offset,
                      uint32_t length)
{
    char name[280], path[PSPL_COVER_PATH_LEN], temp[PSPL_COVER_PATH_LEN + 8];
    SceUID input, output = -1;
    SceIoStat st;
    int ok = 0;
    record_icon_path(r, path);
    if (stop || sceIoGetstat(path, &st) == 0) return;
    snprintf(name, sizeof(name), "%s%s", s->path, s->disc ? "/ICON0.PNG" : "");
    snprintf(temp, sizeof(temp), "%s.tmp", path);
    input = sceIoOpen(name, PSP_O_RDONLY, 0);
    if (input < 0) return;
    if (s->disc) {
        SceOff size = sceIoLseek(input, 0, PSP_SEEK_END);
        if (size < 33 || size > ICON_LIMIT) goto done;
        length = (uint32_t)size;
        offset = 0;
    }
    if (length < 33 || length > ICON_LIMIT || sceIoLseek(input, offset, PSP_SEEK_SET) != offset)
        goto done;
    while (length && !stop) {
        unsigned n = length < sizeof(scratch) ? length : sizeof(scratch);
        if (!read_exact(input, scratch, n)) goto done;
        if (output < 0) {
            if (memcmp(scratch, "\211PNG\r\n\032\n", 8) || memcmp(scratch + 12, "IHDR", 4)) goto done;
            sceIoMkdir(ICON_DIR, 0777);
            output = sceIoOpen(temp, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0666);
            if (output < 0) goto done;
        }
        if (sceIoWrite(output, scratch, n) != (int)n) goto done;
        length -= n;
        if (length) sceKernelDelayThread(10000);
    }
    ok = length == 0;
done:
    sceIoClose(input);
    if (output >= 0) {
        if (sceIoClose(output) < 0 || !ok || sceIoRename(temp, path) < 0) sceIoRemove(temp);
    }
}

static int checkpoint(const char *queue, tracker_record *r, unsigned slot)
{
    SceUID fd;
    int ok;
    unsigned offset = slot * sizeof(*r);
    r->checksum = record_checksum(r);
    fd = sceIoOpen(queue, PSP_O_WRONLY | PSP_O_CREAT, 0666);
    if (fd < 0) {
        /* Normally inbox already exists, including across ROM switches. */
        SceIoStat st;
        if (sceIoGetstat(QUEUE_DIR, &st) == 0) return 0;
        sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
        sceIoMkdir("ms0:/PSP/SAVEDATA/PSPLIBRARY", 0777);
        sceIoMkdir(QUEUE_DIR, 0777);
        fd = sceIoOpen(queue, PSP_O_WRONLY | PSP_O_CREAT, 0666);
        if (fd < 0) return 0;
    }
    ok = sceIoLseek(fd, offset, PSP_SEEK_SET) == offset &&
         sceIoWrite(fd, r, sizeof(*r)) == (int)sizeof(*r);
    return sceIoClose(fd) >= 0 && ok;
}

/* Only watch the selected emulator's own small metadata files. No changes
 * to its ROMs, save files, firmware, or game I/O. */
typedef struct {
    char path[280];
    int mode, missing;
    unsigned retries;
    SceOff size, offset;
    ScePspDateTime time;
} rom_marker;

/* Take the initial snapshot before the emulator opens its ROM chooser.
 * A pre-existing history file alone never creates a session. */
static int changed(rom_marker *m, int baseline)
{
    SceIoStat st;
    m->missing = sceIoGetstat(m->path, &st) < 0;
    if (m->missing || st.st_size <= 0) return 0;
    if (m->size == st.st_size && !memcmp(&m->time, &st.sce_st_mtime, sizeof(m->time)))
        return m->retries > 0 && m->retries < 3;
    m->retries = 0;
    if (m->mode == ROM_FROG_LOG) {
        /* Older events in an appended debug log must never restart a ROM. */
        m->offset = st.st_size > m->size ? m->size : 0;
        if (st.st_size - m->offset > 1024) m->offset = st.st_size - 1024;
    }
    m->size = st.st_size;
    m->time = st.sce_st_mtime;
    return !baseline;
}

static int read_marker(rom_marker *m, tracker_record *r)
{
    SceUID fd = sceIoOpen(m->path, PSP_O_RDONLY, 0);
    int bytes = -1;
    if (fd < 0) return -1;
    if (!m->offset || sceIoLseek(fd, m->offset, PSP_SEEK_SET) == m->offset)
        bytes = sceIoRead(fd, scratch, m->mode == ROM_RETRO ? 4096 : 1024);
    sceIoClose(fd);
    if (bytes <= 0) return -1;
    scratch[bytes] = 0;
    return rom_path((const char *)scratch, m->mode, r);
}

/* Bound reads even on large cartridges. Identity survives a rename, but
 * revisions with equal length and identical sampled sectors can coincide. */
static int identify_rom(tracker_record *r)
{
    SceUID fd = sceIoOpen(r->pbp_path, PSP_O_RDONLY, 0);
    SceOff size;
    unsigned n;
    int ok = 0;
    if (fd < 0) return 0;
    size = sceIoLseek(fd, 0, PSP_SEEK_END);
    if (size <= 0 || (u64)size > UINT32_MAX || sceIoLseek(fd, 0, PSP_SEEK_SET) < 0) goto done;
    n = size > (SceOff)sizeof(scratch) ? sizeof(scratch) / 2 : (unsigned)size;
    if (!read_exact(fd, scratch, n)) goto done;
    if (size > (SceOff)sizeof(scratch)) {
        if (sceIoLseek(fd, size - n, PSP_SEEK_SET) != size - n ||
            !read_exact(fd, scratch + n, n)) goto done;
        n *= 2;
    }
    rom_identity(r, scratch, n, (uint32_t)size);
    ok = 1;
done:
    sceIoClose(fd);
    return ok;
}

enum { ROM_FAST_POLL = 5, ROM_PLAY_POLL = 10, ROM_LOG_RECHECK = 3 };

static int watch_roms(rom_marker *markers, unsigned count)
{
    tracker_record active = {0}, candidate;
    SceIoStat st;
    char queue[96];
    uint32_t last = 0, saved = 0, next = 1;
    unsigned i, slot = 0, until_poll = ROM_FAST_POLL, slow_polls = 0;
    for (i = 0; i < count; ++i) changed(&markers[i], 1);
    while (!stop) {
        uint32_t now;
        /* Stay below record_sample's suspend threshold even between polls.
         * Keep the first checkpoint one second after detecting a new ROM. */
        unsigned delay = !active.start ? until_poll : (until_poll == 1 || !saved ? 1 : 2);
        unsigned checks;
        int switched = 0;
        wait_sample(delay);
        until_poll -= delay;
        now = now_seconds();
        if (active.start) record_sample(&active, &last, now);
        /* Keep the chooser and the first ten seconds of a new ROM responsive.
         * During steady play, probe absent optional logs every third poll.
         * Always check lastPlayed / RetroArch history, even on first use. */
        checks = !until_poll && now ? count : 0;
        if (checks) {
            if (active.start && active.seconds >= ROM_PLAY_POLL)
                slow_polls = (slow_polls + 1) % ROM_LOG_RECHECK;
            else
                slow_polls = 0;
        }
        for (i = 0; i < checks && !stop; ++i) {
            int status;
            if (slow_polls && markers[i].mode == ROM_FROG_LOG && markers[i].missing &&
                !markers[0].missing && !markers[i].retries) continue;
            /* A newly discovered fallback can contain an older event than
             * the switch we just accepted. Baseline it before the next poll. */
            if (!changed(&markers[i], switched && markers[i].missing)) continue;
            memset(&candidate, 0, sizeof(candidate));
            status = read_marker(&markers[i], &candidate);
            if (status < 0) {
                ++markers[i].retries;
                continue;
            }
            if (!status) {
                /* A new unsupported selection must not continue an old timer. */
                if (markers[i].mode == ROM_FROG_LOG) continue;
                candidate.platform = 0;
            } else {
                if (active.start && !strcmp(active.pbp_path, candidate.pbp_path)) {
                    markers[i].retries = 0;
                    continue;
                }
                if (!identify_rom(&candidate)) {
                    /* A writer may still have the ROM open exclusively. */
                    ++markers[i].retries;
                    continue;
                }
            }
            markers[i].retries = 0;
            if (active.start && active.seconds > saved && !checkpoint(queue, &active, slot)) {
                ++markers[i].retries;
                continue;
            }
            active.start = 0;
            switched = 1;
            slow_polls = 0;
            if (!candidate.platform) continue;
            snprintf(queue, sizeof(queue), QUEUE_DIR "/%08X.run", (unsigned)now);
            if (sceIoGetstat(queue, &st) == 0) continue;
            active = candidate;
            active.magic = RECORD_MAGIC;
            active.start = last = now;
            slot = saved = 0;
            next = 1;
        }
        if (!until_poll)
            until_poll = active.start && active.seconds >= ROM_PLAY_POLL ? ROM_PLAY_POLL : ROM_FAST_POLL;
        if (active.start && active.seconds >= next && !stop) {
            if (checkpoint(queue, &active, slot)) {
                saved = active.seconds;
                slot ^= 1U;
            }
            next = active.seconds + (saved ? RECORD_INTERVAL : 3U);
        }
    }
    if (active.start) {
        record_sample(&active, &last, now_seconds());
        if (active.seconds > saved) checkpoint(queue, &active, slot);
    }
    return 0;
}

static int emulator(const char *boot)
{
    rom_marker markers[3] = {0};
    SceIoStat st;
    char *file;
    int mode = rom_source_path(boot, markers[0].path);
    if (mode == ROM_RETRO) {
        markers[0].mode = mode;
        return watch_roms(markers, 1);
    }
    if (!markers[0].path[0]) return 1;
    file = markers[0].path + strlen(markers[0].path) - strlen("lastPlayed");
    if (!mode) {
        strcpy(file, "FROGGBA.CFG");
        if (sceIoGetstat(markers[0].path, &st) < 0) return 1;
        strcpy(file, "lastPlayed");
    }
    markers[0].mode = ROM_LAST;
    markers[1].mode = markers[2].mode = ROM_FROG_LOG;
    memcpy(markers[1].path, markers[0].path, (size_t)(file - markers[0].path));
    strcpy(markers[1].path + (file - markers[0].path), "froggba_debug.log");
    memcpy(markers[2].path, markers[0].path, (size_t)(file - markers[0].path));
    strcpy(markers[2].path + (file - markers[0].path), "roms/froggba_debug.log");
    return watch_roms(markers, 3);
}

int capture_run(const tracker_source *s)
{
    tracker_record r;
    SceIoStat st;
    char queue[96];
    uint32_t last, saved = 0, next = 0, icon = 0, length = 0;
    unsigned slot = 0, tries = 0;
    int ready = 0;
    if (!s->disc && s->platform == PSPL_PLATFORM_PSP && !emulator(s->path)) return 0;
    memset(&r, 0, sizeof(r));
    r.magic = RECORD_MAGIC;
    r.platform = s->platform;
    if (!s->disc) memcpy(r.pbp_path, s->path, sizeof(r.pbp_path));
    r.start = last = now_seconds();
    if (!last) return -1;
    snprintf(queue, sizeof(queue), QUEUE_DIR "/%08X.run", (unsigned)r.start);
    while (!stop) {
        wait_sample(!ready && !s->disc && r.seconds == 2 ? 1 : 2);
        record_sample(&r, &last, now_seconds());
        if (!ready) {
            int status;
            /* Give the drive and the game's startup I/O priority. */
            if (r.seconds < (s->disc ? 12U : 3U) + tries * 3U || stop) continue;
            status = metadata(s, &r, &icon, &length);
            if (status < 0) return -2;
            if (status == 0) {
                if (++tries >= 40) return -3;
                continue;
            }
            if (sceIoGetstat(queue, &st) == 0) return -4;
            ready = 1;
        }
        if (r.seconds >= next && !stop) {
            if (checkpoint(queue, &r, slot)) {
                slot ^= 1U;
                if (!saved) copy_icon(s, &r, icon, length);
                saved = r.seconds;
            }
            next = r.seconds + (saved ? RECORD_INTERVAL : 3U);
        }
    }
    if (ready) {
        record_sample(&r, &last, now_seconds());
        if (r.seconds > saved) checkpoint(queue, &r, slot);
    }
    return 0;
}
