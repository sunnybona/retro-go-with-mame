/* SDL 1.2 core: init/quit, timer, error, mutex, stdinc glue. */
#include <rg_system.h>

#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <esp_timer.h>

#include "SDL.h"

static Uint32 g_initFlags = 0;
static char g_error[256];

int SDL_Init(Uint32 flags)
{
    g_initFlags |= flags;
    RG_LOGI("SDL_Init(0x%x)", (unsigned)flags);
    return 0;
}

void SDL_Quit(void)
{
    g_initFlags = 0;
}

void SDL_QuitSubSystem(Uint32 flags)
{
    g_initFlags &= ~flags;
}

Uint32 SDL_WasInit(Uint32 flags)
{
    return g_initFlags & flags;
}

const char *SDL_GetError(void)
{
    return g_error[0] ? g_error : "";
}

void SDL_SetError(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vsnprintf(g_error, sizeof(g_error), fmt, args);
    va_end(args);
    RG_LOGE("%s", g_error);
}

void SDL_ClearError(void)
{
    g_error[0] = '\0';
}

Uint32 SDL_GetTicks(void)
{
    return (Uint32)(esp_timer_get_time() / 1000ULL);
}

void SDL_Delay(Uint32 ms)
{
    rg_task_delay(ms);
}

Uint64 SDL_GetPerformanceCounter(void)
{
    return (Uint64)esp_timer_get_time();
}

Uint64 SDL_GetPerformanceFrequency(void)
{
    return 1000000ULL;
}

SDL_mutex *SDL_CreateMutex(void)
{
    SDL_mutex *m = SDL_calloc(1, sizeof(SDL_mutex));
    if (m)
        m->handle = xSemaphoreCreateMutex();
    return m;
}

void SDL_DestroyMutex(SDL_mutex *mutex)
{
    if (mutex)
    {
        if (mutex->handle)
            vSemaphoreDelete((SemaphoreHandle_t)mutex->handle);
        SDL_free(mutex);
    }
}

int SDL_LockMutex(SDL_mutex *mutex)
{
    return mutex && mutex->handle ? (xSemaphoreTake((SemaphoreHandle_t)mutex->handle, portMAX_DELAY) == pdTRUE ? 0 : -1) : -1;
}

int SDL_UnlockMutex(SDL_mutex *mutex)
{
    return mutex && mutex->handle ? (xSemaphoreGive((SemaphoreHandle_t)mutex->handle) == pdTRUE ? 0 : -1) : -1;
}

int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message, void *window)
{
    (void)flags;
    (void)window;
    RG_LOGI("%s: %s", title ? title : "", message ? message : "");
    return 0;
}
