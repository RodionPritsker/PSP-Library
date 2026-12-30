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

PSP_MODULE_INFO("PSPLibraryXMB", 0x0807, 1, 31);

extern int sctrlKernelLoadExecVSHMs2(const char *, struct SceKernelLoadExecVSHParam *);
extern void ClearCaches(void);
extern void execute_action_stub(void), paf_get_text_stub(void);
static STMOD_HANDLER previous;
#include "launcher.h"
#include "texture.h"
extern void texture_stub(void), open_gim_stub(void);

/* GCLite 1.5, utils.c and categories_lite.h */
#define MAKE_CALL(a, f) _sw(0x0C000000 | (((u32)(f) >> 2)  & 0x03ffffff), a);
#define MAKE_JUMP(a, f) _sw(0x08000000 | (((u32)(f) & 0x0ffffffc) >> 2), a);
#define MAKE_STUB(a, f) {u32 addr = a; _sw(0x08000000 | (((u32)(f) & 0x0ffffffc) >> 2), addr); _sw(0, addr+4); }
#define U_EXTRACT_CALL(x) call_target((x), _lw(x))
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
enum { VSH_ADD = 0x22648, VSH_GAME = 0x23CE8, VSH_EXECUTE = 0x16A70,
       VSH_BACKUP = 0x22598, PAF_TEXT = 0x3C5EC };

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

/* PSP 6.60 export names from PSPLibDoc. Skip unrecognised or already
   redirected entries; the theme's original grid remains available. */
static int icon_export(SceModule2 *m, u32 addr)
{
    if (!addr || addr < m->text_addr || (addr & 3) ||
        addr - m->text_addr >= m->text_size || !usable(m, addr - m->text_addr))
        return 0;
    return (_lw(addr) & 0xffff8000u) == 0x27bd8000u;
}

static void install_icon(SceModule2 *m)
{
    u32 gim, tex;
    if (!use_grid) return;
    gim = sctrlHENFindFunction(m->modname,"scePaf",0x777e5ac9);
    tex = sctrlHENFindFunction(m->modname,"scePaf",0x23a245c3);
    if (!icon_export(m,gim)) return;
    build_icons();
    open_gim = redir2stub(gim,open_gim_stub,decode);
    if (tex != gim && icon_export(m,tex))
        get_texture = redir2stub(tex,texture_stub,texture);
}

static int on_start(SceModule2 *m)
{
    u32 base = m->text_addr;
    int vsh = !add && same(m->modname, "vsh_module") &&
        m->text_size >= VSH_GAME + 8 && !(base & 3);
    /* Observe the stock Game call before chaining. XMBIH 1.8 installs
       its own column remapping during previous(). Keep that destination,
       leaving its shared AddVshItem and the other media calls untouched. */
    u32 site = base + VSH_GAME;
    int stock = vsh && U_EXTRACT_CALL(site) == base + VSH_ADD &&
        _lw(base + VSH_ADD) == 0x27bdffc0;
    int result = previous ? previous(m) : 0;
    if (!lookup && same(m->modname, "scePaf_Module") && usable(m, PAF_TEXT)) {
        lookup = redir2stub(base + PAF_TEXT, paf_get_text_stub, title);
        install_icon(m);
        ClearCaches();
    } else if (stock && lookup && usable(m, VSH_EXECUTE) &&
               game_route(base + VSH_ADD, U_EXTRACT_CALL(site), (u32)previous)) {
        u32 target = U_EXTRACT_CALL(base + VSH_BACKUP);
        if (target >= base && target - base < m->text_size) {
            backup = redir_call(base + VSH_BACKUP, restore);
            execute = redir2stub(base + VSH_EXECUTE, execute_action_stub, open_library);
            add = redir_call(site, add_library);
            ClearCaches();
        }
    }
    return result;
}

int module_start(SceSize size, void *arg)
{
    (void)size;
    (void)arg;
    if (!supported(sceKernelDevkitVersion(), kuKernelGetModel())) return 1;
    SceIoStat st;
    use_grid = sceIoGetstat(FOLDER_FLAG,&st) < 0 &&
        sceIoGetstat("ms0:/seplugins/psplxmb-theme.flag",&st) < 0 && installed() != NULL;
    previous = sctrlHENSetStartModuleHandler(on_start);
    return 0;
}
