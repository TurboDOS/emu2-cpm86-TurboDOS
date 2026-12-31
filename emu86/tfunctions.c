// T-functions, INT 223: function in CL, arguments and results in registers.
#include "emu86.h"

int kernel_tfcn(struct tfcn_regs *r, void *fcb)
{
    return sys_call(262, (uintptr_t)r, (uintptr_t)fcb) != 0;
}

// Days from 31 December 1947 to 31 December 1977
#define CPM_DAYS 10958

static void set_time(void)
{
    uint16_t days = cpuGetBX() - CPM_DAYS, dx = cpuGetDX();
    struct sys_time t = {
        {(uint8_t)days, days >> 8}, dx >> 8, (uint8_t)dx, cpuGetCX() >> 8};
    sys_ptr(104, &t);
}

// The kernel's registers, set by the program and returned to it
static void pass_on(uint16_t cx, uint16_t dx, uint16_t bx, uint8_t error)
{
    struct tfcn_regs r = {cx, cx >> 8, dx, dx >> 8, bx, bx >> 8, 0, 0};
    if(kernel_tfcn(&r, 0))
    {
        cpuSetAX(error);
        return;
    }
    cpuSetAX(r.al);
    cpuSetBX(r.bl | r.bh << 8);
    cpuSetCX(r.cl | r.ch << 8);
    cpuSetDX(r.dl | r.dh << 8);
}

// T-functions 44 to 49, with an FCB.  46 to 49 have a number or two at the
// DMA address.
static unsigned file_function(unsigned func)
{
    uint8_t fcb[36];
    uint16_t cx = cpuGetCX(), bx = cpuGetBX();
    uint16_t seg = cpuGetDS(), off = cpuGetDX();
    struct tfcn_regs r = {cx, cx >> 8, 0, 0, bx, bx >> 8, 0, 0};
    int long_fcb = func == 44 && (uint8_t)bx == 0xFF;
    seg_get(fcb, seg, off, 36);
    if(func >= 46)
        seg_get(rec, st.dma_seg, st.dma_off, 8);
    if(kernel_tfcn(&r, fcb))
        return 0xFF;
    seg_put(seg, off, fcb, long_fcb ? 36 : 33);
    if(func == 49 && r.al == 0)
        seg_put(st.dma_seg, st.dma_off, rec, 4);
    return r.al;
}

// T-function 18: the length and the text, or DX = 0
static void send_line(uint16_t seg, uint16_t off)
{
    char line[160];
    uint8_t len;
    if(!off)
    {
        sys_call(150, 0, 0);
        return;
    }
    seg_get(&len, seg, off, 1);
    if(len > sizeof(line) - 1)
        len = sizeof(line) - 1;
    seg_get(line, seg, (uint16_t)(off + 1), len);
    line[len] = 0;
    sys_ptr(150, line);
}

static unsigned do_file(uint16_t seg, uint16_t off)
{
    uint8_t fcb[36];
    if(!off)
        return (uint8_t)sys_call(249, 0, 0);
    seg_get(fcb, seg, off, 36);
    return (uint8_t)sys_ptr(249, fcb);
}

static unsigned disk_info(uint8_t drive)
{
    struct sys_alloc a = {drive & 15, 0, 0, 0, 0, 0};
    if((uint16_t)sys_ptr(231, &a))
        return 0xFF;
    cpuSetCX((cpuGetCX() & 0xFF00) | a.dirblks);
    cpuSetDX(a.free);
    cpuSetBX(a.total);
    return a.blksiz;
}

static unsigned user_function(void)
{
    uint16_t bx = cpuGetBX();
    struct sys_usrfn u = {cpuGetCX() >> 8, bx, bx >> 8, 0, cpuGetDX(), 0, 0, 0, 0, 0,
                          (uintptr_t)rec};
    seg_get(rec, st.dma_seg, st.dma_off, 128);
    if((uint16_t)sys_ptr(241, &u) == 0xFFFF)
        return 0xFF;
    seg_put(st.dma_seg, st.dma_off, rec, 128);
    cpuSetBX(u.bx_out);
    cpuSetCX(u.cx_out);
    cpuSetDX(u.dx_out);
    return u.ax_out & 0xFF;
}

static unsigned physical_disk(uint16_t seg, uint16_t off)
{
    uint8_t op;
    seg_get(&op, seg, off, 1);
    return op == 3 ? 0 : 0xFF; // "not ready", or failed
}

void t_function(void)
{
    uint16_t bx = cpuGetBX(), cx = cpuGetCX(), dx = cpuGetDX(), ds = cpuGetDS();
    unsigned func = cx & 0xFF, al = 0;
    switch(func)
    {
    case 2: sys_call(141, dx, 0); break;
    // 7 and 8 set the addresses of routines for disk errors and aborts.  The
    // kernel ends the program instead, as without them.
    case 9: set_time(); break;
    case 10:
    case 11:
    case 20:
    case 21:
    case 23:
    case 24:
    case 25:
    case 26:
    case 42:
        pass_on(cx, dx, bx, func == 10 || func == 20 || func == 24 ? 0 : 0xFF);
        return;
    case 12:
    {
        // Release 1.44 has no serial number.
        struct sys_node node = {0, 0, 0, 0, 0};
        sys_ptr(230, &node);
        cpuSetBX(0);
        cpuSetDX(0);
        cpuSetCX(node.priv << 8 | node.version);
        break;
    }
    case 13:
    {
        struct tfcn_regs r = {.cl = 13, .dl = dx};
        kernel_tfcn(&r, 0);
        break;
    }
    case 14: al = 0xFF; break;
    case 16: al = do_file(ds, dx); break;
    case 18: send_line(ds, dx); break;
    case 19: al = disk_info(dx); break;
    case 22: al = physical_disk(ds, dx); break;
    case 27: cpuSetBX(0); break; // printer 0: output is discarded
    case 29:
    case 30: al = 0xFF; break;
    case 38: al = 0xFF; break; // no comm channel
    case 41: al = user_function(); break;
    case 44:
    case 45:
    case 46:
    case 47:
    case 48:
    case 49: al = file_function(func); break;
    default: break;
    }
    cpuSetAX(al);
}
