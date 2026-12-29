#include <pspkernel.h>
#include <psprtc.h>
#include <stdio.h>
#include <string.h>
#include "capture.h"

/* Single worker. No heap, no file handles held across checkpoints. */
static unsigned char scratch[SFO_LIMIT] __attribute__((aligned(64)));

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
                      uint32_t length, volatile int *stop)
{
    char name[280], path[PSPL_COVER_PATH_LEN], temp[PSPL_COVER_PATH_LEN + 8];
    SceUID input, output = -1;
    SceIoStat st;
    int ok = 0;
    record_icon_path(r, path);
    if (*stop || sceIoGetstat(path, &st) == 0) return;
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
    while (length && !*stop) {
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
    if (fd < 0) return 0;
    ok = sceIoLseek(fd, offset, PSP_SEEK_SET) == offset &&
         sceIoWrite(fd, r, sizeof(*r)) == (int)sizeof(*r);
    return sceIoClose(fd) >= 0 && ok;
}

int capture_run(const tracker_source *s, volatile int *stop)
{
    tracker_record r;
    SceIoStat st;
    char queue[96];
    uint32_t last, saved = 0, next = 0, icon = 0, length = 0;
    unsigned slot = 0, tries = 0;
    int ready = 0;
    memset(&r, 0, sizeof(r));
    r.magic = RECORD_MAGIC;
    r.platform = s->platform;
    if (!s->disc) memcpy(r.pbp_path, s->path, sizeof(r.pbp_path));
    r.start = last = now_seconds();
    if (!last) return -1;
    snprintf(queue, sizeof(queue), QUEUE_DIR "/%08X.run", (unsigned)r.start);
    while (!*stop) {
        sceKernelDelayThread(500000);
        record_sample(&r, &last, now_seconds());
        if (!ready) {
            int status;
            /* Give the drive and the game's startup I/O priority. */
            if (r.seconds < (s->disc ? 12U : 3U) + tries * 3U || *stop) continue;
            status = metadata(s, &r, &icon, &length);
            if (status < 0) return -2;
            if (status == 0) {
                if (++tries >= 40) return -3;
                continue;
            }
            if (sceIoGetstat(queue, &st) == 0) return -4;
            ready = 1;
        }
        if (r.seconds >= next && !*stop) {
            if (!saved) {
                sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
                sceIoMkdir("ms0:/PSP/SAVEDATA/PSPLIBRARY", 0777);
                sceIoMkdir(QUEUE_DIR, 0777);
            }
            if (checkpoint(queue, &r, slot)) {
                slot ^= 1U;
                if (!saved) copy_icon(s, &r, icon, length, stop);
                saved = r.seconds;
            }
            next = r.seconds + RECORD_INTERVAL;
        }
    }
    if (ready && r.seconds > saved) checkpoint(queue, &r, slot);
    return 0;
}
