#include "../src/tracker/import.h"
#include "../src/tracker/metadata.h"
#include "../src/tracker/rom.h"
#include "../xmb/menu.h"
#include "psplibrary/storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_menu(void)
{
    MenuItem ms = {0}, entry = {0};
    assert(supported(0x06060010, 10));
    assert(!supported(0x06060110, 10) && !supported(0x06060010, 4));
    assert(!make_item(5, NULL, &entry) && !make_item(5, &ms, &entry));
    ms.id = 12;
    ms.context = 42;
    strcpy(ms.text, "msgshare_ms");
    assert(!make_item(2, &ms, &entry));
    assert(make_item(5, &ms, &entry));
    assert(!strcmp(entry.text, LIBRARY_TEXT) && entry.id != ms.id && !entry.context);
    assert(is_library(entry.action, entry.arg) && !is_library(ms.action, ms.arg));
    assert(!is_library(0, entry.arg) && !is_library(entry.action, 1));
    assert(ms.id == 12 && ms.context == 42 && !strcmp(ms.text, "msgshare_ms"));
}

static void test_roms(void)
{
    char source[256] = {0};
    unsigned char bytes[16] = {0};
    tracker_record r = {0};
    pspl_library_t lib;
    int i;
    static const char *names[] = {"ms0:/a.gba", "ms0:/a.gb", "ms0:/a.gbc",
                                  "ms0:/a.nes", "ms0:/a.sfc", "ms0:/a.SMC"};
    assert(rom_source_path("ms0:/PSP/GAME/Gameboy Advance/EBOOT.PBP", source) == ROM_LAST);
    assert(!strcmp(source, "ms0:/PSP/GAME/Gameboy Advance/lastPlayed"));
    assert(rom_source_path("ms0:/PSP/GAME/RetroArch/cores/snes_libretro.PBP", source) == ROM_RETRO);
    assert(!strcmp(source, "ms0:/PSP/RETROARCH/content_history.lpl"));
    assert(!rom_source_path("ms0:/PSP/GAME/EXAMPLE/EBOOT.PBP", source));
    for (i = 0; i < 6; ++i) {
        assert(rom_path(names[i], ROM_LAST, &r));
        assert(r.platform == (unsigned)(i == 5 ? PSPL_PLATFORM_SNES : PSPL_PLATFORM_GBA + i));
    }
    assert(!rom_path("ms0:/../bad.gba", ROM_LAST, &r));
    assert(!rom_path("ms0:/evil.zip#foo.gba", ROM_LAST, &r));
    assert(!rom_path("flash0:/bad.gba", ROM_LAST, &r));
    assert(!rom_path("{\"items\":[{\"path\":\"ms0:/a.zip\"},{\"path\":\"ms0:/b.gb\"}]}",
                     ROM_RETRO, &r));
    assert(rom_path("{\"items\": [ {\"path\": \"ms0:\\/Alpha.nes\"} ]}", ROM_RETRO, &r));
    assert(r.platform == PSPL_PLATFORM_NES && !strcmp(r.title, "Alpha"));
    assert(rom_path("load_gamepak: Starting to load game: ms0:/old.gba\n"
                    "load_gamepak: Saving last played game with full path: ms0:/ROM/Orbit.GBA\r\n",
                    ROM_FROG_LOG, &r));
    assert(!strcmp(r.title, "Orbit"));
    r.magic = RECORD_MAGIC;
    r.start = 500;
    r.seconds = 177;
    rom_identity(&r, bytes, sizeof(bytes), 1024);
    r.checksum = record_checksum(&r);
    pspl_library_init(&lib);
    assert(import_record(&lib, &r) == 1 && import_record(&lib, &r) == 0);
    r.start = 888;
    assert(rom_path("ms0:/other/Renamed.gba", ROM_LAST, &r));
    rom_identity(&r, bytes, sizeof(bytes), 1024);
    r.checksum = record_checksum(&r);
    assert(import_record(&lib, &r) == 1 && lib.game_count == 1);
    assert(lib.games[0].total_seconds == 354);
    {
        FILE *catalog = fopen("test-roms.tsv", "wb");
        assert(catalog);
        fprintf(catalog, "bad record\n%s\tOrbit Adventure\r\n", lib.games[0].content_key);
        fprintf(catalog, "%s\tInvalid|record\n", lib.games[0].content_key);
        fclose(catalog);
        strcpy(lib.games[0].cover_path, "custom.png");
        apply_rom_catalog(&lib, "test-roms.tsv");
        assert(!strcmp(lib.games[0].title, "Orbit Adventure"));
        assert(!strcmp(lib.games[0].cover_path, "custom.png"));
        assert(lib.games[0].total_seconds == 354 && lib.games[0].session_count == 2);
        remove("test-roms.tsv");
    }
    bytes[0] = 1;
    rom_identity(&r, bytes, sizeof(bytes), 1024);
    r.checksum = record_checksum(&r);
    assert(import_record(&lib, &r) == 1 && lib.game_count == 2);
    r.platform = PSPL_PLATFORM_PSP;
    r.checksum = record_checksum(&r);
    assert(!record_valid(&r));
    pspl_library_free(&lib);
}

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
    test_menu();
    test_roms();
    puts("ROM metadata, import, identity and XMB menu routing: OK");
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
