// C-functions, INT 224: function in CL, argument in DX or DS:DX.
#include "emu86.h"

void seg_get(void *dst, uint16_t seg, uint16_t off, unsigned len)
{
    uint8_t *d = dst;
    while(len--)
        *d++ = memory[(PARA(seg) + off++) & 0xFFFFF];
}

void seg_put(uint16_t seg, uint16_t off, const void *src, unsigned len)
{
    const uint8_t *s = src;
    while(len--)
        memory[(PARA(seg) + off++) & 0xFFFFF] = *s++;
}

// --- Console ----------------------------------------------------------------

static void con_out(uint8_t c)
{
    sys_call(2, c, 0);
}

// Characters on their way to the kernel, which takes them as a string that
// ends with the delimiter: one call for many characters.
static uint8_t con_buf[256];
static unsigned con_len;

static void con_flush(void)
{
    if(!con_len)
        return;
    con_buf[con_len] = st.delim;
    con_len = 0;
    sys_ptr(9, con_buf);
}

static void con_add(uint8_t c)
{
    if(c == st.delim)
    {
        con_flush();
        con_out(c);
        return;
    }
    con_buf[con_len++] = c;
    if(con_len == sizeof(con_buf) - 1)
        con_flush();
}

static void print_string(uint16_t seg, uint16_t off)
{
    // A string without a delimiter ends after one segment.
    for(unsigned n = 0; n < 0x10000; n++)
    {
        uint8_t c = memory[(PARA(seg) + off++) & 0xFFFFF];
        if(c == st.delim)
            break;
        con_add(c);
    }
    con_flush();
}

static void print_block(uint16_t seg, uint16_t ccb)
{
    uint8_t b[4];
    seg_get(b, seg, ccb, 4);
    uint16_t off = b[0] | b[1] << 8, len = b[2] | b[3] << 8;
    while(len--)
        con_add(memory[(PARA(seg) + off++) & 0xFFFFF]);
    con_flush();
}

static void read_line(uint16_t seg, uint16_t off)
{
    static uint8_t buf[258];
    seg_get(buf, seg, off, 1);
    buf[1] = 0;
    sys_ptr(10, buf);
    seg_put(seg, (uint16_t)(off + 1), buf + 1, 1 + buf[1]);
}

// --- Files ------------------------------------------------------------------

static void next_random(uint8_t *fcb)
{
    if(!++fcb[33] && !++fcb[34])
        fcb[35]++;
}

// How many bytes of an FCB a function may change
static unsigned fcb_out(unsigned func)
{
    switch(func)
    {
    case 33:
    case 34:
    case 35:
    case 36:
    case 40:
    case 42:
    case 43: return 36;
    default: return 33;
    }
}

static unsigned file_call(unsigned func, uint8_t *fcb)
{
    int reads = func == 20 || func == 33;
    int writes = func == 21 || func == 34 || func == 40;
    uint16_t off = st.dma_off;
    unsigned al = 0;

    if(!reads && !writes)
        return (uint8_t)sys_ptr(func, fcb);

    int random = func != 20 && func != 21;
    uint8_t number[3];
    memcpy(number, fcb + 33, 3);
    for(unsigned n = 0; n <= st.multi; n++)
    {
        if(writes)
            seg_get(rec, st.dma_seg, off, 128);
        al = (uint8_t)sys_ptr(func, fcb);
        if(al)
            break;
        if(reads)
            seg_put(st.dma_seg, off, rec, 128);
        off += 128;
        if(random)
            next_random(fcb);
    }
    if(random)
        memcpy(fcb + 33, number, 3);
    return al;
}

// C-functions 42 and 43 for several records: all of them, or none.
static unsigned lock_records(unsigned func, uint8_t *fcb)
{
    uint8_t number[3];
    memcpy(number, fcb + 33, 3);
    unsigned al = 0, n;
    for(n = 0; n <= st.multi; n++)
    {
        al = (uint8_t)sys_ptr(func, fcb);
        if(al)
            break;
        next_random(fcb);
    }
    memcpy(fcb + 33, number, 3);
    if(al && func == 42)
    {
        while(n--)
        {
            sys_ptr(43, fcb);
            next_random(fcb);
        }
        memcpy(fcb + 33, number, 3);
    }
    return al;
}

static unsigned file_function(unsigned func, uint16_t seg, uint16_t off)
{
    uint8_t fcb[36];
    seg_get(fcb, seg, off, 36);
    unsigned al =
        func == 42 || func == 43 ? lock_records(func, fcb) : file_call(func, fcb);
    seg_put(seg, off, fcb, fcb_out(func));
    return al;
}

static unsigned search(unsigned func, uint16_t seg, uint16_t off)
{
    if(func == 17)
        seg_get(st.search_fcb, seg, off, 36);
    unsigned al = (uint8_t)sys_ptr(func, st.search_fcb);
    if(al != 0xFF)
        seg_put(st.dma_seg, st.dma_off, rec, 128);
    if(func == 17)
        seg_put(seg, off, st.search_fcb, 33);
    return al;
}

// --- Date and time ----------------------------------------------------------

static uint8_t to_bcd(uint8_t v)
{
    return (v / 10) << 4 | v % 10;
}

static uint8_t from_bcd(uint8_t v)
{
    return (v >> 4) * 10 + (v & 15);
}

static void set_time(uint16_t seg, uint16_t off)
{
    uint8_t p[4];
    seg_get(p, seg, off, 4);
    struct sys_time t = {{p[0], p[1]}, from_bcd(p[2]), from_bcd(p[3]), 0};
    sys_ptr(104, &t);
}

// C-function 105 (4 bytes, returns the seconds) and 155 (5 bytes)
static unsigned get_time(uint16_t seg, uint16_t off, unsigned size)
{
    struct sys_time t = {{0, 0}, 0, 0, 0};
    sys_ptr(105, &t);
    uint8_t p[5] = {t.days[0], t.days[1], to_bcd(t.hour), to_bcd(t.min), to_bcd(t.sec)};
    seg_put(seg, off, p, size);
    return p[4];
}

// --- System -----------------------------------------------------------------

static unsigned set_user(uint8_t user)
{
    if(user == 0xFF)
        return (uint8_t)sys_call(32, 0xFF, 0);
    sys_call(32, user & 31, 0);
    // Without the privilege nothing changes.
    return (uint8_t)sys_call(32, 0xFF, 0) == (user & 31) ? 0 : 0xFF;
}

static uint16_t my_node(void)
{
    struct sys_node node = {0, 0, 0, 0, 0};
    sys_ptr(230, &node);
    return node.unit;
}

static unsigned memory_function(unsigned func, uint16_t seg, uint16_t off)
{
    uint8_t mcb[5];
    seg_get(mcb, seg, off, 5);
    struct region r = {mcb[0] | mcb[1] << 8, mcb[2] | mcb[3] << 8, mcb[4]};
    cpuSetCX(0);
    if(func == 57)
        return mem_free(&r, seg + (off >> 4));

    int absolute = func == 54 || func == 56;
    unsigned al = func <= 54 ? mem_alloc_max(&r, absolute) : mem_alloc(&r, absolute);
    if(!al)
    {
        uint8_t out[5] = {r.base, r.base >> 8, r.len, r.len >> 8, r.ext};
        seg_put(seg, off, out, 5);
    }
    return al;
}

static unsigned load_program(uint16_t seg, uint16_t off)
{
    uint8_t fcb[36];
    seg_get(fcb, seg, off, 33);
    memset(fcb + 33, 0, 3);
    unsigned page = load_cmd(fcb);
    sys_ptr(16, fcb);
    cpuSetCX(0);
    return page;
}

// C-function 47.  The kernel restores the user number when EMU86 ends, so a
// user number to be kept goes in front of the command line.
static void chain(uint8_t keep)
{
    char line[3 + 1 + 128 + 1];
    unsigned n = 0;
    if(keep == 0xFF)
    {
        uint8_t user = sys_call(32, 0xFF, 0);
        if(user != st.start_user)
        {
            line[n++] = '\\';
            if(user >= 10)
                line[n++] = '0' + user / 10;
            line[n++] = '0' + user % 10;
            line[n++] = ':';
        }
        if(n && memory[(PARA(st.dma_seg) + st.dma_off) & 0xFFFFF] != '\\')
            line[n++] = '\\';
    }
    for(unsigned i = 0; i < 127 && n < sizeof(line) - 1; i++)
    {
        uint8_t c = memory[(PARA(st.dma_seg) + (uint16_t)(st.dma_off + i)) & 0xFFFFF];
        if(!c)
            break;
        line[n++] = c;
    }
    line[n] = 0;
    sys_ptr(150, line);
    end_program(keep == 0xFF);
}

static uint16_t c_call(unsigned func, uint16_t seg, uint16_t dx);

// Track and sector of the simulated BIOS go to the file $.DSK.
static unsigned bios_disk(unsigned func)
{
    struct tfcn_regs r = {.cl = 20, .dl = (uint8_t)sys_call(25, 0, 0)};
    uint8_t fcb[36] = {0, '$', ' ', ' ', ' ', ' ', ' ', ' ', ' ', 'D', 'S', 'K'};
    if(kernel_tfcn(&r, 0))
        return 0xFF;
    uint32_t number =
        (uint32_t)st.bios_track * ((r.bl | r.bh << 8) << (r.al & 7)) + st.bios_sector;
    unsigned al = (uint8_t)sys_ptr(15, fcb);
    if(al)
        return al;
    fcb[33] = number;
    fcb[34] = number >> 8;
    fcb[35] = number >> 16;
    return file_call(func, fcb);
}

// C-function 50
static uint16_t bios_call(uint16_t seg, uint16_t off)
{
    uint8_t p[3];
    seg_get(p, seg, off, 3);
    uint16_t cx = p[1] | p[2] << 8;
    switch(p[0])
    {
    case 0:
    case 1: end_program(0);
    case 2: return c_call(11, seg, cx);
    case 3:
    case 7: return c_call(3, seg, cx);
    case 4:
    case 6: return c_call(4, seg, cx);
    case 5: return c_call(5, seg, cx);
    case 8: st.bios_track = 0; return 0;
    case 9: return c_call(14, seg, cx) - 1;
    case 10: st.bios_track = cx; return 0;
    case 11: st.bios_sector = cx - 1; return 0;
    case 12: return c_call(26, seg, cx);
    case 13: return bios_disk(33);
    case 14: return bios_disk(34);
    case 15: return 0xFF;
    case 16: return cx + 1;
    case 17: return c_call(51, seg, cx);
    case 18: cpuSetES(SYS_SEG); return SYS_MEMTBL;
    case 19: return c_call(7, seg, cx);
    case 20: return c_call(8, seg, cx);
    default: return 0;
    }
}

// --- Dispatcher -------------------------------------------------------------

static uint16_t c_call(unsigned func, uint16_t seg, uint16_t dx)
{
    uint8_t dl = dx;
    switch(func)
    {
    case 0:
    case 143: end_program(0);
    case 1:
    case 3:
    case 11: return (uint8_t)sys_call(func, 0, 0);
    case 2:
    case 4: sys_call(func, dl, 0); return 0;
    case 6: return (uint8_t)sys_call(6, dl, 0);
    case 7: return st.iobyte;
    case 8: st.iobyte = dl; return 0;
    case 9: print_string(seg, dx); return 0;
    case 10: read_line(seg, dx); return 0;
    case 12:
        cpuSetDX(my_node());
        cpuSetES(SYS_SEG);
        return 0x31;
    case 13: st.dma_off = 0x80; return 0;
    case 14: return (uint8_t)sys_call(14, dl & 15, 0);
    case 15:
    case 16:
    case 19:
    case 20:
    case 21:
    case 22:
    case 23:
    case 30:
    case 33:
    case 34:
    case 35:
    case 36:
    case 40:
    case 42:
    case 43:
    case 102: return file_function(func, seg, dx);
    case 17:
    case 18: return search(func, seg, dx);
    case 24:
    case 29: return sys_call(func, 0, 0);
    case 25: return (uint8_t)sys_call(25, 0, 0);
    case 26: st.dma_off = dx; return 0;
    case 28: return (uint8_t)sys_call(28, 0, 0);
    case 31:
    {
        uint8_t dpb[16] = {0};
        sys_ptr(31, dpb);
        seg_put(SYS_SEG, SYS_DPB, dpb, sizeof(dpb));
        cpuSetES(SYS_SEG);
        return SYS_DPB;
    }
    case 32: return set_user(dl);
    case 37: return (uint8_t)sys_call(37, dx, 0);
    case 44: st.multi = (dl - 1) & 0x7F; return 0;
    case 46:
        sys_call(46, dl, 0);
        seg_put(st.dma_seg, st.dma_off, rec, 3);
        return 0;
    case 47: chain(dl); return 0;
    case 50: return bios_call(seg, dx);
    case 51: st.dma_seg = dx; return 0;
    case 52: cpuSetES(st.dma_seg); return st.dma_off;
    case 53:
    case 54:
    case 55:
    case 56:
    case 57: return memory_function(func, seg, dx);
    case 58: mem_init(); return 0;
    case 59: return load_program(seg, dx);
    case 104: set_time(seg, dx); return 0;
    case 105: return get_time(seg, dx, 4);
    case 107: seg_put(seg, dx, "\0\0\0\0\0", 6); return 0;
    case 108: return sys_call(108, dx, 0);
    case 110:
        if(dx == 0xFFFF)
            return st.delim;
        st.delim = dl;
        sys_call(110, dl, 0);
        return 0;
    case 111: print_block(seg, dx); return 0;
    case 141: sys_call(141, dx, 0); return 0;
    case 142: sys_call(142, 0, 0); return 0;
    case 152:
    {
        uint8_t p[4];
        uint16_t end;
        seg_get(p, seg, dx, 4);
        uint16_t bx = parse_name(seg, p[0] | p[1] << 8, p[2] | p[3] << 8, &end);
        cpuSetCX(0);
        cpuSetDX(end);
        return bx;
    }
    case 153: return my_node() & 0xFF;
    case 155: get_time(seg, dx, 5); return 0;
    // 5, 112, 159, 160 and 161 are for the printer: the Zig kernel has no
    // printing yet and discards the output.  27 returns 0 in TurboDOS, too.
    // 134 to 140 are the queues of the optional module QUEMGR.
    default: return 0;
    }
}

void c_function(void)
{
    uint16_t bx = c_call(cpuGetCX() & 0xFF, cpuGetDS(), cpuGetDX());
    cpuSetAX(bx);
    cpuSetBX(bx);
}
