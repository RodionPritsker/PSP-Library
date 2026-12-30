/* GPL-3.0-or-later. Run the actual PSP Library VSH callbacks with mock I/O. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../xmb/menu.h"
typedef uint32_t u32;
typedef struct { int st_size; } SceIoStat;
struct SceKernelLoadExecVSHParam {
    unsigned size, args;
    void *argp;
    const char *key;
    u32 vshmain_args_size;
    void *vshmain_args;
};
static int direct, normal, loads, folder;
static int sceIoGetstat(const char *p, SceIoStat *st)
{
    st->st_size = 4096;
    if (same(p, "ms0:/seplugins/psplxmb-folder.flag")) return folder ? 0 : -1;
    return ((same(p, LIBRARY_PATH) && direct) || (same(p, STANDARD_PATH) && normal)) ? 0 : -1;
}
static int sctrlKernelLoadExecVSHMs2(const char *file, struct SceKernelLoadExecVSHParam *p)
{
    assert(p->size == sizeof(*p) && p->args == strlen(file) + 1);
    assert(same(p->key, "game") && p->argp == file);
    assert(same(file, direct ? LIBRARY_PATH : STANDARD_PATH));
    const u32 *ret = p->vshmain_args;
    assert(ret && p->vshmain_args_size == 1024);
    assert(ret[0] == 1024 && ret[1] == 0x20 && ret[16] == 1);
    for (unsigned i = 2; i < 256; ++i)
        if (i != 16) assert(ret[i] == 0);
    loads++;
    return 0;
}
#include "../xmb/launcher.h"
static int tid = 9;
static int sceKernelGetThreadId(void) { return tid; }
#include "../xmb/texture.h"

/* Stand-in named loader with a nested texture and a second PSP thread. */
static unsigned char ordinary[128] = { 'M','I','G','.' };
static void *last_data;
static unsigned last_size;
static int sink(void *image, void *data, unsigned len)
{
    assert(!image);
    last_data = data;
    last_size = len;
    return 17;
}
static void *request(void **out,void *view,const char *name)
{
    assert(!out && !view);
    if (same(name,"ET")) {
        texture(NULL,NULL,"BI");
        assert(last_data == ordinary);
        tid = 11;
        decode(NULL,ordinary,sizeof(ordinary));
        assert(last_data == ordinary);
        tid = 9;
    }
    assert(decode(NULL,ordinary,sizeof(ordinary)) == 17);
    return last_data;
}
static void test_icons(void)
{
    static const char *names[] = {"ET","FC","FL"};
    get_texture = request;
    open_gim = sink;
    use_grid = 1;
    build_icons();
    for (int i=0;i<PLANES;++i) {
        uint32_t *p = icons[i].data;
        assert(p[0]==0x2e47494d && p[5]+16==icons[i].bytes);
        assert(p[13]+48+1104==icons[i].bytes);
        assert(texture(NULL,NULL,names[i])==p && last_size==icons[i].bytes);
        assert(!texture_thread && texture_layer == -1);
    }
    assert(texture(NULL,NULL,"ET2")==ordinary && texture(NULL,NULL,"EK")==ordinary);
    assert(decode(NULL,NULL,0)==17 && !last_data);
    use_grid=0;
    assert(texture(NULL,NULL,"ET")==ordinary);
}

static MenuItem items[4];
static int n, hidden, columns[4];
static int forward(void *ctx, int column, MenuItem *m)
{
    assert(ctx && n < 4);
    columns[n] = column - hidden;
    items[n] = *m;
    return n++;
}
static const unsigned short *native_text(void *ctx, const char *name)
{
    assert(!ctx && same(name,"msgshare_ms"));
    return NULL;
}
static int native(int act, int arg)
{
    assert(act == 15 && arg == 2);
    return 123;
}
static MenuItem *old_backup(u32 x, int col, MenuItem *m)
{
    assert(!x && col == 5 && m->id == 10);
    return m;
}

int main(void)
{
    MenuItem ms = {0};
    int context[4];
    const char *want = "PSP Library";
    assert(supported(0x06060010,10) && !supported(0x06060110,10));
    assert(call_target(0x08903ce8, 0x0c000000 | (0x08902648 >> 2)) == 0x08902648);
    assert(!call_target(0x08903ce8, 0x08000000));
    assert(game_route(0x08902648,0x08902648,0));
    assert(game_route(0x08902648,0x08b03100,0x88b08640));
    assert(!game_route(0x08902648,0x08b03100,0x88c08640));
    assert(!game_route(0x08902648,0,0));
    ms.id = 10;
    ms.relocate = 7;
    ms.context = 0x1234;
    ms.subtitle = 0x4321;
    ms.device = 0;
    ms.memstick = 1;
    ms.action = 15;
    ms.arg = 2;
    strcpy(ms.text, "msgshare_ms");
    memcpy(ms.image, "ICON", 4);
    add = forward;
    execute = native;
    backup = old_backup;
    assert(add_library(context,5,&ms) == 0 && n == 1);
    lookup = native_text;
    assert(add_library(context,5,&ms) == 1 && n == 2);
    normal = 1;
    assert(add_library(context,4,&ms) == 2 && n == 3);
    for (hidden = 0; hidden <= 3; hidden++) {
        folder = (hidden == 1);
        n = 0;
        assert(add_library(&context[hidden],5,&ms) == 1);
        assert(n == 2 && columns[0] == 5-hidden && columns[1] == columns[0]);
        assert(items[0].id == LIBRARY_ID && items[0].relocate == 6);
        assert(!items[0].context && !items[0].subtitle && items[0].device == UINT32_MAX);
        assert(items[0].sound && !items[0].memstick && !items[0].umd);
        assert(same(items[0].image, folder ? "EK" : "ET"));
        assert(same(items[0].shadow, folder ? "EO" : "FC"));
        assert(same(items[0].glow, folder ? "ES" : "FL"));
        assert(!memcmp(&items[1],&ms,sizeof(ms)));
        assert(add_library(&context[hidden],5,&ms) == 2 && n == 3 && items[2].id == 10);
    }
    test_icons();
    const unsigned short *label = title(NULL,items[0].text);
    for (unsigned i=0; i<=strlen(want); i++) assert(label[i] == (unsigned short)want[i]);
    assert(!title(NULL,ms.text));
    assert(!open_library(items[0].action,items[0].arg) && loads == 1);
    direct = 1;
    normal = 0;
    assert(!open_library(items[0].action,items[0].arg) && loads == 2);
    assert(open_library(ms.action,ms.arg) == 123);
    /* The menu can recycle a row when closing Saved Data or the game list.
       Exercise the same shortcut repeatedly, including stale device fields. */
    MenuItem expected = items[0];
    for (int pass = 0; pass < 128; ++pass) {
        MenuItem *row = &items[0];
        if (pass) {
            row->id = ms.id;
            row->device = ms.device;
            row->subtitle = ms.subtitle;
            row->memstick = 1;
        }
        assert(restore(0,2,row) == row);
        assert(row->id == LIBRARY_ID && row->subtitle == 0 && row->device == UINT32_MAX);
        assert(!memcmp(row,&expected,sizeof(expected)));
        assert(restore(0,5,&ms) == &ms && !memcmp(&items[1],&ms,sizeof(ms)));
    }
    direct = 0;
    assert(!open_library(15,LIBRARY_ACTION) && loads == 2);
    puts("XMB VSH return parameters for both launch paths, GIM isolation, 128 menu restores, columns 5/4/3/2, focus, re-add, fallback and native action OK");
    return 0;
}
