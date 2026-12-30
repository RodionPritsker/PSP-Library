/* GPL-3.0-or-later. PSP Library VSH callbacks, see NOTICE.txt. */
static u32 call_target(u32 site, u32 word)
{
    if (word >> 26 != 3) return 0;
    return ((site + 4) & 0xf0000000u) | ((word & 0x03ffffffu) << 2);
}

/* PRO returns the kernel alias of the previous module-start callback.
   With XMBIH 1.8 immediately before us, the storage wrapper is in the
   same <64 KiB user module. Reject absent, remote or recursive targets. */
static int game_route(u32 native, u32 target, u32 handler)
{
    if (target == native) return 1;
    handler &= 0x7fffffffu;
    return target >= 0x08800000u && target < 0x0c000000u &&
        target != handler && (target > handler ? target - handler : handler - target) < 65536;
}

#define FOLDER_FLAG "ms0:/seplugins/psplxmb-folder.flag"
static MenuItem entry, clean_entry;
static int added;
static void *last_context;
static int (*add)(void *, int, MenuItem *);
static int (*execute)(int, int);
static MenuItem *(*backup)(u32, int, MenuItem *);
static const unsigned short *(*lookup)(void *, const char *);

static const char *installed(void)
{
    SceIoStat st;
    if (sceIoGetstat(LIBRARY_PATH, &st) == 0 && st.st_size > 40) return LIBRARY_PATH;
    if (sceIoGetstat(STANDARD_PATH, &st) == 0 && st.st_size > 40) return STANDARD_PATH;
    return NULL;
}

static int add_library(void *ctx, int column, MenuItem *item)
{
    /* Only the native Game storage call comes here. Preserve the handler
       installed by XMBIH for BOTH rows and return the real storage row. */
    if (lookup && (!added || last_context != ctx) &&
        make_item(column, item, &entry) && installed()) {
        SceIoStat st;
        /* Some themes omit network icons. The optional folder uses
           the three standard Game keys and requires no theme edits. */
        if (sceIoGetstat(FOLDER_FLAG, &st) == 0) {
            static const char keys[3][4] = { "EK", "EO", "ES" };
            for (unsigned i = 0; i < 4; ++i) {
                entry.image[i] = keys[0][i];
                entry.shadow[i] = keys[1][i];
                entry.glow[i] = keys[2][i];
            }
        }
        clean_entry = entry;
        last_context = ctx;
        added = 1;
        if (add(ctx, column, &entry) < 0) added = 0;
    }
    return add(ctx, column, item);
}

static const unsigned short *title(void *ctx, const char *name)
{
    static const unsigned short label[] = {'P','S','P',' ','L','i','b','r','a','r','y',0};
    return same(name, LIBRARY_TEXT) ? label : lookup(ctx, name);
}

static MenuItem *restore(u32 arg, int column, MenuItem *item)
{
    /* This row has its own identity. Reusing the storage ID makes VSH
       attach a free-space subtitle after returning from a submenu. */
    if (added && item && is_library(item->action, item->arg) &&
        (item->id == LIBRARY_ID || same(item->text, LIBRARY_TEXT))) {
        *item = clean_entry;
        return item;
    }
    return backup(arg, column, item);
}

static int open_library(int action, int arg)
{
    /* LoadExec passes this block to vshmain when the app exits. Request
       PRO's menu return only for this launch, leaving cold boot alone.
       Keep the whole block alive outside the VSH action thread's stack. */
    static u32 menu_return[1024 / sizeof(u32)] = {
        [0] = sizeof(menu_return), [1] = 0x20, [16] = 1
    };
    struct SceKernelLoadExecVSHParam p = {0};
    const char *path;
    if (!is_library(action, arg)) return execute(action, arg);
    path = installed();
    if (!path) return 0;
    p.size = sizeof(p);
    p.args = 1;
    while (path[p.args - 1]) ++p.args;
    p.argp = (void *)path;
    p.key = "game";
    p.vshmain_args_size = sizeof(menu_return);
    p.vshmain_args = menu_return;
    return sctrlKernelLoadExecVSHMs2(path, &p);
}
