#include <rg_system.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/idf_additions.h>
#include <esp_heap_caps.h>

#include "pal.h"

/* SDLPAL's own entry point (main.c: int main(int argc, char *argv[])). */
extern int main(int argc, char *argv[]);

static void pal_task(void *arg)
{
    (void)arg;
    char *argv[] = {"sdlpal", NULL};

    RG_LOGI("pal-go: entering SDLPAL engine");
    int rc = main(1, argv);
    RG_LOGI("pal-go: engine returned %d", rc);

    rg_system_exit();
    vTaskDelete(NULL);
}

void pal_main(void)
{
    /* The engine needs a deeper stack than the IDF main task provides. */
    /* Stack on internal RAM: PSRAM stacks are much slower for a call-heavy engine.
       Core 0 keeps the engine off the audio mixer's core. */
    xTaskCreatePinnedToCore(pal_task, "sdlpal", 32768, NULL, 5, NULL, 0);

    for (;;)
        rg_task_delay(200);
}
