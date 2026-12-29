/* GPL-3.0-or-later. Derived from GCLite (see NOTICE.txt). */
#ifndef PSPL_XMB_MENU_H
#define PSPL_XMB_MENU_H
#include <stdint.h>

/* Uncompacted category at the Game storage call, before XMBIH runs. */
#define GAME_COLUMN 5
#define GAME_ACTION 15
#define LIBRARY_ID 151
#define LIBRARY_ACTION 0x504C
#define LIBRARY_TEXT "pspl_open"
#define LIBRARY_PATH "ms0:/PSP/PSPLIBRARY/EBOOT.PBP"
#define STANDARD_PATH "ms0:/PSP/GAME/PSPLIBRARY/EBOOT.PBP"

/* The 6.60 VSH item ABI is 80 bytes, with borrowed XMB resource names. */
typedef struct {
    int32_t id, relocate, action, arg;
    uint32_t context, subtitle, unk;
    char sound, memstick, umd, image[4], shadow[4], glow[4], text[37];
} MenuItem;
typedef char check_size[sizeof(MenuItem) == 80 ? 1 : -1];

static int same(const char *a, const char *b)
{
    if (!a) return 0;
    while (*b && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static int make_item(int column, const MenuItem *ms, MenuItem *item)
{
    unsigned i;
    const char name[] = LIBRARY_TEXT;
    if (column != GAME_COLUMN || !ms || !same(ms->text, "msgshare_ms")) return 0;
    for (i = 0; i < sizeof(*item); ++i)
        ((unsigned char *)item)[i] = ((const unsigned char *)ms)[i];
    /* An independent row, not another removable device. XMBIH uses the
       low byte of relocate to find the native storage row on boot/wake. */
    item->relocate = 0;
    item->id = LIBRARY_ID;
    item->action = GAME_ACTION;
    item->arg = LIBRARY_ACTION;
    item->context = item->subtitle = 0;
    item->memstick = item->umd = 0;
    for (i = 0; i < sizeof(name); ++i) item->text[i] = name[i];
    return 1;
}

static int is_library(int action, int arg)
{
    return action == GAME_ACTION && arg == LIBRARY_ACTION;
}

static int supported(uint32_t version, int model)
{
    return version == 0x06060010 && model == 10;
}
#endif
