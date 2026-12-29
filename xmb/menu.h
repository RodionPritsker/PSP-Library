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

/* The 6.60 VSH item ABI is 80 bytes, with theme resource keys. */
typedef struct {
    int32_t id, relocate, action, arg;
    uint32_t context, subtitle, device;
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
    /* Street has no PSP Go resume item in slot 6. The native storage
       group stays at 7 so Item Hider's boot/wake focus still finds it.
       Use the non-storage device sentinel at +24, never the MS descriptor. */
    static const MenuItem shortcut = {
        .id = LIBRARY_ID, .relocate = 6,
        .action = GAME_ACTION, .arg = LIBRARY_ACTION,
        .device = UINT32_MAX, .sound = 1,
        .image = "ET", .shadow = "FC", .glow = "FL", .text = LIBRARY_TEXT
    };
    if (column != GAME_COLUMN || !ms || !same(ms->text, "msgshare_ms")) return 0;
    *item = shortcut;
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
