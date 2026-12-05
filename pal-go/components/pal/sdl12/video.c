/* SDL 1.2 video on top of retro-go's rg_display (ST7789 320x240 panel).
 *
 * The engine draws into an 8bpp indexed surface (320x200) and calls
 * SDL_UpdateRect / SDL_Flip. We hand that buffer to rg_display_submit() as a
 * palette surface (RG_PIXEL_PAL565_LE) and let retro-go do the scaling to the
 * 320x240 panel (FIT), so no per-pixel conversion happens in this shim.
 */
#include <rg_system.h>
#include <rg_display.h>
#include <rg_surface.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

#include "SDL.h"

static SDL_Surface *g_screen = NULL;
static SDL_VideoInfo g_videoInfo = {0};
static Uint16 g_pal565[256];
static bool g_palDirty = true;

/* descriptors handed to rg_display_submit (async), rotate to avoid reuse races */
static rg_surface_t g_desc[4];
static int g_descIdx = 0;

/* ------------------------------------------------------------------ palette */

SDL_Palette *SDL_AllocPalette(int ncolors)
{
    SDL_Palette *pal = SDL_calloc(1, sizeof(SDL_Palette));
    if (!pal)
        return NULL;
    pal->ncolors = ncolors;
    pal->colors = SDL_calloc(ncolors, sizeof(SDL_Color));
    if (!pal->colors)
    {
        SDL_free(pal);
        return NULL;
    }
    return pal;
}

void SDL_FreePalette(SDL_Palette *palette)
{
    if (palette)
    {
        SDL_free(palette->colors);
        SDL_free(palette);
    }
}

int SDL_SetPaletteColors(SDL_Palette *palette, const SDL_Color *colors, int firstcolor, int ncolors)
{
    if (!palette || !palette->colors || !colors)
        return -1;
    if (firstcolor < 0 || firstcolor + ncolors > palette->ncolors)
        return -1;
    memcpy(palette->colors + firstcolor, colors, ncolors * sizeof(SDL_Color));
    if (palette == (g_screen ? g_screen->format->palette : NULL))
        g_palDirty = true;
    return 0;
}

int SDL_SetSurfacePalette(SDL_Surface *surface, SDL_Palette *palette)
{
    if (!surface || !palette)
        return -1;
    if (surface->format->palette && surface->format->palette != palette)
        SDL_FreePalette(surface->format->palette);
    surface->format->palette = palette;
    surface->format->BitsPerPixel = 8;
    surface->format->BytesPerPixel = 1;
    if (surface == g_screen)
        g_palDirty = true;
    return 0;
}

int SDL_SetPalette(SDL_Surface *surface, int flags, SDL_Color *colors, int firstcolor, int ncolors)
{
    (void)flags;
    if (!surface || !surface->format || !surface->format->palette)
        return 0;
    return SDL_SetPaletteColors(surface->format->palette, colors, firstcolor, ncolors);
}

static void refresh_palette565(void)
{
    SDL_Palette *pal = g_screen ? g_screen->format->palette : NULL;
    if (!pal)
        return;
    for (int i = 0; i < pal->ncolors && i < 256; ++i)
    {
        SDL_Color c = pal->colors[i];
        g_pal565[i] = (Uint16)(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3));
    }
    g_palDirty = false;
}

/* ------------------------------------------------------------------ surfaces */

static SDL_Surface *surface_alloc(int w, int h, int depth, void *pixels, int pitch)
{
    SDL_Surface *s = SDL_calloc(1, sizeof(SDL_Surface));
    if (!s)
        return NULL;

    s->format = SDL_calloc(1, sizeof(SDL_PixelFormat));
    if (!s->format)
    {
        SDL_free(s);
        return NULL;
    }

    s->w = w;
    s->h = h;
    s->format->BitsPerPixel = depth;
    s->format->BytesPerPixel = depth / 8;
    if (depth == 8)
    {
        SDL_Palette *pal = SDL_AllocPalette(256);
        if (!pal)
        {
            SDL_free(s->format);
            SDL_free(s);
            return NULL;
        }
        s->format->palette = pal;
    }

    s->pitch = pitch ? pitch : (Uint16)(w * s->format->BytesPerPixel);

    if (pixels)
    {
        s->pixels = pixels;
        s->flags |= SDL_PREALLOC;
    }
    else
    {
        s->pixels = SDL_calloc(1, s->pitch * h);
        if (!s->pixels)
        {
            SDL_FreePalette(s->format->palette);
            SDL_free(s->format);
            SDL_free(s);
            return NULL;
        }
    }

    s->clip_rect = (SDL_Rect){0, 0, (Uint16)w, (Uint16)h};
    return s;
}

SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int depth,
                                  Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
    SDL_Surface *s = surface_alloc(width, height, depth, NULL, 0);
    if (!s)
        return NULL;
    s->flags = flags & ~SDL_PREALLOC;
    s->format->Rmask = Rmask;
    s->format->Gmask = Gmask;
    s->format->Bmask = Bmask;
    s->format->Amask = Amask;
    return s;
}

SDL_Surface *SDL_CreateRGBSurfaceFrom(void *pixels, int width, int height, int depth, int pitch,
                                      Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
    if (!pixels)
        return NULL;
    SDL_Surface *s = surface_alloc(width, height, depth, pixels, pitch);
    if (!s)
        return NULL;
    s->format->Rmask = Rmask;
    s->format->Gmask = Gmask;
    s->format->Bmask = Bmask;
    s->format->Amask = Amask;
    return s;
}

void SDL_FreeSurface(SDL_Surface *surface)
{
    if (!surface)
        return;
    if (surface == g_screen)
        g_screen = NULL;
    if (surface->format)
    {
        SDL_FreePalette(surface->format->palette);
        SDL_free(surface->format);
    }
    if (!(surface->flags & SDL_PREALLOC))
        SDL_free(surface->pixels);
    SDL_free(surface);
}

/* ------------------------------------------------------------------ video mode */

SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags)
{
    if (width > 320 || height > 240 || width < 64 || height < 64)
    {
        SDL_SetError("Unsupported video mode %dx%d", width, height);
        return NULL;
    }

    if (g_screen)
        SDL_FreeSurface(g_screen);

    g_screen = surface_alloc(width, height, bpp ? bpp : 8, NULL, 0);
    if (!g_screen)
        return NULL;

    g_screen->flags = flags & ~SDL_PREALLOC;
    g_videoInfo.w = width;
    g_videoInfo.h = height;
    g_videoInfo.vfmt = g_screen->format;

    /* Do NOT call rg_display_set_geometry() with the engine's own resolution:
     * that resizes the *screen* to 320x200 and leaves retro-go with no rows to
     * scale into, so Scaling=Full looks exactly like Fit. The screen stays at
     * RG_SCREEN_WIDTH x RG_SCREEN_HEIGHT (set by rg_display_init) and the
     * source size is taken from the submitted surface, which is what lets the
     * display task stretch 320x200 over the full 320x240 panel.
     * (This was the reason "Full" did nothing on the handheld.) */
    g_palDirty = true;
    RG_LOGI("SDL_SetVideoMode %dx%d@%d", width, height, bpp);
    return g_screen;
}

SDL_Surface *SDL_GetVideoSurface(void)
{
    return g_screen;
}

SDL_VideoInfo *SDL_GetVideoInfo(void)
{
    return &g_videoInfo;
}

SDL_Rect **SDL_ListModes(SDL_PixelFormat *format, Uint32 flags)
{
    (void)format;
    (void)flags;
    return (SDL_Rect **)-1;
}

int SDL_VideoModeOK(int width, int height, int bpp, Uint32 flags)
{
    (void)flags;
    return (width <= 320 && height <= 240) ? bpp : 0;
}

const char *SDL_VideoDriverName(char *namebuf, int maxlen)
{
    if (namebuf && maxlen > 0)
        snprintf(namebuf, maxlen, "retro-go");
    return "retro-go";
}

void SDL_WM_SetCaption(const char *title, const char *icon) { (void)title; (void)icon; }
void SDL_WM_SetIcon(SDL_Surface *icon, Uint8 *mask) { (void)icon; (void)mask; }
int SDL_ShowCursor(int toggle) { (void)toggle; return 0; }
int SDL_LockSurface(SDL_Surface *surface) { (void)surface; return 0; }
void SDL_UnlockSurface(SDL_Surface *surface) { (void)surface; }

/* ------------------------------------------------------------------ present */

static void present(SDL_Surface *screen)
{
    if (!screen || !screen->pixels)
        return;

    if (screen->format->palette && g_palDirty)
        refresh_palette565();

    rg_surface_t *d = &g_desc[g_descIdx];
    g_descIdx = (g_descIdx + 1) % (int)(sizeof(g_desc) / sizeof(g_desc[0]));

    *d = (rg_surface_t){
        .width = screen->w,
        .height = screen->h,
        .stride = screen->pitch,
        .offset = 0,
        .format = screen->format->BitsPerPixel == 8 ? RG_PIXEL_PAL565_LE : RG_PIXEL_565_LE,
        .palette = g_pal565,
        .data = screen->pixels,
    };

    rg_display_submit(d, 0);
}

void SDL_UpdateRect(SDL_Surface *screen, Sint32 x, Sint32 y, Sint32 w, Sint32 h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    present(screen);
}

void SDL_UpdateRects(SDL_Surface *screen, int numrects, SDL_Rect *rects)
{
    (void)numrects;
    (void)rects;
    present(screen);
}

int SDL_Flip(SDL_Surface *screen)
{
    present(screen);
    return 0;
}

/* ------------------------------------------------------------------ drawing */

int SDL_SetColorKey(SDL_Surface *surface, Uint32 flag, Uint32 key)
{
    if (!surface)
        return -1;
    if (flag)
        surface->flags |= SDL_SRCCOLORKEY;
    else
        surface->flags &= ~SDL_SRCCOLORKEY;
    if (surface->format)
        surface->format->colorkey = key;
    return 0;
}

int SDL_SetSurfaceColorKey(SDL_Surface *surface, int flag, Uint32 key)
{
    return SDL_SetColorKey(surface, flag ? 1 : 0, key);
}

int SDL_SetSurfaceColorMod(SDL_Surface *surface, Uint8 r, Uint8 g, Uint8 b)
{
    (void)surface;
    (void)r;
    (void)g;
    (void)b;
    return 0;
}

Uint32 SDL_MapRGB(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b)
{
    if (!format)
        return 0;
    if (format->BitsPerPixel == 8 && format->palette)
    {
        SDL_Color *c = format->palette->colors;
        int best = 0;
        int bestd = 1 << 30;
        for (int i = 0; i < format->palette->ncolors; ++i)
        {
            int dr = (int)c[i].r - r, dg = (int)c[i].g - g, db = (int)c[i].b - b;
            int d = dr * dr + dg * dg + db * db;
            if (d < bestd)
            {
                bestd = d;
                best = i;
            }
        }
        return (Uint32)best;
    }
    /* 16bpp 565 */
    return (Uint32)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

int SDL_FillRect(SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color)
{
    if (!dst || !dst->pixels)
        return -1;

    SDL_Rect r = dstrect ? *dstrect : (SDL_Rect){0, 0, (Uint16)dst->w, (Uint16)dst->h};
    if (r.x < 0)
        r.x = 0;
    if (r.y < 0)
        r.y = 0;
    if (r.x + r.w > dst->w)
        r.w = dst->w - r.x;
    if (r.y + r.h > dst->h)
        r.h = dst->h - r.y;
    if (r.w <= 0 || r.h <= 0)
        return 0;

    if (dst->format->BitsPerPixel == 8)
    {
        for (int y = 0; y < r.h; ++y)
            memset((Uint8 *)dst->pixels + (r.y + y) * dst->pitch + r.x, (Uint8)color, r.w);
    }
    else if (dst->format->BitsPerPixel == 16)
    {
        for (int y = 0; y < r.h; ++y)
        {
            Uint16 *row = (Uint16 *)((Uint8 *)dst->pixels + (r.y + y) * dst->pitch);
            for (int x = 0; x < r.w; ++x)
                row[r.x + x] = (Uint16)color;
        }
    }
    else if (dst->format->BitsPerPixel == 32)
    {
        for (int y = 0; y < r.h; ++y)
        {
            Uint32 *row = (Uint32 *)((Uint8 *)dst->pixels + (r.y + y) * dst->pitch);
            for (int x = 0; x < r.w; ++x)
                row[r.x + x] = 0xFF000000 | color;
        }
    }
    return 0;
}

int SDL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
    if (!src || !dst || !src->pixels || !dst->pixels)
        return -1;

    SDL_Rect s = srcrect ? *srcrect : (SDL_Rect){0, 0, (Uint16)src->w, (Uint16)src->h};
    int dx = dstrect ? dstrect->x : 0;
    int dy = dstrect ? dstrect->y : 0;

    if (s.x < 0) { dx -= s.x; s.w += s.x; s.x = 0; }
    if (s.y < 0) { dy -= s.y; s.h += s.y; s.y = 0; }
    if (s.x + s.w > src->w) s.w = src->w - s.x;
    if (s.y + s.h > src->h) s.h = src->h - s.y;
    if (dx < 0) { s.x -= dx; s.w += dx; dx = 0; }
    if (dy < 0) { s.y -= dy; s.h += dy; dy = 0; }
    if (dx + s.w > dst->w) s.w = dst->w - dx;
    if (dy + s.h > dst->h) s.h = dst->h - dy;
    if (s.w <= 0 || s.h <= 0)
        return 0;

    /* Only 8bpp -> 8bpp blits happen in the SDLPAL SDL1.2 path. */
    if (src->format->BitsPerPixel != 8 || dst->format->BitsPerPixel != 8)
        return 0;

    bool usekey = (src->flags & SDL_SRCCOLORKEY) && src->format;
    Uint8 key = (Uint8)src->format->colorkey;

    for (int y = 0; y < s.h; ++y)
    {
        const Uint8 *srow = (const Uint8 *)src->pixels + (s.y + y) * src->pitch + s.x;
        Uint8 *drow = (Uint8 *)dst->pixels + (dy + y) * dst->pitch + dx;
        if (!usekey)
        {
            memcpy(drow, srow, s.w);
        }
        else
        {
            for (int x = 0; x < s.w; ++x)
                if (srow[x] != key)
                    drow[x] = srow[x];
        }
    }
    return 0;
}

int SDL_SoftStretch(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
    if (!src || !dst || !src->pixels || !dst->pixels)
        return -1;
    if (src->format->BitsPerPixel != 8 || dst->format->BitsPerPixel != 8)
        return -1;

    SDL_Rect s = srcrect ? *srcrect : (SDL_Rect){0, 0, (Uint16)src->w, (Uint16)src->h};
    SDL_Rect d = dstrect ? *dstrect : (SDL_Rect){0, 0, (Uint16)dst->w, (Uint16)dst->h};
    if (s.w <= 0 || s.h <= 0 || d.w <= 0 || d.h <= 0)
        return 0;

    for (int y = 0; y < d.h; ++y)
    {
        int sy = s.y + (int)((long)y * s.h / d.h);
        const Uint8 *srow = (const Uint8 *)src->pixels + sy * src->pitch;
        Uint8 *drow = (Uint8 *)dst->pixels + (d.y + y) * dst->pitch + d.x;
        for (int x = 0; x < d.w; ++x)
        {
            int sx = s.x + (int)((long)x * s.w / d.w);
            drow[x] = srow[sx];
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ bmp io */

int SDL_SaveBMP(SDL_Surface *surface, const char *file)
{
    if (!surface || surface->format->BitsPerPixel != 8)
        return -1;

    FILE *fp = fopen(file, "wb");
    if (!fp)
        return -1;

    int w = surface->w, h = surface->h;
    int rowsize = (w + 3) & ~3;
    int datasz = rowsize * h;
    int palsz = 256 * 4;
    int offbits = 14 + 40 + palsz;

    Uint8 fh[14] = {0x42, 0x4D, 0, 0, 0, 0, 0, 0, 0, 0, (Uint8)offbits, (Uint8)(offbits >> 8), (Uint8)(offbits >> 16), (Uint8)(offbits >> 24)};
    Uint32 filesz = offbits + datasz;
    fh[2] = (Uint8)filesz;
    fh[3] = (Uint8)(filesz >> 8);
    fh[4] = (Uint8)(filesz >> 16);
    fh[5] = (Uint8)(filesz >> 24);

    Uint8 ih[40] = {0};
    ih[0] = 40;
    ih[4] = (Uint8)w; ih[5] = (Uint8)(w >> 8); ih[6] = (Uint8)(w >> 16); ih[7] = (Uint8)(w >> 24);
    ih[8] = (Uint8)h; ih[9] = (Uint8)(h >> 8); ih[10] = (Uint8)(h >> 16); ih[11] = (Uint8)(h >> 24);
    ih[12] = 1; ih[14] = 8;
    ih[20] = (Uint8)datasz; ih[21] = (Uint8)(datasz >> 8); ih[22] = (Uint8)(datasz >> 16); ih[23] = (Uint8)(datasz >> 24);
    ih[32] = 0; ih[33] = 1;

    fwrite(fh, 1, 14, fp);
    fwrite(ih, 1, 40, fp);

    SDL_Palette *pal = surface->format->palette;
    for (int i = 0; i < 256; ++i)
    {
        Uint8 e[4] = {0, 0, 0, 0};
        if (pal && i < pal->ncolors)
        {
            e[0] = pal->colors[i].b;
            e[1] = pal->colors[i].g;
            e[2] = pal->colors[i].r;
        }
        fwrite(e, 1, 4, fp);
    }

    Uint8 *row = (Uint8 *)calloc(1, rowsize);
    for (int y = h - 1; y >= 0; --y)
    {
        memcpy(row, (Uint8 *)surface->pixels + y * surface->pitch, w);
        fwrite(row, 1, rowsize, fp);
    }
    free(row);
    fclose(fp);
    return 0;
}

SDL_Surface *SDL_LoadBMP_RW(SDL_RWops *src, int freesrc)
{
    if (freesrc && src)
        SDL_RWclose(src);
    return NULL;
}
