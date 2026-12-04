/* SDL 1.2 audio on top of retro-go's rg_audio (I2S + MAX98357). */
#include <rg_system.h>
#include <rg_audio.h>

#include <stdlib.h>
#include <string.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/idf_additions.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_timer.h>

#include "SDL.h"

static SDL_AudioSpec g_spec;
static bool g_open = false;
static bool g_paused = true;
static TaskHandle_t g_task = NULL;
static int16_t *g_mixbuf = NULL;
static int g_mixframes = 0;

/* pal-go: real lock. The engine calls AUDIO_Lock() around music/sound changes
   and the callback mutates the same structs, so a no-op lock let the mixer read
   half-written state (and share the FILE* with the game task). Recursive so
   nested AUDIO_Lock() calls from inside the callback stay legal. */
static SemaphoreHandle_t g_lock = NULL;
static volatile unsigned g_cb_count = 0;
/* Set to the tick when the mixer enters the engine callback, cleared when it
   returns. If it stays set too long the mixer is wedged: every later
   SDL_LockAudio() would hang the game thread forever and freeze the picture,
   so we reboot instead (the log line says why). */
static volatile uint32_t g_cb_enter = 0;

static void audio_watchdog(void *arg)
{
    (void)arg;
    while (1)
    {
        rg_task_delay(500);
        uint32_t entered = g_cb_enter;
        if (entered != 0 && (uint32_t)(SDL_GetTicks() - entered) > 3000)
        {
            RG_LOGE("[AUDIO] mixer callback stuck %u ms (cb=%u), restarting",
                    (unsigned)(SDL_GetTicks() - entered), g_cb_count);
            rg_task_delay(100);
            esp_restart();
        }
    }
}

static void audio_report(void)
{
    static uint32_t next = 0;
    uint32_t now = (uint32_t)SDL_GetTicks();
    if ((int32_t)(now - next) < 0)
        return;
    next = now + 5000;
    RG_LOGI("[AUDIO] cb=%u  int=%u/%u  psram=%u/%u  stack=%u",
            g_cb_count,
            (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
            (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
            (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
            (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
            (unsigned)uxTaskGetStackHighWaterMark(NULL));
}

static void audio_task(void *arg)
{
    (void)arg;
    while (g_open)
    {
        if (g_paused || !g_spec.callback || !g_mixbuf)
        {
            rg_task_delay(10);
            continue;
        }

        /* The engine fills an interleaved S16 stereo buffer. Held under the
           audio lock so AUDIO_PlayMusic() cannot swap state mid-buffer. */
        if (xSemaphoreTakeRecursive(g_lock, portMAX_DELAY) == pdTRUE)
        {
            if (g_open && !g_paused && g_spec.callback && g_mixbuf)
            {
                g_cb_enter = SDL_GetTicks();
                g_spec.callback(g_spec.userdata, (Uint8 *)g_mixbuf, g_mixframes * 2 * (int)sizeof(int16_t));
                g_cb_enter = 0;
                g_cb_count++;
            }
            xSemaphoreGiveRecursive(g_lock);
        }

        /* Convert to rg_audio frames (left/right pairs are identical layout). */
        rg_audio_submit((const rg_audio_frame_t *)g_mixbuf, (size_t)g_mixframes);
        audio_report();
    }
    g_task = NULL;
    vTaskDelete(NULL);
}

int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained)
{
    if (!desired)
        return -1;

    g_spec = *desired;
    if (g_spec.channels != 2)
        g_spec.channels = 2;
    if (!g_spec.samples)
        g_spec.samples = 512;
    g_spec.size = g_spec.samples * g_spec.channels * (int)sizeof(int16_t);

    if (obtained)
        *obtained = g_spec;

    g_mixframes = g_spec.samples;
    g_mixbuf = (int16_t *)calloc(1, g_spec.size);
    if (!g_mixbuf)
    {
        SDL_SetError("audio buffer alloc failed");
        return -1;
    }

    if (!g_lock)
        g_lock = xSemaphoreCreateRecursiveMutex();
    if (!g_lock)
    {
        free(g_mixbuf);
        g_mixbuf = NULL;
        SDL_SetError("audio lock create failed");
        return -1;
    }

    g_open = true;
    g_paused = false;
    /* Stack in PSRAM: SDLPAL's OPL/RIX mixer needs far more than a few KB. */
    if (xTaskCreatePinnedToCoreWithCaps(audio_task, "pal_audio", 32768, NULL, 7, &g_task, 1, MALLOC_CAP_SPIRAM) != pdPASS)
    {
        g_open = false;
        free(g_mixbuf);
        g_mixbuf = NULL;
        SDL_SetError("audio task create failed");
        return -1;
    }

    RG_LOGI("SDL audio open: %d Hz, %d ch, %d samples", g_spec.freq, g_spec.channels, g_spec.samples);

    static bool wdt_started = false;
    if (!wdt_started && xTaskCreatePinnedToCore(audio_watchdog, "pal_awdt", 3072, NULL, 1, NULL, 0) == pdPASS)
        wdt_started = true;

    return 0;
}

void SDL_CloseAudio(void)
{
    g_open = false;
    g_paused = true;
    rg_task_delay(30);
    /* Take the lock so the callback is not inside g_mixbuf when it goes away. */
    if (g_lock)
        xSemaphoreTakeRecursive(g_lock, portMAX_DELAY);
    if (g_mixbuf)
    {
        free(g_mixbuf);
        g_mixbuf = NULL;
    }
    if (g_lock)
        xSemaphoreGiveRecursive(g_lock);
}

void SDL_PauseAudio(int pause_on)
{
    g_paused = pause_on ? true : false;
}

void SDL_LockAudio(void)
{
    if (g_lock)
        xSemaphoreTakeRecursive(g_lock, portMAX_DELAY);
}

void SDL_UnlockAudio(void)
{
    if (g_lock)
        xSemaphoreGiveRecursive(g_lock);
}

int SDL_BuildAudioCVT(SDL_AudioCVT *cvt, Uint16 src_format, Uint8 src_channels, int src_rate,
                      Uint16 dst_format, Uint8 dst_channels, int dst_rate)
{
    if (!cvt)
        return -1;

    memset(cvt, 0, sizeof(*cvt));

    if (src_format == dst_format && src_channels == dst_channels && src_rate == dst_rate)
    {
        cvt->needed = 0;
        return 0;
    }

    /* Only S16 stereo <-> S16 stereo rate change is handled (nearest neighbour). */
    if (src_format == dst_format && src_channels == dst_channels)
    {
        cvt->needed = 1;
        cvt->len_mult = 2;
        cvt->rate_incr = (double)dst_rate / (double)src_rate;
        cvt->len_ratio = cvt->rate_incr;
        return 1;
    }

    cvt->needed = 0;
    RG_LOGW("Unsupported audio conversion requested");
    return 0;
}

int SDL_ConvertAudio(SDL_AudioCVT *cvt)
{
    if (!cvt || !cvt->needed || !cvt->buf)
        return 0;

    int src_frames = cvt->len / (2 * (int)sizeof(int16_t));
    int dst_frames = (int)(src_frames * cvt->len_ratio);
    int16_t *src = (int16_t *)cvt->buf;
    int16_t *dst = (int16_t *)malloc(dst_frames * 2 * sizeof(int16_t));
    if (!dst)
        return -1;

    for (int i = 0; i < dst_frames; ++i)
    {
        int s = (int)(i / cvt->len_ratio);
        if (s >= src_frames)
            s = src_frames - 1;
        dst[i * 2 + 0] = src[s * 2 + 0];
        dst[i * 2 + 1] = src[s * 2 + 1];
    }

    memcpy(cvt->buf, dst, dst_frames * 2 * sizeof(int16_t));
    cvt->len_cvt = dst_frames * 2 * (int)sizeof(int16_t);
    free(dst);
    return 0;
}
