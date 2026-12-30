/* Emulator only. The test runner supplies isolated synthetic media instead
 * of InitForKernel. Never package this program with the Street build. */
#include <pspuser.h>
#include "capture.h"

PSP_MODULE_INFO("PSPLCaptureTest", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);

static int finish(SceSize size, void *arg)
{
    (void)size;
    sceKernelDelayThread(*(unsigned *)arg * 1000000U);
    capture_stop();
    return 0;
}

static int exercise(int platform, int disc, unsigned seconds)
{
    tracker_source s = {platform, disc, "ms0:/testmedia/PSP_GAME"};
    int status;
    SceUID timer;
    if (disc == 2) {
        tracker_source frog = {platform, 0, "ms0:/PSP/GAME/Gameboy Advance/EBOOT.PBP"};
        s = frog;
    } else if (disc == 3) {
        tracker_source retro = {platform, 0, "ms0:/PSP/GAME/RetroArch/CORES/gambatte_libretro.PBP"};
        s = retro;
    } else if (!disc) {
        tracker_source pops = {platform, 0, "ms0:/testmedia/EBOOT.PBP"};
        s = pops;
    }
    if (capture_prepare() < 0) return -1;
    timer = sceKernelCreateThread("stopTest", finish, 0x25, 4096, PSP_THREAD_ATTR_USER, NULL);
    if (timer < 0 || sceKernelStartThread(timer, sizeof(seconds), &seconds) < 0) {
        if (timer >= 0) sceKernelDeleteThread(timer);
        capture_dispose();
        return -1;
    }
    status = capture_run(&s);
    sceKernelWaitThreadEnd(timer, NULL);
    sceKernelDeleteThread(timer);
    capture_dispose();
    return status;
}

int main(void)
{
    SceIoStat st;
    int ok;
    if (sceIoGetstat("ms0:/testmedia/late.flag", &st) == 0)
        ok = exercise(PSPL_PLATFORM_PSP, 2, 49) == 0;
    else if (sceIoGetstat("ms0:/testmedia/frog.flag", &st) == 0)
        ok = exercise(PSPL_PLATFORM_PSP, 2, 26) == 0;
    else if (sceIoGetstat("ms0:/testmedia/retro.flag", &st) == 0)
        ok = exercise(PSPL_PLATFORM_PSP, 3, 37) == 0;
    else
        ok = sceIoGetstat("ms0:/testmedia/fixture.flag", &st) == 0 &&
             exercise(PSPL_PLATFORM_PSP, 1, 15) == 0 && exercise(PSPL_PLATFORM_PS1, 0, 69) == 0;
    if (ok) {
        SceUID done = sceIoOpen("ms0:/testmedia/finished", PSP_O_WRONLY | PSP_O_CREAT, 0666);
        if (done >= 0) sceIoClose(done);
    }
    sceKernelSleepThread();
    return 0;
}
