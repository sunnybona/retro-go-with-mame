#include <rg_system.h>
#include <rg_gui.h>

#include "pal.h"

void app_main(void)
{
    rg_app_t *app = rg_system_init(&(const rg_config_t){
        .sampleRate = 22050,
        .frameRate = 30,
        .storageRequired = true,
        .romRequired = false,
        .mallocAlwaysInternal = 1,
    });

    RG_LOGI("pal-go starting, configNs=%s", app->configNs);

    pal_main();

    RG_PANIC("Never reached");
}
