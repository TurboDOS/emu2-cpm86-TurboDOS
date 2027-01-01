// Loads .CMD files, as the TurboDOS module PGMLOD does.
#include "emu86.h"

enum
{
    NUM_GROUPS = 8,
    DESC_SIZE = 9,
    GROUP_CODE = 1,
    GROUP_DATA = 2,
    GROUP_EXTRA = 3,
    HDR_FIXUPS = 0x7D // record number of the fixup table
};

struct group
{
    uint8_t type;
    uint16_t len, base, min, max;
};

// What the base page says about a group
struct slot
{
    uint32_t last; // length in bytes, less one
    uint16_t base;
    uint8_t model; // 1 for the 8080 model
};

static uint16_t word(const uint8_t *p)
{
    return p[0] | p[1] << 8;
}

static unsigned read_record(uint8_t *fcb)
{
    return (uint8_t)sys_ptr(20, fcb);
}

static int allocate_group(const struct group *g, struct slot *s)
{
    uint16_t need = g->min ? g->min : g->len;
    uint16_t want = g->max ? g->max : need;
    if(!want)
        return 1; // an empty group
    struct region r = {g->base, want, 0};
    if(mem_alloc_max(&r, g->base != 0) || r.len < need)
        return 0;
    s->base = r.base;
    s->last = ((uint32_t)r.len << 4) - 1;
    return 1;
}

// Groups with a fixed size first, then the one with the smallest maximum.
static int allocate_groups(const struct group *g, int n, struct slot *slots)
{
    int done[NUM_GROUPS] = {0};
    for(int k = 0; k < n; k++)
    {
        int next = -1;
        for(int i = 0; i < n; i++)
            if(!done[i] && (next < 0 || g[i].max < g[next].max))
                next = i;
        done[next] = 1;
        if(!allocate_group(&g[next], &slots[(g[next].type - 1) & 7]))
            return 0;
    }
    return 1;
}

// Reads the groups, which follow the header without gaps.
static int read_groups(uint8_t *fcb, const struct group *g, int n,
                       const struct slot *slots)
{
    unsigned used = 128;
    int any = 0;
    for(int i = 0; i < n; i++)
    {
        uint32_t dst = PARA(slots[(g[i].type - 1) & 7].base);
        for(unsigned left = g[i].len; left; left--)
        {
            if(used == 128)
            {
                unsigned al = read_record(fcb);
                // TurboDOS runs a program whose file is shorter than its
                // header says, as WordStar's WS.CMD is.  Here the file must
                // have at least one record after the header.
                if(al == 1 && any)
                    return 1;
                if(al)
                    return 0;
                used = 0;
                any = 1;
            }
            if(dst + 16 > 0x100000)
                return 0;
            memcpy(memory + dst, rec + used, 16);
            dst += 16;
            used += 16;
        }
    }
    return 1;
}

// Each entry adds the paragraph of a group to a word of a program:
// groups (high: where, low: which), paragraph, offset.
static void fix_up(uint8_t *fcb, unsigned record, const struct slot *slots)
{
    fcb[33] = record;
    fcb[34] = record >> 8;
    fcb[35] = 0;
    if((uint8_t)sys_ptr(33, fcb))
        return;
    while(!read_record(fcb))
    {
        for(int i = 0; i < 128; i += 4)
        {
            const uint8_t *e = rec + i;
            if(!e[0])
                return;
            uint16_t seg = slots[((e[0] >> 4) - 1) & 7].base + word(e + 1);
            uint32_t addr = PARA(seg) + e[3];
            put16(addr, get16(addr) + slots[((e[0] & 15) - 1) & 7].base);
        }
    }
}

unsigned load_cmd(uint8_t *fcb)
{
    struct group g[NUM_GROUPS];
    struct slot slots[NUM_GROUPS];
    int n = 0;
    memset(slots, 0, sizeof(slots));

    if(read_record(fcb))
        return 0xFFFF;
    for(const uint8_t *d = rec; n < NUM_GROUPS && d[0]; d += DESC_SIZE)
        g[n++] = (struct group){d[0], word(d + 1), word(d + 3), word(d + 5), word(d + 7)};
    unsigned fixups = word(rec + HDR_FIXUPS);

    struct mem_state before = mm;
    mm.level++;
    if(!allocate_groups(g, n, slots) || !slots[GROUP_CODE - 1].base)
    {
        mm = before;
        return 0xFFFF;
    }
    mm.level++;

    struct slot *code = &slots[GROUP_CODE - 1], *data = &slots[GROUP_DATA - 1];
    if(!data->base)
    {
        code->model = 1;
        data->last = code->last;
        data->base = code->base;
    }
    if(!read_groups(fcb, g, n, slots))
    {
        mm = before;
        return 0xFFFF;
    }

    uint8_t *page = memory + PARA(data->base);
    for(int i = 0; i < NUM_GROUPS; i++, page += 6)
    {
        page[0] = slots[i].last;
        page[1] = slots[i].last >> 8;
        page[2] = slots[i].last >> 16;
        page[3] = slots[i].base;
        page[4] = slots[i].base >> 8;
        page[5] = slots[i].model;
    }
    if(fixups)
        fix_up(fcb, fixups, slots);
    return data->base;
}

void set_tail(uint16_t seg, const uint8_t *tail, unsigned len)
{
    uint8_t *page = memory + PARA(seg);
    memset(page + PAGE_FCB1, 0, 256 - PAGE_FCB1);
    if(len > 126)
        len = 126;
    page[PAGE_TAIL] = len;
    for(unsigned i = 0; i < len; i++)
        page[PAGE_TAIL + 1 + i] = upper(tail[i]);

    uint16_t end;
    uint16_t next = parse_name(seg, PAGE_TAIL + 1, PAGE_FCB1, &end);
    if(next == 0xFFFF)
        next = 0;
    // Without a second name its FCB is blank.
    uint16_t second = PAGE_TAIL + 1 + len;
    if(next)
        second = next + 1;
    parse_name(seg, second, PAGE_FCB2, &end);
}

void start_cmd(uint16_t seg)
{
    uint32_t page = PARA(seg);
    int model_8080 = memory[page + 5];
    uint16_t code = get16(page + 3);
    uint16_t extra = get16(page + (GROUP_EXTRA - 1) * 6 + 3);

    cpuSetCS(code);
    cpuSetIP(model_8080 ? 0x100 : 0);
    cpuSetDS(seg);
    cpuSetES(extra ? extra : seg);
    // A near return to offset 0 also ends a program of the 8080 model.
    cpm_wboot_seg = model_8080 ? code : 0;

    uint16_t sp = SYS_STACK + STACK_SIZE - 4;
    put16(PARA(SYS_SEG) + sp, INT_EXIT);
    put16(PARA(SYS_SEG) + sp + 2, 0);
    cpuSetSS(SYS_SEG);
    cpuSetSP(sp);
    cpuSetStartupFlag(cpuFlag_IF);

    st.dma_seg = seg;
    st.dma_off = 0x80;
}
