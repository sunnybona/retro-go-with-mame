/* pal_config.h for the retro-go (ESP32-S3 + ST7789) port.
 *
 * Modeled on upstream libretro/pal_config.h: build the engine in "SDL 1.2"
 * mode and let a small local shim (components/pal/sdl12) provide the SDL API
 * on top of retro-go's rg_display / rg_audio / rg_input / rg_storage.
 */
#ifndef PAL_CONFIG_H
#define PAL_CONFIG_H

#if SDL_VERSION_ATLEAST(2, 0, 0)
#error "pal-go builds SDLPAL against the local SDL 1.2 shim, not SDL2/3"
#endif

#define PAL_HAS_OGG         0
#define PAL_HAS_OPUS        0
#define PAL_HAS_MP3         0
#define PAL_HAS_NATIVEMIDI  0
#define PAL_HAS_JOYSTICKS   0
#define PAL_HAS_SDLCD       0
#define PAL_HAS_MOUSE       0
#define PAL_HAS_TOUCH       0
#define PAL_HAS_CONFIG_PAGE 0
#define PAL_HAS_PLATFORM_SPECIFIC_UTILS 1

/* Data lives on the SD card: /roms/sdlpal/ (this is where *.MKF / *.RPG go). */
#define PAL_PREFIX          "/sd/roms/sdlpal/"
#define PAL_SAVE_PREFIX     "/sd/retro-go/saves/sdlpal/"

#define PAL_DEFAULT_WINDOW_WIDTH    320
#define PAL_DEFAULT_WINDOW_HEIGHT   200
#define PAL_VIDEO_INIT_FLAGS        (SDL_SWSURFACE | SDL_FULLSCREEN)
#define PAL_SDL_INIT_FLAGS          (SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_NOPARACHUTE)
#define PAL_FORCE_UPDATE_ON_PALETTE_SET

#define PAL_PLATFORM         "ESP32-S3 / retro-go"
#define PAL_CREDIT           "DynaMight1124 retro-go + SDLPAL"
#define PAL_PORTYEAR         "2026"

#include <ctype.h>

#endif
