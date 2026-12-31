#if !defined(INCLUDE_EMU86_H)
#define INCLUDE_EMU86_H
// EMU86: runs TurboDOS and CP/M-86 .CMD programs on a TurboDOS-Zig kernel.
//
// The 8086 is emu2's src/cpu.c.  The files in this directory are all that a
// program sees of TurboDOS: the loader, the memory manager and the C- and
// T-functions, which are passed on to the system calls of the Zig kernel.
// See emu86/README.md.

#include "../src/emu.h"
#include "../src/os.h"
#include <stddef.h>
#include <stdint.h>

#define PARA(seg) (((uint32_t)(seg) << 4) & 0xFFFFF)

// --- Memory layout (paragraphs) ---------------------------------------------
// 0000:0000  interrupt vectors, each 0000:NN, where cpu.c calls bios_routine(NN)
// 0040:0000  the system data segment (ES of C-function 12)
// 0080:0000  memory for programs, up to 640 KB
#define SYS_SEG 0x0040
#define TPA_SEG 0x0080
#define TPA_END 0xA000

// Offsets in the system data segment
#define SYS_MEMTBL 0x0000 // count, base, length
#define SYS_DPB    0x0010 // C-function 31
#define SYS_STACK  0x0200 // initial stack of a program, 96 bytes
#define STACK_SIZE 96

// The return address on a program's first stack is 0000:INT_EXIT, so a far
// return ends the program.
#define INT_EXIT 0xDE
#define INT_TFCN 0xDF
#define INT_CFCN 0xE0

#define PAGE_FCB1 0x5C
#define PAGE_FCB2 0x6C
#define PAGE_TAIL 0x80

// --- System calls of the kernel ---------------------------------------------
// sys.c has the real one, tests/test_emu86.c another.
uintptr_t sys_call(unsigned func, uintptr_t a0, uintptr_t a1);

static inline uintptr_t sys_ptr(unsigned func, void *p)
{
    return sys_call(func, (uintptr_t)p, 0);
}

// The kernel's own base page: FCBs, command tail, and at KPAGE_CMD the drive
// and name of the .CMD file for which the kernel started EMU86.
extern const uint8_t kernel_page[256];
#define KPAGE_CMD 0x40

// Function 262: a T-function with its registers.
struct tfcn_regs
{
    uint8_t cl, ch, dl, dh, bl, bh, al, rsvd;
};

// Functions 104 and 105, all binary
struct sys_time
{
    uint8_t days[2]; // 1 = 1978-01-01
    uint8_t hour, min, sec;
};

// Function 230
struct sys_node
{
    uint16_t origin, unit;
    uint8_t version, priv;
    uint16_t rsvd;
};

// Function 231
struct sys_alloc
{
    uint8_t drv, blksiz, dirblks, rsvd;
    uint16_t total, free;
};

// Function 233
struct sys_cwd
{
    uint8_t drv, rsvd[3];
    char path[124];
};

// Function 241
struct sys_usrfn
{
    uint8_t ch, bl, bh, rsvd;
    uint16_t dx, ax_out, bx_out, cx_out, dx_out, rsvd2;
    uintptr_t buf;
};

// --- State of the running program -------------------------------------------
struct state
{
    uint16_t dma_seg, dma_off;
    uint8_t multi;       // C-function 44: records - 1
    uint8_t iobyte;      // C-functions 7 and 8
    uint8_t delim;       // C-function 110
    uint8_t start_drive; // restored at the end
    uint8_t start_user;
    uint16_t bios_track, bios_sector; // C-function 50
    uint8_t search_fcb[36];           // C-functions 17 and 18
};
extern struct state st;

// Record buffer: the kernel's DMA address always points to it.
extern uint8_t rec[128];

// --- memmgr.c: C-functions 53 to 58 -----------------------------------------
struct region
{
    uint16_t base, len;
    uint8_t ext;
};
struct mem_state
{
    struct region avail[8], used[8];
    uint8_t level;
};
extern struct mem_state mm;

void mem_init(void);
// C-functions 53 (absolute = 0) and 54 (absolute = 1): 0, or 0xFF
uint8_t mem_alloc_max(struct region *r, int absolute);
// C-functions 55 and 56
uint8_t mem_alloc(struct region *r, int absolute);
// C-function 57; owner is the paragraph of the memory control block
uint8_t mem_free(const struct region *r, uint16_t owner);

// --- loader.c ---------------------------------------------------------------
// Loads an opened .CMD file.  Returns the paragraph of its base page, or
// 0xFFFF.  Does not close the file.
unsigned load_cmd(uint8_t *fcb);
// Fills the FCBs and the command tail of a base page.
void set_tail(uint16_t page, const uint8_t *tail, unsigned len);
// Sets the registers and the stack for a loaded program.
void start_cmd(uint16_t page);

// --- parse.c ----------------------------------------------------------------
// C-function 152 on a segment of the emulated memory.  Returns BX, and the
// address of the delimiter in *end.
uint16_t parse_name(uint16_t seg, uint16_t str, uint16_t fcb, uint16_t *end);
int upper(int c);

// --- functions.c, tfunctions.c ----------------------------------------------
void c_function(void);
void t_function(void);
// Reads and writes with 16-bit offsets that wrap around in the segment.
void seg_get(void *dst, uint16_t seg, uint16_t off, unsigned len);
void seg_put(uint16_t seg, uint16_t off, const void *src, unsigned len);
// Does a T-function in the kernel.  Returns 0 if the kernel did it.
int kernel_tfcn(struct tfcn_regs *r, void *fcb);

// --- main.c -----------------------------------------------------------------
void message(const char *s);
// Ends the program.  keep_drive: the drive stays as the program left it.
NORETURN void end_program(int keep_drive);
// Ends it because it can't go on: also cancels the rest of the command line.
NORETURN void fail(const char *msg);
#endif
