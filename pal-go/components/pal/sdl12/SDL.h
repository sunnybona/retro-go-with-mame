/* Minimal SDL 1.2 compatible API for the SDLPAL retro-go port.
 *
 * Only the surface (video), audio, event, timer, mutex and RWops subset that
 * SDLPAL actually uses in its SDL 1.2 code path is implemented.
 * Backend: rg_display (ST7789), rg_audio (I2S + MAX98357), rg_input (GPIO keys).
 */
#ifndef SDL_h_
#define SDL_h_

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------- stdinc */
typedef uint8_t  Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int8_t   Sint8;
typedef int16_t  Sint16;
typedef int32_t  Sint32;
typedef uint64_t Uint64;
typedef int64_t  Sint64;

#define SDL_malloc  malloc
#define SDL_calloc  calloc
#define SDL_realloc realloc
#define SDL_free    free
#define SDL_atoi    atoi
#define SDL_atof    atof
#define SDL_sscanf  sscanf
#define SDL_snprintf snprintf
#define SDL_isspace isspace
#define SDL_strncmp strncmp
#define SDL_strncasecmp strncasecmp
#define SDL_strcasecmp strcasecmp
#define SDL_strrchr strrchr

#define SDL_INLINE   static inline
#define SDLCALL
#ifndef SDL_FORCE_INLINE
#define SDL_FORCE_INLINE __attribute__((always_inline)) static inline
#endif

#define SDL_min(a, b) ((a) < (b) ? (a) : (b))
#define SDL_max(a, b) ((a) > (b) ? (a) : (b))
#define SDL_clamp(x, a, b) ((x) < (a) ? (a) : ((x) > (b) ? (b) : (x)))

/* ---------------------------------------------------------------- version */
#define SDL_MAJOR_VERSION 1
#define SDL_MINOR_VERSION 2
#define SDL_PATCHLEVEL    15
#define SDL_VERSION_ATLEAST(X, Y, Z)                                        \
    (SDL_MAJOR_VERSION >= (X) &&                                            \
     (SDL_MAJOR_VERSION > (X) || SDL_MINOR_VERSION >= (Y)) &&               \
     (SDL_MAJOR_VERSION > (X) || SDL_MINOR_VERSION > (Y) || SDL_PATCHLEVEL > (Z)))

typedef int SDL_bool;
#define SDL_TRUE  1
#define SDL_FALSE 0

/* ---------------------------------------------------------------- init */
#define SDL_INIT_TIMER          0x00000001u
#define SDL_INIT_AUDIO          0x00000010u
#define SDL_INIT_VIDEO          0x00000020u
#define SDL_INIT_CDROM          0x00008000u
#define SDL_INIT_JOYSTICK       0x00000200u
#define SDL_INIT_NOPARACHUTE    0x00100000u
#define SDL_INIT_EVERYTHING     (SDL_INIT_TIMER | SDL_INIT_AUDIO | SDL_INIT_VIDEO | SDL_INIT_JOYSTICK)

/* ---------------------------------------------------------------- endian */
#define SDL_BYTEORDER  1234
#define SDL_LIL_ENDIAN 1234
#define SDL_BIG_ENDIAN 4321

#define SDL_Swap16(x) ((Uint16)((((Uint16)(x) & 0x00FF) << 8) | (((Uint16)(x) & 0xFF00) >> 8)))
#define SDL_Swap32(x) ((Uint32)((((Uint32)(x) & 0x000000FF) << 24) | \
                                (((Uint32)(x) & 0x0000FF00) << 8)  | \
                                (((Uint32)(x) & 0x00FF0000) >> 8)  | \
                                (((Uint32)(x) & 0xFF000000) >> 24)))
#define SDL_SwapLE16(x) (x)
#define SDL_SwapLE32(x) (x)
#define SDL_SwapBE16(x) SDL_Swap16(x)
#define SDL_SwapBE32(x) SDL_Swap32(x)

/* ---------------------------------------------------------------- rwops */
#define RW_SEEK_SET 0
#define RW_SEEK_CUR 1
#define RW_SEEK_END 2

typedef struct SDL_RWops
{
    int (*seek)(struct SDL_RWops *context, int offset, int whence);
    int (*read)(struct SDL_RWops *context, void *ptr, int size, int maxnum);
    int (*write)(struct SDL_RWops *context, const void *ptr, int size, int num);
    int (*close)(struct SDL_RWops *context);
    Uint32 type;
    void *hidden;
} SDL_RWops;

SDL_RWops *SDL_RWFromFile(const char *file, const char *mode);
SDL_RWops *SDL_RWFromConstMem(const void *mem, int size);
int SDL_RWread(SDL_RWops *context, void *ptr, int size, int maxnum);
int SDL_RWseek(SDL_RWops *context, int offset, int whence);
int SDL_RWtell(SDL_RWops *context);
int SDL_RWsize(SDL_RWops *context);
int SDL_RWclose(SDL_RWops *context);
#define SDL_FreeRW(x) do { if (x) (x)->close(x); } while (0)

/* ---------------------------------------------------------------- video */
typedef struct SDL_Rect
{
    Sint16 x, y;
    Uint16 w, h;
} SDL_Rect;

typedef struct SDL_Color
{
    Uint8 r, g, b, unused;
} SDL_Color;

typedef struct SDL_Palette
{
    int         ncolors;
    SDL_Color  *colors;
} SDL_Palette;

typedef struct SDL_PixelFormat
{
    SDL_Palette *palette;
    Uint8        BitsPerPixel;
    Uint8        BytesPerPixel;
    Uint8        Rloss, Gloss, Bloss, Aloss;
    Uint8        Rshift, Gshift, Bshift, Ashift;
    Uint32       Rmask, Gmask, Bmask, Amask;
    Uint32       colorkey;
    Uint8        alpha;
} SDL_PixelFormat;

typedef struct SDL_Surface
{
    Uint32             flags;
    SDL_PixelFormat   *format;
    int                w, h;
    Uint16             pitch;
    void              *pixels;
    int                offset;
    void              *hwdata;
    SDL_Rect           clip_rect;
    int                refcount;
    struct SDL_Surface *next;
} SDL_Surface;

#define SDL_SWSURFACE   0x00000000
#define SDL_HWSURFACE   0x00000001
#define SDL_FULLSCREEN  0x80000000
#define SDL_RESIZABLE   0x00000010
#define SDL_NOFRAME     0x00000020
#define SDL_HWPALETTE   0x20000000
#define SDL_DOUBLEBUF   0x40000000
#define SDL_ANYFORMAT   0x10000000
#define SDL_SRCCOLORKEY 0x00001000
#define SDL_SRCALPHA    0x00010000
#define SDL_PREALLOC    0x01000000
#define SDL_RLEACCEL    0x00004000

#define SDL_LOGPAL 0x01
#define SDL_PHYSPAL 0x02

#define SDL_MUSTLOCK(S) (((S)->flags & SDL_RLEACCEL) != 0)

typedef struct
{
    int          w, h;
    SDL_PixelFormat *vfmt;
} SDL_VideoInfo;

SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags);
SDL_Surface *SDL_GetVideoSurface(void);
SDL_VideoInfo *SDL_GetVideoInfo(void);
SDL_Rect **SDL_ListModes(SDL_PixelFormat *format, Uint32 flags);
int SDL_VideoModeOK(int width, int height, int bpp, Uint32 flags);
const char *SDL_VideoDriverName(char *namebuf, int maxlen);
void SDL_WM_SetCaption(const char *title, const char *icon);
void SDL_WM_SetIcon(SDL_Surface *icon, Uint8 *mask);
int SDL_ShowCursor(int toggle);
int SDL_Flip(SDL_Surface *screen);
void SDL_UpdateRect(SDL_Surface *screen, Sint32 x, Sint32 y, Sint32 w, Sint32 h);
void SDL_UpdateRects(SDL_Surface *screen, int numrects, SDL_Rect *rects);
int SDL_FillRect(SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color);
int SDL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect);
#define SDL_UpperBlit SDL_BlitSurface
int SDL_LockSurface(SDL_Surface *surface);
void SDL_UnlockSurface(SDL_Surface *surface);
int SDL_SetPalette(SDL_Surface *surface, int flags, SDL_Color *colors, int firstcolor, int ncolors);
#define SDL_SetColors SDL_SetPalette
SDL_Palette *SDL_AllocPalette(int ncolors);
void SDL_FreePalette(SDL_Palette *palette);
int SDL_SetPaletteColors(SDL_Palette *palette, const SDL_Color *colors, int firstcolor, int ncolors);
int SDL_SetSurfacePalette(SDL_Surface *surface, SDL_Palette *palette);
int SDL_SetColorKey(SDL_Surface *surface, Uint32 flag, Uint32 key);
int SDL_SetSurfaceColorKey(SDL_Surface *surface, int flag, Uint32 key);
int SDL_SetSurfaceColorMod(SDL_Surface *surface, Uint8 r, Uint8 g, Uint8 b);
SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int depth,
                                  Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask);
SDL_Surface *SDL_CreateRGBSurfaceFrom(void *pixels, int width, int height, int depth, int pitch,
                                      Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask);
void SDL_FreeSurface(SDL_Surface *surface);
Uint32 SDL_MapRGB(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b);
int SDL_SaveBMP(SDL_Surface *surface, const char *file);
SDL_Surface *SDL_LoadBMP_RW(SDL_RWops *src, int freesrc);

/* ---------------------------------------------------------------- audio */
#define AUDIO_U8     0x0008
#define AUDIO_S8     0x8008
#define AUDIO_U16LSB 0x0010
#define AUDIO_S16LSB 0x8010
#define AUDIO_U16MSB 0x1010
#define AUDIO_S16MSB 0x9010
#define AUDIO_U16    AUDIO_U16LSB
#define AUDIO_S16    AUDIO_S16LSB
#define AUDIO_S16SYS AUDIO_S16LSB
#define AUDIO_S8SYS  AUDIO_S8

#define SDL_MIX_MAXVOLUME 128
#define SDL_AUDIO_BITSIZE(x) (x & 0xFF)

typedef void (*SDL_AudioCallback)(void *userdata, Uint8 *stream, int len);

typedef struct SDL_AudioSpec
{
    int              freq;
    Uint16           format;
    Uint8            channels;
    Uint8            silence;
    Uint16           samples;
    Uint16           padding;
    Uint32           size;
    SDL_AudioCallback callback;
    void            *userdata;
} SDL_AudioSpec;

typedef struct SDL_AudioCVT
{
    int   needed;
    Uint16 src_format;
    Uint16 dst_format;
    double rate_incr;
    Uint8 *buf;
    int   len;
    int   len_cvt;
    int   len_mult;
    double len_ratio;
    int   filter_index;
} SDL_AudioCVT;

int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained);
void SDL_CloseAudio(void);
void SDL_PauseAudio(int pause_on);
void SDL_LockAudio(void);
void SDL_UnlockAudio(void);
int SDL_BuildAudioCVT(SDL_AudioCVT *cvt, Uint16 src_format, Uint8 src_channels, int src_rate,
                      Uint16 dst_format, Uint8 dst_channels, int dst_rate);
int SDL_ConvertAudio(SDL_AudioCVT *cvt);

/* ---------------------------------------------------------------- events */
typedef struct SDL_keysym
{
    Uint8 scancode;
    Sint16 sym;
    Sint16 mod;
    Uint16 unicode;
} SDL_keysym;

typedef struct SDL_KeyboardEvent
{
    Uint8 type;
    Uint8 which;
    Uint8 state;
    SDL_keysym keysym;
} SDL_KeyboardEvent;

typedef struct SDL_QuitEvent
{
    Uint8 type;
} SDL_QuitEvent;

typedef struct SDL_ResizeEvent
{
    Uint8 type;
    int   w, h;
} SDL_ResizeEvent;

typedef union SDL_Event
{
    Uint8 type;
    SDL_KeyboardEvent key;
    SDL_QuitEvent quit;
    SDL_ResizeEvent resize;
    Uint8 padding[64];
} SDL_Event;

#define SDL_NOEVENT       0
#define SDL_KEYDOWN       2
#define SDL_KEYUP         3
#define SDL_QUIT          12
#define SDL_VIDEORESIZE   16

#define SDL_PRESSED       1
#define SDL_RELEASED      0

#define KMOD_NONE         0
#define KMOD_LSHIFT       0x0001
#define KMOD_RSHIFT       0x0002
#define KMOD_LCTRL        0x0040
#define KMOD_RCTRL        0x0080
#define KMOD_LALT         0x0100
#define KMOD_RALT         0x0200
#define KMOD_ALT          (KMOD_LALT | KMOD_RALT)
#define KMOD_CTRL         (KMOD_LCTRL | KMOD_RCTRL)
#define KMOD_SHIFT        (KMOD_LSHIFT | KMOD_RSHIFT)
#define KMOD_RESERVED     0x8000
#define SDL_KMOD_NONE     KMOD_NONE

enum
{
    SDLK_UNKNOWN = 0,
    SDLK_FIRST = 0,
    SDLK_BACKSPACE = 8, SDLK_TAB = 9, SDLK_CLEAR = 12, SDLK_RETURN = 13,
    SDLK_PAUSE = 19, SDLK_ESCAPE = 27, SDLK_SPACE = 32, SDLK_EXCLAIM = 33,
    SDLK_DELETE = 127,
    SDLK_KP0 = 256, SDLK_KP1, SDLK_KP2, SDLK_KP3, SDLK_KP4, SDLK_KP5, SDLK_KP6,
    SDLK_KP7, SDLK_KP8, SDLK_KP9, SDLK_KP_PERIOD, SDLK_KP_DIVIDE, SDLK_KP_MULTIPLY,
    SDLK_KP_MINUS, SDLK_KP_PLUS, SDLK_KP_ENTER, SDLK_KP_EQUALS,
    SDLK_UP, SDLK_DOWN, SDLK_RIGHT, SDLK_LEFT, SDLK_INSERT, SDLK_HOME, SDLK_END,
    SDLK_PAGEUP, SDLK_PAGEDOWN,
    SDLK_F1, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8,
    SDLK_F9, SDLK_F10, SDLK_F11, SDLK_F12,
    SDLK_NUMLOCK = 300, SDLK_CAPSLOCK, SDLK_SCROLLOCK,
    SDLK_RSHIFT = 303, SDLK_LSHIFT, SDLK_RCTRL, SDLK_LCTRL, SDLK_RALT, SDLK_LALT,
    SDLK_LAST = 512
};

#define SDLK_KP_0 SDLK_KP0
#define SDLK_KP_1 SDLK_KP1
#define SDLK_KP_2 SDLK_KP2
#define SDLK_KP_3 SDLK_KP3
#define SDLK_KP_4 SDLK_KP4
#define SDLK_KP_5 SDLK_KP5
#define SDLK_KP_6 SDLK_KP6
#define SDLK_KP_7 SDLK_KP7
#define SDLK_KP_8 SDLK_KP8
#define SDLK_KP_9 SDLK_KP9

/* SDL 1.2 uses the ASCII value for letter keys. */
#define SDLK_a 'a'
#define SDLK_b 'b'
#define SDLK_c 'c'
#define SDLK_d 'd'
#define SDLK_e 'e'
#define SDLK_f 'f'
#define SDLK_g 'g'
#define SDLK_h 'h'
#define SDLK_i 'i'
#define SDLK_j 'j'
#define SDLK_k 'k'
#define SDLK_l 'l'
#define SDLK_m 'm'
#define SDLK_n 'n'
#define SDLK_o 'o'
#define SDLK_p 'p'
#define SDLK_q 'q'
#define SDLK_r 'r'
#define SDLK_s 's'
#define SDLK_t 't'
#define SDLK_u 'u'
#define SDLK_v 'v'
#define SDLK_w 'w'
#define SDLK_x 'x'
#define SDLK_y 'y'
#define SDLK_z 'z'

int SDL_PollEvent(SDL_Event *event);
int SDL_PushEvent(SDL_Event *event);
void SDL_PumpEvents(void);
Uint8 *SDL_GetKeyState(int *numkeys);
#define SDL_GetKeyboardState SDL_GetKeyState
int SDL_GetScancodeFromKey(int key);
int SDL_GetModState(void);
void SDL_SetModState(int modstate);
void SDL_PrivateKeyboard(int state, SDL_keysym *keysym);
void SDL_QuitEvent_Push(void);

/* ---------------------------------------------------------------- timer / mutex */
Uint32 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);
Uint64 SDL_GetPerformanceCounter(void);
Uint64 SDL_GetPerformanceFrequency(void);

typedef struct SDL_mutex
{
    void *handle;
} SDL_mutex;

SDL_mutex *SDL_CreateMutex(void);
void SDL_DestroyMutex(SDL_mutex *mutex);
int SDL_LockMutex(SDL_mutex *mutex);
int SDL_UnlockMutex(SDL_mutex *mutex);
#define SDL_mutexP(m) SDL_LockMutex(m)
#define SDL_mutexV(m) SDL_UnlockMutex(m)

/* ---------------------------------------------------------------- misc */
const char *SDL_GetError(void);
void SDL_SetError(const char *fmt, ...);
void SDL_ClearError(void);
int SDL_Init(Uint32 flags);
void SDL_Quit(void);
void SDL_QuitSubSystem(Uint32 flags);
Uint32 SDL_WasInit(Uint32 flags);
int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message, void *window);
#define SDL_ShowMessageBox(a, b) 0
#define SDL_MESSAGEBOX_ERROR   0x00000010
#define SDL_MESSAGEBOX_WARNING 0x00000020
#define SDL_HINT_RENDER_SCALE_QUALITY "SDL_RENDER_SCALE_QUALITY"
#define SDL_SetHint(name, value) do { (void)(name); (void)(value); } while (0)
#define SDL_GetHint(name) ((const char *)0)
#define SDL_setenv(a, b, c) do { } while (0)
#define SDL_getenv getenv
#define SDL_stack_alloc(type, count) (type *)alloca(sizeof(type) * (count))
#define SDL_stack_free(data) do { } while (0)
#define SDL_VERSION(a, b, c) SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL

#ifdef __cplusplus
}
#endif

#endif /* SDL_h_ */

