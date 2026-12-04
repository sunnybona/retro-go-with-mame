/* SDL 1.2 events/keys on top of retro-go's GPIO gamepad. */
#include <rg_system.h>
#include <rg_input.h>
#include <rg_gui.h>

#include <string.h>
#include <stdbool.h>

#include "SDL.h"

#define KEY_COUNT 512

/* Long-press MENU / OPTION to bring up Retro-Go's own menus. */
#define SYSTEM_MENU_HOLD_US 500000

static Uint8 g_keys[KEY_COUNT];
static SDL_Event g_queue[16];
static int g_qhead, g_qtail;
static int g_mod = KMOD_NONE;

/* Retro-Go button -> SDLPAL key. Mirrors the upstream libretro port mapping. */
static const struct
{
    rg_key_t rg;
    int      sym;
} g_mapping[] = {
    {RG_KEY_UP,     SDLK_UP},
    {RG_KEY_DOWN,   SDLK_DOWN},
    {RG_KEY_LEFT,   SDLK_LEFT},
    {RG_KEY_RIGHT,  SDLK_RIGHT},
    {RG_KEY_A,      SDLK_RETURN},   /* confirm / search / talk */
    {RG_KEY_B,      SDLK_ESCAPE},   /* menu / cancel */
    {RG_KEY_START,  SDLK_a},        /* auto battle */
    {RG_KEY_SELECT, SDLK_s},        /* status */
    {RG_KEY_MENU,   SDLK_q},        /* flee (battle) */
    {RG_KEY_OPTION, SDLK_r},        /* repeat (battle) */
};

static void push_event(const SDL_Event *ev)
{
    int next = (g_qhead + 1) % (int)(sizeof(g_queue) / sizeof(g_queue[0]));
    if (next == g_qtail)
        return; /* queue full, drop oldest behaviour not needed here */
    g_queue[g_qhead] = *ev;
    g_qhead = next;
}

static void set_key(int sym, int pressed)
{
    if (sym <= 0 || sym >= KEY_COUNT)
        return;
    if (g_keys[sym] == (Uint8)pressed)
        return;
    g_keys[sym] = (Uint8)pressed;

    SDL_Event ev = {0};
    ev.type = pressed ? SDL_KEYDOWN : SDL_KEYUP;
    ev.key.state = pressed ? SDL_PRESSED : SDL_RELEASED;
    ev.key.keysym.sym = sym;
    ev.key.keysym.scancode = sym;
    ev.key.keysym.mod = g_mod;
    ev.key.keysym.unicode = (sym < 128) ? (Uint16)sym : 0;
    push_event(&ev);
}

static void tap_key(int sym)
{
    set_key(sym, 1);
    set_key(sym, 0);
}

static void open_system_menu(bool options)
{
    for (int i = 0; i < KEY_COUNT; ++i) g_keys[i] = 0;
    g_qhead = g_qtail = 0;
    if (options)
        rg_gui_options_menu();
    else
        rg_gui_game_menu();
    for (int i = 0; i < KEY_COUNT; ++i) g_keys[i] = 0;
    g_qhead = g_qtail = 0;
}

void SDL_PumpEvents(void)
{
    static bool     menu_held = false, option_held = false;
    static bool     menu_long = false, option_long = false;
    static int64_t  menu_time = 0,   option_time = 0;
    static uint32_t suppressed = 0;

    uint32_t pad = rg_input_read_gamepad();
    int64_t  now = rg_system_timer();

    /* Ignore bits still held after a menu was opened or closed. */
    suppressed &= pad;
    uint32_t active = pad & ~suppressed;

    /*
     * MENU / OPTION are deferred until release, so a long hold can open
     * Retro-Go's menus without also leaking a keypress into the game.
     */
    if (active & RG_KEY_MENU)
    {
        if (!menu_held)
        {
            menu_held = true;
            menu_long = false;
            menu_time = now;
        }
        else if (!menu_long && now - menu_time >= SYSTEM_MENU_HOLD_US)
        {
            menu_long = true;
            open_system_menu(false);
            suppressed = rg_input_read_gamepad();
            return;
        }
    }
    else if (menu_held)
    {
        menu_held = false;
        if (!menu_long)
            tap_key(SDLK_q);
        menu_long = false;
    }

    if (active & RG_KEY_OPTION)
    {
        if (!option_held)
        {
            option_held = true;
            option_long = false;
            option_time = now;
        }
        else if (!option_long && now - option_time >= SYSTEM_MENU_HOLD_US)
        {
            option_long = true;
            open_system_menu(true);
            suppressed = rg_input_read_gamepad();
            return;
        }
    }
    else if (option_held)
    {
        option_held = false;
        if (!option_long)
            tap_key(SDLK_r);
        option_long = false;
    }

    /* MENU / OPTION are emitted on release by tap_key() above. */
    for (size_t i = 0; i < sizeof(g_mapping) / sizeof(g_mapping[0]); ++i)
    {
        if (g_mapping[i].rg == RG_KEY_MENU || g_mapping[i].rg == RG_KEY_OPTION)
            continue;
        set_key(g_mapping[i].sym, (active & g_mapping[i].rg) ? 1 : 0);
    }
}

int SDL_PollEvent(SDL_Event *event)
{
    SDL_PumpEvents();
    if (g_qtail == g_qhead)
    {
        if (event)
            memset(event, 0, sizeof(*event));
        return 0;
    }
    if (event)
        *event = g_queue[g_qtail];
    g_qtail = (g_qtail + 1) % (int)(sizeof(g_queue) / sizeof(g_queue[0]));
    return 1;
}

int SDL_PushEvent(SDL_Event *event)
{
    if (!event)
        return -1;
    push_event(event);
    return 0;
}

Uint8 *SDL_GetKeyState(int *numkeys)
{
    SDL_PumpEvents();
    if (numkeys)
        *numkeys = KEY_COUNT;
    return g_keys;
}

int SDL_GetScancodeFromKey(int key)
{
    return key;
}

int SDL_GetModState(void)
{
    return g_mod;
}

void SDL_SetModState(int modstate)
{
    g_mod = modstate;
}

void SDL_PrivateKeyboard(int state, SDL_keysym *keysym)
{
    if (keysym)
        set_key(keysym->sym ? keysym->sym : keysym->scancode, state == SDL_PRESSED);
}

void SDL_QuitEvent_Push(void)
{
    SDL_Event ev = {0};
    ev.type = SDL_QUIT;
    push_event(&ev);
}
