/*
 *  this file is part of Game Categories Lite
 *  Contain parts of Game Categories Revised/Light
 *  Contain parts of 6.39 TN-A, XmbControl
 *
 *  Copyright (C) 2009-2011, Bubbletune
 *  Copyright (C) 2011, Total_Noob
 *  Copyright (C) 2011, Codestation
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
/* PSP Library 2026 adaptation. Only extend the Game column on Street
 * 6.60. All changes have the lifetime of the current VSH instance. */
#include <pspuser.h>
#include <psploadexec_kernel.h>
#include <pspsdk.h>
#include "pspdefs.h"
#include "menu.h"

PSP_MODULE_INFO("PSPLibraryXMB", 0x0807, 1, 0);

extern int sctrlKernelLoadExecVSHMs2(const char *, struct SceKernelLoadExecVSHParam *);
extern void ClearCaches(void);
extern void add_vsh_item_stub(void), execute_action_stub(void), paf_get_text_stub(void);
static STMOD_HANDLER previous;
static MenuItem entry;
static int ms_id;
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
    if (lookup && make_item(column, item, &entry) && installed()) {
        ms_id = item->id;
        add(ctx, column, &entry);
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
    if (item && item->id == LIBRARY_ID && is_library(item->action, item->arg)) {
        item->id = ms_id;
        return item;
    }
    return backup(arg, column, item);
}

static int open_library(int action, int arg)
{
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
    return sctrlKernelLoadExecVSHMs2(path, &p);
}

/* GCLite 1.5, utils.c and categories_lite.h */
#define MAKE_CALL(a, f) _sw(0x0C000000 | (((u32)(f) >> 2)  & 0x03ffffff), a);
#define MAKE_JUMP(a, f) _sw(0x08000000 | (((u32)(f) & 0x0ffffffc) >> 2), a);
#define MAKE_STUB(a, f) {u32 addr = a; _sw(0x08000000 | (((u32)(f) & 0x0ffffffc) >> 2), addr); _sw(0, addr+4); }
#define U_EXTRACT_CALL(x) ((((u32)_lw((u32)x)) & ~0x0C000000) << 2)
static void *redir2stub(u32 address, void *stub, void *redir)
{
    _sw(_lw(address), (u32)stub);
    _sw(_lw(address + 4), (u32)stub + 4);
    MAKE_JUMP((u32)stub + 8, address + 8);
    MAKE_STUB(address, redir);
    return stub;
}

static void *redir_call(u32 address, void *func)
{
    void *f = (void *)U_EXTRACT_CALL(address);
    MAKE_CALL(address, func);
    return f;
}

/* GCLite gcpatches.c, 6.60 column. Decline an incompatible or already
 * redirected entry. Only the VSH and its presentation framework are used. */
enum { VSH_ADD = 0x22648, VSH_EXECUTE = 0x16A70, VSH_BACKUP = 0x22598, PAF_TEXT = 0x3C5EC };

static int usable(const SceModule2 *m, u32 offset)
{
    if (m->text_size < offset + 8 || (m->text_addr & 3)) return 0;
    for (u32 i = 0; i < 8; i += 4) {
        u32 word = _lw(m->text_addr + offset + i);
        u32 op = word >> 26;
        if ((op >= 1 && op <= 7) || (op >= 20 && op <= 23) ||
            (!op && ((word & 63) == 8 || (word & 63) == 9))) return 0;
    }
    return _lw(m->text_addr + offset) != 0;
}

static int on_start(SceModule2 *m)
{
    u32 base = m->text_addr;
    if (!lookup && same(m->modname, "scePaf_Module") && usable(m, PAF_TEXT)) {
        lookup = redir2stub(base + PAF_TEXT, paf_get_text_stub, title);
        ClearCaches();
    } else if (!add && same(m->modname, "vsh_module") &&
               usable(m, VSH_ADD) && usable(m, VSH_EXECUTE) &&
               (_lw(base + VSH_BACKUP) >> 26) == 3) {
        u32 target = U_EXTRACT_CALL(base + VSH_BACKUP);
        if (target >= base && target - base < m->text_size) {
            backup = redir_call(base + VSH_BACKUP, restore);
            execute = redir2stub(base + VSH_EXECUTE, execute_action_stub, open_library);
            add = redir2stub(base + VSH_ADD, add_vsh_item_stub, add_library);
            ClearCaches();
        }
    }
    return previous ? previous(m) : 0;
}

int module_start(SceSize size, void *arg)
{
    (void)size;
    (void)arg;
    if (!supported(sceKernelDevkitVersion(), kuKernelGetModel())) return 1;
    previous = sctrlHENSetStartModuleHandler(on_start);
    return 0;
}
