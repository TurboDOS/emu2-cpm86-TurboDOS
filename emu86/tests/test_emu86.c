// Tests of EMU86 on this machine: the loader, the memory manager, the file
// name parser and the functions, with a small stand-in for the kernel.
#include "../emu86.h"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/utils.h"

// The build renames main() of main.c, and exit(), with which cpu.c ends a
// program of the 8080 model.
int emu86_main(void);

static int checks, failures;
#define CHECK(cond) check((cond) != 0, #cond, __LINE__)
static void check(int ok, const char *text, int line)
{
    checks++;
    if(!ok)
    {
        failures++;
        fprintf(stderr, "test_emu86.c:%d: failed: %s\n", line, text);
    }
}

// --- Stand-in for the kernel ------------------------------------------------

uint8_t test_page[256];
extern const uint8_t kernel_page[256] __attribute__((alias("test_page")));

static jmp_buf ended;
static uint8_t file[65536]; // the only file, PROG.CMD on drive A
static unsigned file_records;
static unsigned file_size_limit = sizeof(file) / 128;
static char out[4096];
static unsigned out_len;
static char line[160];
static int line_set;
static uint8_t drive, user, delim;
static uint8_t *dma;
static struct tfcn_regs last_t;
static int locked[16];

static void put_out(int c)
{
    if(out_len < sizeof(out) - 1)
        out[out_len++] = c;
    out[out_len] = 0;
}

static unsigned rnd(const uint8_t *fcb)
{
    return fcb[33] | fcb[34] << 8 | fcb[35] << 16;
}

static unsigned record_io(int write, unsigned n)
{
    if(n >= file_size_limit)
        return write ? 2 : 1;
    if(!write && n >= file_records)
        return 1;
    if(write)
    {
        memcpy(file + n * 128, dma, 128);
        if(n >= file_records)
            file_records = n + 1;
    }
    else
        memcpy(dma, file + n * 128, 128);
    return 0;
}

uintptr_t sys_call(unsigned func, uintptr_t a0, uintptr_t a1)
{
    uint8_t *p = (uint8_t *)a0;
    switch(func)
    {
    case 0: longjmp(ended, 1);
    case 2: put_out((int)a0); return 0;
    case 9:
        while(*p != delim)
            put_out(*p++);
        return 0;
    case 10: memcpy(p + 1, "\5hello", 6); return 0;
    case 14: drive = a0; return 0;
    case 15:
        return memcmp(p + 1, "PROG    ", 5) && memcmp(p + 1, "$       ", 8) ? 0xFF
                                                                            : (p[32] = 0);
    case 16: return 0;
    case 17: memset(dma, 0xE5, 128); return 2;
    case 18: return 0xFF;
    case 20: return record_io(0, p[32]) ? 1 : (p[32]++, 0);
    case 21: return record_io(1, p[32]) ? 2 : (p[32]++, 0);
    case 25: return drive;
    case 26: dma = p; return 0;
    case 31: memset(p, 0x11, 16); return 0;
    case 32:
        if(a0 != 0xFF)
            user = a0;
        return user;
    case 33: p[32] = rnd(p); return record_io(0, rnd(p));
    case 34: p[32] = rnd(p); return record_io(1, rnd(p));
    case 42:
        if(rnd(p) >= 16 || locked[rnd(p)])
            return 8;
        locked[rnd(p)] = 1;
        return 0;
    case 43: locked[rnd(p)] = 0; return 0;
    case 105: memcpy(p, "\x34\x12\x17\x3B\x09", 5); return 9;
    case 110: delim = a0; return 0;
    case 150:
        line_set = a0 != 0;
        if(a0)
            snprintf(line, sizeof(line), "%s", (char *)a0);
        return 0;
    case 230: ((struct sys_node *)a0)->unit = 0x0123; return 0;
    case 233: return 0xFF;
    case 241:
    {
        struct sys_usrfn *u = (struct sys_usrfn *)a0;
        u->ax_out = u->ch;
        u->bx_out = u->bl | u->bh << 8;
        u->cx_out = 0x4343;
        u->dx_out = u->dx + 1;
        ((uint8_t *)u->buf)[0]++;
        return 0;
    }
    case 249: return 0;
    case 262:
    {
        struct tfcn_regs *r = (struct tfcn_regs *)a0;
        last_t = *r;
        if(r->cl == 20)
        {
            r->al = 2;
            r->bl = 32;
            r->bh = 0;
            return 0;
        }
        if(r->cl == 49)
        {
            memcpy(dma, "\1\2\3\4", 4);
            r->al = 0;
            ((uint8_t *)a1)[32] = 7;
            return 0;
        }
        return (uintptr_t)-1;
    }
    default: return 0;
    }
}

// The parts of sys.c that cpu.c calls
void emu86_exit(int code)
{
    (void)code;
    end_program(0);
}
void emu_get_time(EMU_CLOCK_TYPE *ret)
{
    memset(ret, 0, sizeof(*ret));
}
void emu_advance_time(int us, EMU_CLOCK_TYPE *tm)
{
    (void)us, (void)tm;
}
int emu_compare_time(EMU_CLOCK_TYPE *target)
{
    (void)target;
    return 1;
}

// --- Programs ---------------------------------------------------------------

static void group(int i, int type, unsigned len, unsigned base, unsigned min,
                  unsigned max)
{
    uint8_t *d = file + 9 * i;
    unsigned v[4] = {len, base, min, max};
    d[0] = type;
    for(int k = 0; k < 4; k++)
    {
        d[1 + 2 * k] = v[k];
        d[2 + 2 * k] = v[k] >> 8;
    }
}

// Runs EMU86 with the file and a command tail as the kernel would.
static void run(const char *tail)
{
    memset(test_page, 0, 256);
    memcpy(test_page + KPAGE_CMD, "\1PROG    CMD", 12);
    test_page[PAGE_TAIL] = strlen(tail);
    memcpy(test_page + PAGE_TAIL + 1, tail, strlen(tail));
    out_len = out[0] = 0;
    line_set = 0;
    delim = '$';
    if(!setjmp(ended))
        emu86_main();
}

static void new_file(unsigned records)
{
    memset(file, 0, sizeof(file));
    file_records = records;
}

static void test_small_model(void)
{
    // MOV DX,=0x100; MOV CL,=9; INT 0xE0; MOV AX,CS; RETF
    static const uint8_t code[] = {0xBA, 0, 1, 0xB1, 9, 0xCD, 0xE0, 0xCB};
    new_file(6);
    group(0, 1, 8, 0, 8, 0);
    group(1, 2, 32, 0, 0x100, 0x800);
    memcpy(file + 128, code, sizeof(code));
    strcpy((char *)file + 256 + 0x100, "It works$no");
    drive = 0;
    run(" one:x.y, b:two.txt /q");
    CHECK(!strcmp(out, "It works"));

    unsigned page = cpuGetDS();
    uint8_t *p = memory + page * 16;
    CHECK(p[0] == 0x7F && p[1] == 0 && p[2] == 0 && p[5] == 0);
    CHECK(get16(page * 16 + 6) == 0x7FFF); // 0x800 paragraphs
    CHECK(get16(page * 16 + 9) == page);
    CHECK(p[0x80] == 22 && !memcmp(p + 0x81, " ONE:X.Y, B:TWO.TXT /Q", 23));
    CHECK(cpuGetSS() == SYS_SEG);

    run(" a:x.y b:two.txt /q");
    p = memory + cpuGetDS() * 16;
    CHECK(!memcmp(p + 0x5C, "\1X       Y  ", 12));
    CHECK(!memcmp(p + 0x6C, "\2TWO     TXT", 12));
}

static void test_8080_model(void)
{
    // MOV DL,[0x82]; MOV CL,=2; INT 0xE0; XOR AX,AX; JMP AX
    static const uint8_t code[] = {0x8A, 0x16, 0x82, 0,    0xB1, 2,
                                   0xCD, 0xE0, 0x31, 0xC0, 0xFF, 0xE0};
    new_file(5);
    group(0, 1, 0x20, 0, 0x20, 0);
    memcpy(file + 128 + 0x100, code, sizeof(code));
    run(" z");
    CHECK(!strcmp(out, "Z"));
    CHECK(memory[cpuGetDS() * 16 + 5] == 1);
    CHECK(cpuGetCS() == cpuGetDS());
}

// WordStar's WS.CMD has a code group that is longer than the file.
static void test_short_file(void)
{
    // MOV DL,[0x82]; MOV CL,=2; INT 0xE0; XOR AX,AX; JMP AX
    static const uint8_t code[] = {0x8A, 0x16, 0x82, 0,    0xB1, 2,
                                   0xCD, 0xE0, 0x31, 0xC0, 0xFF, 0xE0};
    new_file(4); // 0x18 paragraphs of 0x9FB
    group(0, 1, 0x9FB, 0, 0xC6F, 0xFFF);
    memcpy(file + 128 + 0x100, code, sizeof(code));
    run(" s");
    CHECK(!strcmp(out, "S"));
    CHECK(get16(cpuGetDS() * 16) == 0xFFEF);
    CHECK(memory[cpuGetDS() * 16 + 0x180] == 0);
}

static void test_bad_files(void)
{
    new_file(0);
    run("");
    CHECK(strstr(out, "Program load unsuccessful"));
    new_file(1);
    group(0, 1, 0x20, 0, 0x20, 0); // no code
    run("");
    CHECK(strstr(out, "Program load unsuccessful"));
    new_file(4);
    group(0, 1, 0x20, 0, 0xFFFF, 0); // too large
    run("");
    CHECK(strstr(out, "Program load unsuccessful"));
    new_file(4);
    group(0, 2, 0x20, 0, 0x20, 0); // no code group
    run("");
    CHECK(strstr(out, "Program load unsuccessful"));
    new_file(1);
    memset(file, 0xFF, 128);
    run("");
    CHECK(strstr(out, "Program load unsuccessful"));

    static const uint8_t faults[][4] = {
        {0x31, 0xC9, 0xF7, 0xF1}, {0xCD, 0x10}, {0x0F, 0xFF}};
    static const char *const texts[] = {"divide error", "needs interrupt 10",
                                        "invalid instruction"};
    for(int i = 0; i < 3; i++)
    {
        new_file(2);
        group(0, 1, 8, 0, 8, 0);
        group(1, 2, 0, 0, 0x20, 0);
        memcpy(file + 128, faults[i], 4);
        run("");
        CHECK(strstr(out, texts[i]));
    }
}

static void test_fixups(void)
{
    new_file(4);
    group(0, 1, 8, 0, 8, 0);
    group(1, 2, 0x18, 0, 0x20, 0);
    file[0x7D] = 3;
    file[128 + 0x15] = 5; // word in the code group at 1:5
    static const uint8_t entry[] = {0x12, 1, 0, 5};
    memcpy(file + 3 * 128, entry, 4); // the code group gets the data base
    file[128] = 0xCB;
    run("");
    unsigned page = cpuGetDS();
    unsigned code = get16(page * 16 + 3);
    CHECK(get16(code * 16 + 0x15) == page + 5);
}

// --- Functions --------------------------------------------------------------

static unsigned c(unsigned cl, unsigned dx)
{
    cpuSetCX(cl);
    cpuSetDX(dx);
    c_function();
    return cpuGetBX();
}

static unsigned t(unsigned cl, unsigned dx, unsigned bx)
{
    cpuSetCX(cl);
    cpuSetDX(dx);
    cpuSetBX(bx);
    t_function();
    return cpuGetAX() & 0xFF;
}

#define SEG    0x2000
#define M(off) (memory + SEG * 16 + (off))

static void reset(void)
{
    new_file(8);
    run(""); // no code: leaves a clean state
    out_len = out[0] = 0;
    memset(M(0), 0, 0x10000);
    cpuSetDS(SEG);
    cpuSetCS(SEG);
    st.dma_seg = SEG;
    st.dma_off = 0x80;
}

static void test_files(void)
{
    reset();
    for(int i = 0; i < 8; i++)
        memset(file + i * 128, i + 1, 128);
    memcpy(M(0x200), "\0PROG    CMD", 12);
    CHECK(c(15, 0x200) == 0);
    c(26, 0x1000);
    CHECK(c(20, 0x200) == 0 && *M(0x1000) == 1 && *M(0x220) == 1);
    c(44, 3);
    CHECK(c(20, 0x200) == 0 && *M(0x1000) == 2 && *M(0x1100) == 4 && *M(0x1180) == 0);
    *M(0x221) = 6;
    CHECK(c(33, 0x200) == 1 && *M(0x1080) == 8 && *M(0x221) == 6); // two of three
    c(44, 1);
    memset(M(0x1000), 0x55, 128);
    *M(0x221) = 2;
    CHECK(c(34, 0x200) == 0 && file[2 * 128 + 127] == 0x55 && file[3 * 128] == 4);

    // The DMA address wraps in its segment.
    c(26, 0xFFC0);
    *M(0x221) = 0;
    CHECK(c(33, 0x200) == 0 && *M(0xFFFF) == 1 && *M(0x3F) == 1 && *M(0x10000) != 1);
    c(26, 0x1000);
    CHECK(c(52, 0) == 0x1000 && cpuGetES() == SEG);
    CHECK(c(17, 0x200) == 2 && *M(0x1000) == 0xE5);
    CHECK(c(18, 0) == 0xFF);

    // Locking takes all records or none.
    locked[5] = 1;
    c(44, 4);
    *M(0x221) = 2;
    CHECK(c(42, 0x200) == 8 && !locked[2] && !locked[4] && locked[5]);
    *M(0x221) = 1;
    CHECK(c(42, 0x200) == 0 && locked[1] && locked[4]);
    CHECK(c(43, 0x200) == 0 && !locked[1] && !locked[4]);
}

static void test_console(void)
{
    reset();
    strcpy((char *)M(0x300), "abc$def#");
    c(9, 0x300);
    CHECK(!strcmp(out, "abc"));
    c(110, '#');
    c(9, 0x300);
    CHECK(!strcmp(out, "abcabc$def"));
    CHECK(c(110, 0xFFFF) == '#');
    out_len = 0;
    static const uint8_t ccb[] = {0, 3, 8, 0};
    memcpy(M(0x400), ccb, 4);
    c(111, 0x400);
    CHECK(!strcmp(out, "abc$def#"));
    *M(0x500) = 20;
    c(10, 0x500);
    CHECK(*M(0x501) == 5 && !memcmp(M(0x502), "hello", 6));
}

static void test_system(void)
{
    reset();
    CHECK(c(12, 0) == 0x31 && cpuGetDX() == 0x0123 && cpuGetES() == SYS_SEG);
    CHECK(c(105, 0x600) == 0x09 && !memcmp(M(0x600), "\x34\x12\x23\x59\0", 5));
    c(155, 0x610);
    CHECK(!memcmp(M(0x610), "\x34\x12\x23\x59\x09", 5));
    CHECK(c(31, 0) == SYS_DPB && cpuGetES() == SYS_SEG &&
          memory[SYS_SEG * 16 + SYS_DPB] == 0x11);
    c(8, 0x95);
    CHECK(c(7, 0) == 0x95);
    CHECK(c(32, 3) == 0 && c(32, 0xFF) == 3);
    CHECK(c(200, 0) == 0 && cpuGetAX() == 0);

    // Memory: 53 takes the most there is, 57 gives it back.
    static const uint8_t mcb[] = {0, 0, 0xFF, 0xFF, 0};
    c(58, 0);
    memcpy(M(0x700), mcb, 5);
    CHECK(c(53, 0x700) == 0 && get16(SEG * 16 + 0x702) == TPA_END - TPA_SEG);
    CHECK(*M(0x704) == 1);
    memcpy(M(0x710), mcb, 5);
    CHECK(c(55, 0x710) == 0xFF);
    CHECK(c(57, 0x700) == 0);
    *M(0x712) = 0x10, *M(0x713) = 0;
    CHECK(c(55, 0x710) == 0 && get16(SEG * 16 + 0x710) == TPA_END - 0x10);

    // Chain, with the user number changed since the start
    strcpy((char *)M(0x80), "dir *.cmd");
    c(26, 0x80);
    drive = 4;
    if(!setjmp(ended))
        c(47, 0xFF);
    CHECK(line_set && drive == 4 && strstr(line, "3:") && strstr(line, "dir *.cmd"));
    if(!setjmp(ended))
        c(47, 0);
    CHECK(line_set && !strcmp(line, "dir *.cmd") && drive == st.start_drive);
}

static unsigned parse(const char *s, uint16_t *end)
{
    strcpy((char *)M(0x800), s);
    memset(M(0x900), 0xAA, 17);
    unsigned bx = parse_name(SEG, 0x800, 0x900, end);
    return bx == 0 || bx == 0xFFFF ? bx : bx - 0x800;
}

static void test_parse(void)
{
    uint16_t end;
    reset();
    CHECK(parse("  b:foo.txt", &end) == 0 &&
          !memcmp(M(0x900), "\2FOO     TXT\0\0\0\0\xAA", 17));
    CHECK(end == 0x800 + 11);
    CHECK(parse("a*.b?c x", &end) == 6 && end == 0x806);
    CHECK(!memcmp(M(0x901), "A???????B?C", 11));
    CHECK(parse("foo   =bar", &end) == 6 && end == 0x803);
    CHECK(parse("foo   ", &end) == 0);
    CHECK(parse("foo;N", &end) == 0 && end == 0x803);
    CHECK(parse("foo\r\n", &end) == 0);
    CHECK(parse("12c:x", &end) == 0 && *M(0x90D) == 12 && *M(0x90F) == 0xFF &&
          *M(0x900) == 3);
    CHECK(parse("c12:x", &end) == 0 && *M(0x90D) == 12 && *M(0x900) == 3);
    CHECK(parse("c:7:x", &end) == 0 && *M(0x90D) == 7 && *M(0x900) == 3);
    CHECK(parse("32:x", &end) == 0xFFFF);
    CHECK(parse("q:x", &end) == 0xFFFF);
    CHECK(parse(":x", &end) == 0xFFFF);
    CHECK(parse("a:b:x", &end) == 0xFFFF);
    CHECK(parse("ninechars", &end) == 0xFFFF);
    CHECK(parse("x.long", &end) == 0xFFFF);
    CHECK(parse("eightchr.typ,b", &end) == 12);
    CHECK(parse("", &end) == 0 && !memcmp(M(0x901), "           ", 11));
}

static void test_tfunctions(void)
{
    reset();
    CHECK(t(20, 0, 0) == 2 && cpuGetBX() == 32);
    CHECK(t(12, 5, 5) == 0 && cpuGetBX() == 0);
    CHECK(t(23, 0, 0) == 0xFF);
    CHECK(t(38, 0, 0) == 0xFF);
    CHECK(t(49, 0x200, 0) == 0 && !memcmp(M(0x80), "\1\2\3\4", 5) && *M(0x220) == 7);
    CHECK(last_t.cl == 49);
    *M(0x80) = 9;
    CHECK(t(0x0F00 | 41, 0x10, 0x1234) == 0x0F && cpuGetBX() == 0x1234 &&
          cpuGetDX() == 0x11);
    CHECK(cpuGetCX() == 0x4343 && *M(0x80) == 10);
    memcpy(M(0xA00), "\3dir", 5);
    t(18, 0xA00, 0);
    CHECK(line_set && !strcmp(line, "dir"));
    t(18, 0, 0);
    CHECK(!line_set);
}

#undef main
int main(void)
{
    test_small_model();
    test_8080_model();
    test_short_file();
    test_bad_files();
    test_fixups();
    test_files();
    test_console();
    test_system();
    test_parse();
    test_tfunctions();
    printf("EMU86: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
