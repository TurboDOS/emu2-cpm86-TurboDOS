// Memory for programs: C-functions 53 to 58, with the tables and the rules of
// the TurboDOS module MEMMGR.
#include "emu86.h"

struct mem_state mm;

enum fit
{
    FIT_NONE,
    FIT_PART,
    FIT_FULL
};

static void add_region(struct region *tab, uint16_t base, uint16_t len, uint8_t ext)
{
    struct region *empty = 0;
    for(int i = 0; i < 8; i++)
    {
        struct region *r = &tab[i];
        if(!r->len)
        {
            if(!empty)
                empty = r;
            continue;
        }
        if(r->ext != ext)
            continue;
        if(r->base + r->len == base)
        {
            r->len += len;
            return;
        }
        if(base + len == r->base)
        {
            r->base = base;
            r->len += len;
            return;
        }
    }
    // A full table loses the region, as in TurboDOS.
    if(empty)
        *empty = (struct region){base, len, ext};
}

void mem_init(void)
{
    memset(&mm, 0, sizeof(mm));
    add_region(mm.avail, TPA_SEG, TPA_END - TPA_SEG, 0);
}

// The free region that fits best, or the one with the most memory if none is
// large enough.  *got is the length that can be allocated.
static enum fit find_free(const struct region *want, int absolute, struct region **best,
                          uint16_t *got)
{
    enum fit fit = FIT_NONE;
    unsigned diff = 0;
    for(int i = 0; i < 8; i++)
    {
        struct region *r = &mm.avail[i];
        unsigned base = absolute ? want->base : r->base;
        unsigned end = r->base + r->len;
        if(!r->len || base < r->base || base >= end)
            continue;
        unsigned room = end - base;
        enum fit f = room >= want->len ? FIT_FULL : FIT_PART;
        unsigned d = f == FIT_FULL ? room - want->len : want->len - room;
        if(f < fit || (f == fit && d >= diff))
            continue;
        fit = f;
        diff = d;
        *best = r;
        *got = f == FIT_FULL ? want->len : room;
    }
    return fit;
}

static uint8_t allocate(struct region *r, int absolute, enum fit need)
{
    struct region *from = 0;
    uint16_t len = 0;
    if(find_free(r, absolute, &from, &len) < need)
        return 0xFF;
    r->len = len;
    if(absolute)
    {
        uint16_t end = from->base + from->len;
        uint16_t next = r->base + len;
        from->len = r->base - from->base;
        if(end != next)
            add_region(mm.avail, next, end - next, 0);
    }
    else
    {
        // From the top of the region
        from->len -= len;
        r->base = from->base + from->len;
    }
    if(len)
        add_region(mm.used, r->base, len, mm.level);
    return 0;
}

uint8_t mem_alloc_max(struct region *r, int absolute)
{
    uint8_t al = allocate(r, absolute, FIT_PART);
    if(al == 0)
        r->ext = 1;
    return al;
}

uint8_t mem_alloc(struct region *r, int absolute)
{
    return allocate(r, absolute, FIT_FULL);
}

uint8_t mem_free(const struct region *want, uint16_t owner)
{
    int own = -1;
    for(int i = 0; i < 8 && own < 0; i++)
        if(owner >= mm.used[i].base && owner - mm.used[i].base < mm.used[i].len)
            own = mm.used[i].ext;
    if(own < 0)
        return 0xFF;

    if(want->ext == 0xFF)
    {
        // All that was allocated by the caller and by programs it loaded
        for(int i = 0; i < 8; i++)
        {
            struct region *r = &mm.used[i];
            if(r->len && r->ext > own)
            {
                add_region(mm.avail, r->base, r->len, 0);
                r->len = 0;
            }
        }
        return 0;
    }

    unsigned end = want->base + want->len;
    for(int i = 0; i < 8; i++)
    {
        struct region *r = &mm.used[i];
        unsigned rend = r->base + r->len;
        if(!r->len || r->ext < own || want->base < r->base || want->base >= rend ||
           end > rend)
            continue;
        r->len = want->base - r->base;
        if(end != rend)
            add_region(mm.used, end, rend - end, r->ext);
        if(want->len)
            add_region(mm.avail, want->base, want->len, 0);
        return 0;
    }
    return 0xFF;
}
