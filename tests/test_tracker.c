#include "../src/tracker/import.h"
#include "../src/tracker/metadata.h"
#include "psplibrary/storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_media(void)
{
    tracker_record r = {0};
    unsigned char pbp[40] = {0,'P','B','P'};
    uint32_t s, i, e;
    unsigned char data[112] = {0,'P','S','F'};
    size_t n;
    assert(launch_platform(0x100, 0x120, NULL) == 0);
    assert(launch_platform(0x200, 0x120, NULL) == PSPL_PLATFORM_PSP);
    assert(launch_platform(0x200, 0x123, NULL) == PSPL_PLATFORM_PSP);
    assert(launch_platform(0x300, 0x143, NULL) == PSPL_PLATFORM_PS1);
    assert(launch_platform(0x200, 0x144, NULL) == PSPL_PLATFORM_PS1);
    assert(launch_platform(0x200, 0x121, NULL) == 0);
    assert(launch_platform(0x200, 0x141, "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN") == PSPL_PLATFORM_PSP);
    assert(launch_platform(0x200, 0x141, "ms0:/PSP/GAME/TEST/EBOOT.PBP") == PSPL_PLATFORM_PSP);
    assert(launch_platform(0x200, 0x141, NULL) == 0);
    assert(!normalize_disc_id("../../bad", r.disc_id));
    assert(!normalize_disc_id("ULUS-00000", r.disc_id));
    assert(normalize_disc_id("ulus10509", r.disc_id));
    assert(!strcmp(r.disc_id, "ULUS-10509"));
    pbp[8] = 40; pbp[12] = 152; pbp[16] = 200;
    assert(pbp_sections(pbp, 200, &s, &i, &e));
    assert(s == 40 && i == 152 && e == 200);
    assert(!pbp_sections(pbp, 199, &s, &i, &e));
    pbp[11] = 255;
    assert(!pbp_sections(pbp, 200, &s, &i, &e));
    data[8] = 52; data[12] = 72; data[16] = 2;
    data[23] = 2; data[24] = 10;
    data[36] = 8; data[39] = 2; data[40] = 12; data[48] = 12;
    memcpy(data + 52, "DISC_ID\0TITLE", 14);
    memcpy(data + 72, "SLUS01234", 10);
    memcpy(data + 84, "Test title", 11);
    for (n = 0; n < 96; ++n) assert(!read_sfo(data, n, &r));
    assert(read_sfo(data, sizeof(data), &r));
    assert(!strcmp(r.disc_id, "SLUS-01234") && !strcmp(r.title, "Test title"));
    memcpy(data + 84, "PSP Library", 12);
    assert(!read_sfo(data, sizeof(data), &r));
    memset(data + 48, 0xff, 4);
    assert(!read_sfo(data, sizeof(data), &r));
}

void test_tracker_import(void)
{
    tracker_record slots[2] = {{0}};
    tracker_record *r = slots;
    pspl_library_t lib;
    uint32_t last = 100;
    char icon[PSPL_COVER_PATH_LEN];
    test_media();
    r->magic = RECORD_MAGIC;
    r->platform = PSPL_PLATFORM_PSP;
    strcpy(r->disc_id, "ULUS-10509");
    strcpy(r->title, "Test");
    r->start = last;
    record_sample(r, &last, 101);
    record_sample(r, &last, 103);
    record_sample(r, &last, 3703); /* sleep */
    record_sample(r, &last, 3704);
    record_sample(r, &last, 1); /* clock moved back */
    assert(r->seconds == 4);
    r->checksum = record_checksum(r);
    assert(record_valid(r));
    slots[1] = slots[0];
    slots[1].seconds = 19;
    slots[1].checksum = record_checksum(slots + 1);
    assert(newest_slot(slots, sizeof(slots)) == slots + 1);
    assert(newest_slot(slots, sizeof(slots) - 1) == slots);
    slots[1].title[0] ^= 1;
    assert(newest_slot(slots, sizeof(slots)) == slots);
    assert(!newest_slot(slots, sizeof(*r) - 1));
    pspl_library_init(&lib);
    assert(import_record(&lib, r) == 1);
    assert(import_record(&lib, r) == 0);
    assert(lib.session_count == 1 && lib.games[0].total_seconds == 4);
    assert(!strcmp(lib.games[0].content_key, "PSP:ULUS-10509"));
    strcpy(lib.games[0].cover_path, "covers/custom.png");
    r->start = 80;
    r->checksum = record_checksum(r);
    assert(import_record(&lib, r) == 1);
    assert(lib.games[0].first_started_at == 80 && lib.games[0].last_started_at == 100);
    assert(lib.sessions[0].started_at == 80 && lib.sessions[1].started_at == 100);
    assert(import_record(&lib, r) == 0);
    assert(lib.games[0].session_count == 2 && !strcmp(lib.games[0].cover_path, "covers/custom.png"));
    r->platform = PSPL_PLATFORM_PS1;
    r->checksum = record_checksum(r);
    assert(import_record(&lib, r) == 1);
    assert(lib.game_count == 2 && lib.session_count == 3);
    assert(!strcmp(lib.games[1].content_key, "PS1:ULUS-10509"));
    record_icon_path(r, icon);
    assert(!strcmp(icon, ICON_DIR "/PS1-ULUS-10509.png"));
    r->seconds++;
    assert(import_record(&lib, r) < 0);
    r->checksum = record_checksum(r);
    assert(import_record(&lib, r) < 0); /* conflicting duplicate */
    r->start = UINT32_MAX;
    r->checksum = record_checksum(r);
    assert(!record_valid(r));
    r->start = 210;
    strcpy(r->pbp_path, "ms0:/../invalid");
    r->checksum = record_checksum(r);
    assert(!record_valid(r));
    pspl_library_free(&lib);
    puts("Tracker metadata, sleep, checkpoint recovery and import: OK");
}
