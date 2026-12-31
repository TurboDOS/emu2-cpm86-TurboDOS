// EMU86: start and end of a program, and what cpu.c needs from its host.
#include "emu86.h"

uint8_t memory[0x100000];
volatile int exit_cpu;
struct state st;
uint8_t rec[128] __attribute__((aligned(16)));

// --- End of a program -------------------------------------------------------

void message(const char *s)
{
    while(*s)
        sys_call(2, (uint8_t)*s++, 0);
}

static void hex(unsigned v, int digits)
{
    while(digits--)
        sys_call(2, (uint8_t) "0123456789ABCDEF"[(v >> (4 * digits)) & 15], 0);
}

void end_program(int keep_drive)
{
    // The kernel closes the files and restores the user number.
    if(!keep_drive)
        sys_call(14, st.start_drive, 0);
    sys_call(0, 0, 0);
    for(;;)
        ;
}

void fail(const char *msg)
{
    if(msg)
    {
        message(msg);
        message("\r\n");
    }
    sys_call(249, 0, 0); // no more commands from do-files
    sys_call(150, 0, 0); // or from the command line
    end_program(0);
}

// --- For cpu.c --------------------------------------------------------------

// Address of the instruction that caused the interrupt
static void fail_at(const char *msg, int num)
{
    message("\r\nEMU86: ");
    message(msg);
    if(num >= 0)
        hex(num, 2);
    message(" at ");
    hex(cpuGetStack(2), 4);
    message(":");
    hex(cpuGetStack(0), 4);
    fail("");
}

void bios_routine(unsigned num)
{
    switch(num)
    {
    case INT_CFCN: c_function(); break;
    case INT_TFCN: t_function(); break;
    case INT_EXIT: end_program(0);
    case 0: fail_at("divide error", -1); break;
    case 6: fail_at("invalid instruction", -1); break;
    default: fail_at("program needs interrupt ", num); break;
    }
}

// There are no devices.
uint8_t read_port(unsigned port)
{
    (void)port;
    return 0xFF;
}

void write_port(unsigned port, uint8_t value)
{
    (void)port;
    (void)value;
}

// Only for things that cpu.c can't do.  Its texts have no arguments that
// matter here.
void print_error(const char *format, ...)
{
    (void)format;
    fail("\r\nEMU86: instruction not supported");
}

// --- Start of a program -----------------------------------------------------

static void init_system(void)
{
    memset(&st, 0, sizeof(st));
    memset(memory, 0, PARA(TPA_SEG));
    for(int i = 0; i < 256; i++)
        put16(i * 4, i); // 0000:NN
    uint32_t t = PARA(SYS_SEG) + SYS_MEMTBL;
    memory[t] = 1;
    put16(t + 1, TPA_SEG);
    put16(t + 3, TPA_END - TPA_SEG);
    mem_init();

    st.delim = '$';
    st.start_drive = sys_call(25, 0, 0);
    st.start_user = sys_call(32, 0xFF, 0);
    sys_ptr(26, rec);
}

// Finds the program and its command tail.  The kernel gives the file for
// "PROG ARGS"; in "EMU86 PROG ARGS" it's the first word.
static int get_command(uint8_t *fcb, const uint8_t **tail, unsigned *len)
{
    memset(fcb, 0, 36);
    *tail = kernel_page + PAGE_TAIL + 1;
    *len = kernel_page[PAGE_TAIL];
    if(kernel_page[KPAGE_CMD + 1])
    {
        memcpy(fcb, kernel_page + KPAGE_CMD, 12);
        return 1;
    }

    // Parsed in the unused stack area
    uint16_t str = SYS_STACK, buf = SYS_STACK + 0x100, end;
    seg_put(SYS_SEG, str, *tail, *len);
    uint16_t bx = parse_name(SYS_SEG, str, buf, &end);
    seg_get(fcb, SYS_SEG, buf, 12);
    memset(memory + PARA(SYS_SEG) + str, 0, 0x110);
    if(bx == 0xFFFF || fcb[1] == ' ' || memchr(fcb + 1, '?', 11))
        return 0;
    if(fcb[9] == ' ')
        memcpy(fcb + 9, "CMD", 3);
    *tail += end - str;
    *len -= end - str;
    return 1;
}

static int open_file(uint8_t *fcb)
{
    fcb[6] |= 0x80; // read-only
    return (uint8_t)sys_ptr(15, fcb) == 0;
}

// The kernel may have found the file in the root directory of its drive.
static int open_command(uint8_t *fcb)
{
    if(open_file(fcb))
        return 1;

    struct sys_cwd cwd;
    memset(&cwd, 0, sizeof(cwd));
    cwd.drv = fcb[0];
    if((uint16_t)sys_ptr(233, &cwd) || !cwd.path[0] || !cwd.path[1])
        return 0;
    char path[2 + sizeof(cwd.path) + 1] = {'A' + cwd.drv - 1, ':', '/'};
    if((uint16_t)sys_ptr(232, path))
        return 0;
    int ok = open_file(fcb);
    for(unsigned i = 0; i < sizeof(cwd.path); i++)
        path[2 + i] = cwd.path[i] == '\\' ? '/' : cwd.path[i];
    sys_ptr(232, path);
    return ok;
}

int main(void)
{
    static uint8_t fcb[36];
    const uint8_t *tail;
    unsigned len;

    init_system();
    if(!get_command(fcb, &tail, &len))
        fail("EMU86 runs .CMD programs. Usage: EMU86 PROGRAM {ARGUMENTS}");
    if(!open_command(fcb))
        fail("EMU86: program not found");
    unsigned page = load_cmd(fcb);
    sys_ptr(16, fcb);
    if(page == 0xFFFF)
        fail("Program load unsuccessful");

    init_cpu();
    set_tail(page, tail, len);
    start_cmd(page);
    execute();
    end_program(0);
}
