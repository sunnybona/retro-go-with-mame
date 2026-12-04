/* SDL_RWops on top of stdio (retro-go mounts the SD card at /sd). */
#include <rg_system.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SDL.h"

typedef struct
{
    FILE *fp;
    const Uint8 *mem;
    int size, pos, isMem;
} rw_priv_t;

static int rw_seek(SDL_RWops *c, int offset, int whence)
{
    rw_priv_t *p = (rw_priv_t *)c->hidden;
    if (p->isMem)
    {
        int base = (whence == RW_SEEK_SET) ? 0 : (whence == RW_SEEK_CUR) ? p->pos : p->size;
        int np = base + offset;
        if (np < 0) np = 0;
        if (np > p->size) np = p->size;
        p->pos = np;
        return np;
    }
    if (fseek(p->fp, offset, whence) != 0)
        return -1;
    return (int)ftell(p->fp);
}

static int rw_read(SDL_RWops *c, void *ptr, int size, int maxnum)
{
    rw_priv_t *p = (rw_priv_t *)c->hidden;
    if (size <= 0 || maxnum <= 0)
        return 0;
    if (p->isMem)
    {
        int want = size * maxnum, avail = p->size - p->pos;
        int n = want < avail ? want : avail;
        if (n <= 0) return 0;
        memcpy(ptr, p->mem + p->pos, n);
        p->pos += n;
        return n / size;
    }
    return (int)fread(ptr, size, maxnum, p->fp);
}

static int rw_write(SDL_RWops *c, const void *ptr, int size, int num)
{
    rw_priv_t *p = (rw_priv_t *)c->hidden;
    if (p->isMem)
        return 0;
    return (int)fwrite(ptr, size, num, p->fp);
}

static int rw_close(SDL_RWops *c)
{
    rw_priv_t *p = (rw_priv_t *)c->hidden;
    if (!p)
        return 0;
    if (!p->isMem && p->fp)
        fclose(p->fp);
    free(p);
    free(c);
    return 0;
}

static SDL_RWops *rw_alloc(void)
{
    SDL_RWops *c = calloc(1, sizeof(SDL_RWops));
    rw_priv_t *p = calloc(1, sizeof(rw_priv_t));
    if (!c || !p)
    {
        free(c);
        free(p);
        return NULL;
    }
    c->seek = rw_seek;
    c->read = rw_read;
    c->write = rw_write;
    c->close = rw_close;
    c->hidden = p;
    return c;
}

SDL_RWops *SDL_RWFromFile(const char *file, const char *mode)
{
    SDL_RWops *c = rw_alloc();
    rw_priv_t *p;
    if (!c)
        return NULL;
    p = (rw_priv_t *)c->hidden;
    p->fp = fopen(file, mode);
    if (!p->fp)
    {
        rw_close(c);
        return NULL;
    }
    return c;
}

SDL_RWops *SDL_RWFromConstMem(const void *mem, int size)
{
    SDL_RWops *c = rw_alloc();
    rw_priv_t *p;
    if (!c)
        return NULL;
    p = (rw_priv_t *)c->hidden;
    p->isMem = 1;
    p->mem = (const Uint8 *)mem;
    p->size = size;
    p->pos = 0;
    return c;
}

int SDL_RWread(SDL_RWops *context, void *ptr, int size, int maxnum)
{
    return context && context->read ? context->read(context, ptr, size, maxnum) : 0;
}

int SDL_RWseek(SDL_RWops *context, int offset, int whence)
{
    return context && context->seek ? context->seek(context, offset, whence) : -1;
}

int SDL_RWtell(SDL_RWops *context)
{
    return SDL_RWseek(context, 0, RW_SEEK_CUR);
}

int SDL_RWsize(SDL_RWops *context)
{
    rw_priv_t *p;
    int cur, end;
    if (!context)
        return -1;
    p = (rw_priv_t *)context->hidden;
    if (p->isMem)
        return p->size;
    cur = (int)ftell(p->fp);
    if (fseek(p->fp, 0, SEEK_END) != 0)
        return -1;
    end = (int)ftell(p->fp);
    fseek(p->fp, cur, SEEK_SET);
    return end;
}

int SDL_RWclose(SDL_RWops *context)
{
    return context && context->close ? context->close(context) : 0;
}
