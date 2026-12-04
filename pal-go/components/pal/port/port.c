/* Platform glue required by SDLPAL: UTIL_Platform_* hooks. */
#include "common.h"
#include "util.h"
#include "palcfg.h"

#include <rg_system.h>

INT UTIL_Platform_Init(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    gConfig.fFullScreen = TRUE;
    gConfig.dwScreenWidth = PAL_DEFAULT_WINDOW_WIDTH;
    gConfig.dwScreenHeight = PAL_DEFAULT_WINDOW_HEIGHT;
    gConfig.iSampleRate = 22050;
    gConfig.iAudioChannels = 2;
    gConfig.dwAudioBufferSize = 512;

    /* OPL2 software synth gives 仙剑's XMIDI/RIX music without extra hardware.
       pal-go tuning: DO NOT raise iOPLSampleRate above the output rate — the
       emulator cost scales linearly with it, and any mismatch also drags in a
       per-channel resampler. 22050 == iSampleRate skips resampling entirely. */
    gConfig.eOPLCore = OPLCORE_DBINT;
    gConfig.eOPLChip = OPLCHIP_OPL2;
    gConfig.fUseSurroundOPL = FALSE;
    gConfig.iOPLSampleRate = 22050;
    gConfig.iMusicVolume = 70;
    gConfig.iSoundVolume = 100;
    gConfig.iResampleQuality = 1;

    RG_LOGI("SDLPAL platform init: %dx%d @%dHz", gConfig.dwScreenWidth, gConfig.dwScreenHeight, gConfig.iSampleRate);
    return 0;
}

VOID UTIL_Platform_Quit(VOID)
{
}

BOOL UTIL_GetScreenSize(DWORD *pdwScreenWidth, DWORD *pdwScreenHeight)
{
    if (pdwScreenWidth)
        *pdwScreenWidth = PAL_DEFAULT_WINDOW_WIDTH;
    if (pdwScreenHeight)
        *pdwScreenHeight = PAL_DEFAULT_WINDOW_HEIGHT;
    return TRUE;
}

BOOL UTIL_IsAbsolutePath(LPCSTR lpszFileName)
{
    return lpszFileName && (lpszFileName[0] == '/');
}
