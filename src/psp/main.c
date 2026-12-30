#include <pspuser.h>
#include <pspctrl.h>
#include <pspiofilemgr.h>

#include "psplibrary/core.h"
#include "psplibrary/demo.h"
#include "psplibrary/storage.h"
#include "psplibrary/ui.h"
#include "../tracker/import.h"

PSP_MODULE_INFO("PSP Library", 0, 1, 5);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);

static int exit_callback(int arg1, int arg2, void *common)
{
    (void)arg1;
    (void)arg2;
    (void)common;
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    sceKernelRegisterExitCallback(sceKernelCreateCallback("Exit Callback", exit_callback, NULL));
    sceKernelSleepThreadCB();
    return 0;
}

static int callback_setup(void)
{
    int thread = sceKernelCreateThread("Update Callback Thread", callback_thread,
                                       0x11, 0xFA0, 0, NULL);
    if (thread >= 0) sceKernelStartThread(thread, 0, NULL);
    return thread;
}

static pspl_library_t g_library;

static int load_library(const char *path, const char *backup)
{
    return pspl_storage_load(path, &g_library) == 0 || pspl_storage_load(backup, &g_library) == 0;
}

int main(void)
{
    const char *path = DATA_DIR "library.db";
    int demo_mode = 0;

    callback_setup();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
    sceIoMkdir("ms0:/PSP/SAVEDATA/PSPLIBRARY", 0777);

    pspl_library_init(&g_library);
    if (pspl_storage_exists(DATA_DIR "test100.flag")) {
        path = DATA_DIR "test100.db";
        demo_mode = 2;
        if (!load_library(path, DATA_DIR "test100.db.bak")) {
            pspl_demo_populate_large(&g_library, pspl_library_now());
            pspl_storage_save(path, &g_library);
        }
    } else if (!import_inbox(&g_library)) {
        path = DATA_DIR "demo.db";
        demo_mode = 1;
        if (!load_library(path, DATA_DIR "demo.db.bak")) {
            pspl_demo_populate(&g_library, pspl_library_now());
            pspl_storage_save(path, &g_library);
        }
    }

    if (!demo_mode) apply_rom_catalog(&g_library, DATA_DIR "roms.tsv");
    pspl_ui_run(&g_library, path, demo_mode);
    pspl_library_free(&g_library);
    sceKernelExitGame();
    return 0;
}
