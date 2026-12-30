/* PSP Street, PRO-C 6.60. Loaded by GAME or POPS, never required in VSH. */
#include <pspkernel.h>
#include <pspinit.h>
#include <string.h>
#include "capture.h"

PSP_MODULE_INFO("PSPLibraryTracker", 0x1000, 1, 0);

static tracker_source source;
static SceUID worker = -1;

static int run(SceSize size, void *arg)
{
    (void)size;
    (void)arg;
    return capture_run(&source);
}

int module_start(SceSize size, void *arg)
{
    int key = sceKernelInitKeyConfig();
    int api = sceKernelInitApitype();
    const char *path = sceKernelInitFileName();
    (void)size;
    (void)arg;
    source.platform = launch_platform(key, api, path);
    if (!source.platform) return 1;
    source.disc = source.platform == PSPL_PLATFORM_PSP &&
                  ((path && !strncmp(path, "disc0:/", 7)) ||
                   (api != 0x141 && api != 0x116 && api != 0x118));
    if (source.disc) path = "disc0:/PSP_GAME";
    else if (!path || strncmp(path, "ms0:/", 5) != 0 ||
             strstr(path, "/PSPLIBRARY/") || strlen(path) >= sizeof(source.path)) return 1;
    /* Copy Init's path before returning control to the game. */
    memcpy(source.path, path, strlen(path) + 1);
    if (capture_prepare() < 0) return 1;
    worker = sceKernelCreateThread("PSPLibTime", run, 0x40, 0x3000, 0, NULL);
    if (worker < 0 || sceKernelStartThread(worker, 0, NULL) < 0) {
        if (worker >= 0) sceKernelDeleteThread(worker);
        capture_dispose();
        worker = -1;
        return 1;
    }
    return 0;
}

int module_stop(SceSize size, void *arg)
{
    SceUInt timeout = 2000000;
    (void)size;
    (void)arg;
    if (worker < 0) return 0;
    capture_stop();
    /* Never unload code under an in-flight file operation. */
    if (sceKernelWaitThreadEnd(worker, &timeout) < 0) return -1;
    if (sceKernelDeleteThread(worker) < 0) return -1;
    capture_dispose();
    worker = -1;
    return 0;
}
