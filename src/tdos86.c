// TurboDOS 8086 T-functions (INT 0DFh) for native CP/M-86 programs.
//
// Reference: TurboDOS 1.4 8086 Programmer's Guide, chapter 5 and appendix F,
// plus the TurboDOS 1.43 release bulletin (T-functions 44-49).
//
// emu2 runs one program at a time with no TurboDOS resident, so the T-functions
// fall into three groups:
//   * real implementations (clock, delay, serial number, disk geometry, list
//     device, file sharing and byte-exact file lengths);
//   * faithful single-user stand-ins (drive locks, buffers, log-on, print and
//     despool modes) that store and return their settings;
//   * calls that need a resident process, a network or a physical disk, which
//     return their documented failure value.
// Unsupported function numbers return AX = 0, as TurboDOS does.

#include "tdos86.h"
#include "cpm86.h"
#include "cpm86_int.h"
#include "dbg.h"
#include "dos.h"
#include "dosnames.h"
#include "emu.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

// ---------------------------------------------------------------------------
// Host-side state
// ---------------------------------------------------------------------------

// Date/time offset (seconds) set by T-fcn 9 / C-fcn 104; the host clock is
// never changed.
static long tdos_time_offset;

// Open host files that are FIFOs or carry the archived attribute.
#define MAX_TFILES 32
static struct
{
    FILE *fp;
    unsigned bits;
} tfiles[MAX_TFILES];

// Per-program state, reset by tdos_program_end().
static uint16_t err_seg, err_off;     // T-fcn 7 error intercept (0 = default)
static uint16_t abort_seg, abort_off; // T-fcn 8 abort intercept (0 = default)
static uint8_t compat_flags;          // T-fcn 13
static uint8_t compat_default;        // EMU2_TDOS_COMPAT

// System-wide single-user settings.
static uint8_t drive_ro[16];        // T-fcn 21 / C-fcn 28 write protect
static uint8_t autoload = 0xFF;     // T-fcn 17
static uint8_t buf_count = 16;      // T-fcn 23/24
static uint8_t buf_size = 2;        // 512-byte buffers
static uint8_t print_mode = 0;      // T-fcn 27: 0 direct, 1 spooled, 2 console
static uint8_t print_assign = 1;    // printer/queue A
static uint8_t spool_drive = 0;     // drive A
static uint8_t despool_mode[16];    // T-fcn 29, per printer
static uint8_t despool_queue[16];   // T-fcn 29, per printer
static uint8_t baud_code[16];       // T-fcn 37/38, per comm channel
static int logged_off;              // T-fcn 14 log-off

// ---------------------------------------------------------------------------
// Configuration helpers
// ---------------------------------------------------------------------------

unsigned tdos_tick_hz(void)
{
    static unsigned hz;
    if(!hz)
    {
        const char *e = getenv("EMU2_TDOS_TICK");
        hz = e ? (unsigned)strtoul(e, 0, 0) : 0;
        if(hz < 10 || hz > 1000)
            hz = 60;
    }
    return hz;
}

void tdos_serial(uint16_t *origin, uint16_t *unit)
{
    unsigned o = 0, u = 0;
    const char *e = getenv("EMU2_TDOS_SERIAL");
    if(e)
        sscanf(e, "%u/%u", &o, &u);
    *origin = (uint16_t)o;
    *unit = (uint16_t)u;
}

static void tdos_init_compat(void)
{
    static int done;
    if(done)
        return;
    done = 1;
    const char *e = getenv("EMU2_TDOS_COMPAT");
    compat_default = e ? (uint8_t)strtoul(e, 0, 0) : 0;
    compat_flags = compat_default;
}

time_t tdos_now(void)
{
    return time(0) + tdos_time_offset;
}

void tdos_set_time(time_t t)
{
    tdos_time_offset = (long)(t - time(0));
    debug(debug_dos, "TurboDOS: system clock offset now %ld s\n", tdos_time_offset);
}

void tdos_delay_ticks(unsigned ticks)
{
    if(!ticks)
        return; // courtesy dispatch: nothing else to run
    unsigned long us = (unsigned long)ticks * 1000000UL / tdos_tick_hz();
    usleep(us);
}

// Tick counter derived from the host monotonic clock (wraps at 256).
static uint8_t tdos_tick_count(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    unsigned long long t =
        (unsigned long long)ts.tv_sec * tdos_tick_hz() +
        (unsigned long long)ts.tv_nsec * tdos_tick_hz() / 1000000000ULL;
    return (uint8_t)t;
}

// Days since 31 December 1947 (TurboDOS Julian day 0) for a local time.
static long tdos_julian(const struct tm *lt)
{
    struct tm a = {0}, b = {0};
    a.tm_year = lt->tm_year;
    a.tm_mon = lt->tm_mon;
    a.tm_mday = lt->tm_mday;
    a.tm_hour = 12;
    b.tm_year = 47;
    b.tm_mon = 11;
    b.tm_mday = 31;
    b.tm_hour = 12;
    time_t ta = timegm(&a), tb = timegm(&b);
    return (long)((ta - tb) / 86400);
}

// ---------------------------------------------------------------------------
// List (printer) device
// ---------------------------------------------------------------------------

static FILE *list_fp;
static int list_is_pipe;

static FILE *list_open(void)
{
    if(list_fp)
        return list_fp;
    const char *e = getenv("EMU2_CPM_LIST");
    if(!e || !*e)
        return 0;
    if(!strcmp(e, "-"))
        list_fp = stderr;
    else if(e[0] == '|')
    {
        list_fp = popen(e + 1, "w");
        list_is_pipe = 1;
    }
    else
        list_fp = fopen(e, "ab");
    if(!list_fp)
        debug(debug_dos, "TurboDOS: cannot open list device '%s': %s\n", e,
              strerror(errno));
    return list_fp;
}

void tdos_list_putc(uint8_t c)
{
    if(print_mode == 2) // print to the console
    {
        dos_console_putc(c);
        return;
    }
    FILE *f = list_open();
    if(f)
        fputc(c, f);
}

void tdos_list_end(void)
{
    if(!list_fp)
        return;
    if(list_fp == stderr)
        fflush(stderr);
    else if(list_is_pipe)
        pclose(list_fp);
    else
        fclose(list_fp);
    if(list_fp != stderr)
        list_fp = 0;
    list_is_pipe = 0;
}

// ---------------------------------------------------------------------------
// Program termination
// ---------------------------------------------------------------------------

static void release_locks(void);

void tdos_program_end(void)
{
    tdos_init_compat();
    err_seg = err_off = 0;
    abort_seg = abort_off = 0;
    compat_flags = compat_default;
    release_locks();
    memset(tfiles, 0, sizeof(tfiles));
    tdos_list_end();
}

// ---------------------------------------------------------------------------
// File sharing and region locks (T-fcns 44-49)
// ---------------------------------------------------------------------------

// Linux open-file-description locks are per open file, so two emulator
// instances sharing a file contend correctly.  We keep no table: locks are
// released when the host file is closed or the program ends.
#ifdef F_OFD_SETLK
#define TDOS_SETLK F_OFD_SETLK
#else
#define TDOS_SETLK F_SETLK
#endif

static void release_locks(void)
{
    // Locks die with their host files; emu2 closes all files at exit.
}

static int region_lock(FILE *f, uint32_t off, uint32_t len, int lock)
{
    struct flock fl;
    memset(&fl, 0, sizeof fl);
    fl.l_type = lock ? F_WRLCK : F_UNLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = off;
    fl.l_len = len;
    if(fcntl(fileno(f), TDOS_SETLK, &fl) == 0)
        return 0;
    // OFD locks need a read/write descriptor; fall back to an advisory success
    // on descriptors that cannot take the lock (single user: no contention).
    if(errno == EBADF)
        return 0;
    return -1;
}

// Apply a TurboDOS sharing vector (T-fcn 44/45 CH) as a whole-file flock.
static int apply_sharing(FILE *f, uint8_t vec)
{
    if(!f)
        return 0;
    int deny_any = vec & 0xC0; // DR / DW
    if(!deny_any)
        return 0;
    return flock(fileno(f), LOCK_EX | LOCK_NB) == 0 ? 0 : -1;
}

static uint32_t dma_addr(void)
{
    uint16_t seg, off;
    cpm86_get_dma(&seg, &off);
    return (uint32_t)seg * 16 + off;
}

// ---------------------------------------------------------------------------
// T-function dispatcher
// ---------------------------------------------------------------------------

static void ret_al(unsigned v)
{
    cpuSetAX(v & 0xFF);
}

void intr_tdos_tfunc(void)
{
    unsigned func = cpuGetCX() & 0xFF;
    unsigned ch = (cpuGetCX() >> 8) & 0xFF;
    unsigned dx = cpuGetDX(), dl = dx & 0xFF, dh = (dx >> 8) & 0xFF;
    unsigned bx = cpuGetBX(), bl = bx & 0xFF, bh = (bx >> 8) & 0xFF;
    unsigned saved_ds = cpuGetDS(), saved_ss = cpuGetSS();

    tdos_init_compat();
    debug(debug_dos, "TurboDOS T-fcn %u CH=%02x DX=%04x BX=%04x\n", func, ch, dx, bx);

    switch(func)
    {
    case 0: // Reset O/S: unlock records, close files, unlock drives.
        release_locks();
        fflush(0);
        ret_al(0);
        break;

    case 1: // Create Process: resident processes only.
        ret_al(0xFF);
        break;

    case 2: // Delay Process
        tdos_delay_ticks(dx);
        cpuSetAX(0);
        break;

    case 3: // Allocate Memory (OS-relative offsets): resident processes only.
        ret_al(0xFF);
        cpuSetBX(0);
        break;

    case 4: // Deallocate Memory
    case 5: // Send I/P Message
        cpuSetAX(0);
        break;

    case 6: // Receive I/P Message: no other process will ever send one.
        debug(debug_dos, "TurboDOS T-fcn 6: no message source; returning BX=0\n");
        cpuSetAX(0);
        cpuSetBX(0);
        break;

    case 7: // Set Error Address (BX:DX, DX=0 restores default)
        err_seg = dx ? bx : 0;
        err_off = dx;
        cpuSetAX(0);
        break;

    case 8: // Set Abort Address (BX:DX, DX=0 restores default)
        abort_seg = dx ? bx : 0;
        abort_off = dx;
        cpuSetAX(0);
        break;

    case 9: // Set Date and Time: BX julian, DH hours, DL minutes, CH seconds
    {
        long days = (int16_t)bx;
        struct tm b = {0};
        b.tm_year = 47;
        b.tm_mon = 11;
        b.tm_mday = 31;
        time_t base = timegm(&b) + days * 86400L + dh * 3600L + dl * 60L + ch;
        // base is the wanted local wall-clock time expressed as UTC: convert.
        struct tm lt;
        time_t now = time(0);
        localtime_r(&now, &lt);
        tdos_set_time(base - lt.tm_gmtoff);
        cpuSetAX(0);
        break;
    }

    case 10: // Get Date and Time
    {
        time_t now = tdos_now();
        struct tm lt;
        localtime_r(&now, &lt);
        cpuSetBX((uint16_t)tdos_julian(&lt));
        cpuSetDX((lt.tm_hour << 8) | lt.tm_min);
        cpuSetCX((lt.tm_sec << 8) | tdos_tick_count());
        cpuSetAX(0);
        break;
    }

    case 11: // Rebuild Disk Map: nothing to rebuild on a host directory.
    case 42: // Reorganize Disk Directory: likewise.
        ret_al(drive_ro[dl & 15] ? 0xFF : 0);
        break;

    case 12: // Return Serial Number
    {
        uint16_t origin, unit;
        tdos_serial(&origin, &unit);
        cpuSetBX(origin);
        cpuSetDX(unit);
        cpuSetCX(0x8000 | 0x14); // CH=0x80 privileged, CL=0x14 (TurboDOS 1.4)
        cpuSetAX(0);
        break;
    }

    case 13: // Set Compatibility Flags
        compat_flags = dl;
        cpuSetAX(0);
        break;

    case 14: // Log-On / Log-Off
        if(dx == 0xFFFF)
        {
            logged_off = 1;
            ret_al(0);
        }
        else if(logged_off)
            ret_al(0xFF); // not honoured again until a warm start
        else
        {
            if(dh != 0xFF && dh < 16)
            {
                uint16_t sdx = cpuGetDX();
                cpuSetDX(dh);
                cpm86_bdos_via_dos(0x0E); // select disk
                cpuSetDX(sdx);
            }
            ret_al(0);
        }
        break;

    case 15: // Load File: no operation under 8086 TurboDOS.
        ret_al(0);
        break;

    case 16: // Activate Do-File
    case 18: // Send Command Line
        // emu2 has no command processor to run queued commands after the
        // program ends; report the request as not honoured.
        debug(debug_dos, "TurboDOS T-fcn %u: command queue not supported\n", func);
        ret_al(dx ? 0xFF : 0);
        break;

    case 17: // Disable/Enable Autoload
        autoload = dl;
        cpuSetAX(0);
        break;

    case 19: // Return Disk Allocation Information
    {
        unsigned blk, total, dirb, freeb;
        if(dl > 15 || cpm86_disk_info(dl, &blk, &total, &dirb, &freeb))
        {
            ret_al(0xFF);
            break;
        }
        unsigned bsh = 0;
        while((128u << bsh) < blk)
            bsh++;
        cpuSetAX(0x80 | bsh); // bit 7: fixed disk
        cpuSetCX(dirb);
        cpuSetDX(freeb);
        cpuSetBX(total);
        break;
    }

    case 20: // Return Physical Disk Information
    {
        unsigned blk, total, dirb, freeb;
        if(dl > 15 || cpm86_disk_info(dl, &blk, &total, &dirb, &freeb))
        {
            ret_al(0xFF);
            break;
        }
        unsigned long sectors = (unsigned long)total * (blk / 512);
        unsigned spt = 32;
        cpuSetAX(2); // 512-byte sectors
        cpuSetCX(0); // no reserved tracks
        cpuSetDX((uint16_t)((sectors + spt - 1) / spt));
        cpuSetBX(spt);
        break;
    }

    case 21: // Get/Set Drive Status
        if(dl > 15)
        {
            ret_al(0xFF);
            break;
        }
        if(dh == 0 || dh == 1)
            drive_ro[dl] = dh;
        cpuSetAX(0);
        cpuSetBX((drive_ro[dl] ? 0xFF00 : 0) | 0xFF); // BL ready, BH R/O
        break;

    case 22: // Physical Disk Access: only "return DST" and "ready" make sense.
    {
        uint32_t pdr = cpuGetAddrDS(dx);
        unsigned op = memory[pdr];
        unsigned drv = memory[pdr + 1];
        unsigned blk, total, dirb, freeb;
        if(op == 2 && drv < 16 && !cpm86_disk_info(drv, &blk, &total, &dirb, &freeb))
        {
            uint32_t dst = (uint32_t)get16(pdr + 12) * 16 + get16(pdr + 10);
            unsigned bsh = 0;
            while((128u << bsh) < blk)
                bsh++;
            unsigned long sectors = (unsigned long)total * (blk / 512);
            memory[dst + 0] = bsh;
            put16(dst + 1, total);
            memory[dst + 3] = dirb;
            memory[dst + 4] = 2;
            put16(dst + 5, 32);
            put16(dst + 7, (uint16_t)((sectors + 31) / 32));
            put16(dst + 9, 0);
            ret_al(0);
        }
        else if(op == 3)
            ret_al(drv < 16 ? 0xFF : 0);
        else
        {
            debug(debug_dos, "TurboDOS T-fcn 22: physical op %u refused\n", op);
            ret_al(0xFF);
        }
        break;
    }

    case 23: // Set Buffer Parameters
        if(dh >= 2)
            buf_count = dh;
        if(dl <= 7)
            buf_size = dl;
        cpuSetAX(0);
        break;

    case 24: // Get Buffer Parameters
        cpuSetAX(((unsigned)buf_count << buf_size) / 8); // K of buffer memory
        cpuSetBX((buf_count << 8) | buf_size);
        break;

    case 25: // Lock/Unlock Drive: single user, always succeeds.
        ret_al(0);
        break;

    case 26: // Flush/Free Buffers
        fflush(0);
        cpuSetAX(0);
        break;

    case 27: // Get/Set Print Mode
        if(dl == 0xFF && dh == 0xFF && ch == 0xFF)
        {
            cpuSetAX(spool_drive);
            cpuSetBX((print_assign << 8) | print_mode);
            break;
        }
        if(dl != 0xFF)
            print_mode = dl;
        if(dh != 0xFF)
            print_assign = dh;
        if(ch != 0xFF)
            spool_drive = ch;
        tdos_list_end(); // any change ends the print job
        cpuSetAX(0);
        break;

    case 28: // Signal End-of-Print
    case 31: // Flush List Buffer
        tdos_list_end();
        cpuSetAX(0);
        break;

    case 29: // Get/Set De-Spool Mode (CH = printer)
    {
        unsigned p = ch & 15;
        if(dl == 0xFF && dh == 0xFF)
        {
            cpuSetAX(0);
            cpuSetBX((despool_queue[p] << 8) | despool_mode[p]);
            break;
        }
        if(dl != 0xFF)
            despool_mode[p] = dl;
        if(dh != 0xFF)
            despool_queue[p] = dh;
        ret_al(0);
        break;
    }

    case 30: // Queue a Print File: copy the named file to the list device.
    {
        if(bl == 0xFF) // validity check only
        {
            ret_al(0);
            break;
        }
        char *path = dos_fcb_path(cpuGetAddrDS(dx));
        FILE *f = path ? fopen(path, "rb") : 0;
        if(!f)
        {
            free(path);
            ret_al(0xFF);
            break;
        }
        int c;
        while((c = fgetc(f)) != EOF && c != 0x1A)
            tdos_list_putc((uint8_t)c);
        fclose(f);
        tdos_list_end();
        if(bl & 0x80)
            unlink(path);
        free(path);
        ret_al(0);
        break;
    }

    case 32: // Network List Out
        tdos_list_putc(dl);
        cpuSetAX(0);
        break;

    case 33: // Remote Console I/O: CONREM not present.
        ret_al(0);
        break;

    case 34: // Get Comm Channel Status: no comm channels configured.
        ret_al(0);
        break;

    case 35: // Comm Channel Input: would wait forever; return ^Z.
        debug(debug_dos, "TurboDOS T-fcn 35: no comm channel %u\n", dh);
        ret_al(0x1A);
        break;

    case 36: // Comm Channel Output: discarded.
    case 39: // Set Modem Controls
        cpuSetAX(0);
        break;

    case 37: // Set Comm Baud Rate
        baud_code[dh & 15] = dl;
        cpuSetAX(0);
        break;

    case 38: // Get Comm Baud Rate
        ret_al(baud_code[dh & 15]);
        break;

    case 40: // Get Modem Status: no signals.
        ret_al(0);
        break;

    case 44: // Open File (sharing): CH sharing vector, BL three-way flag
    case 45: // Make File (sharing)
    {
        uint32_t fcb = cpuGetAddrDS(dx);
        uint8_t s2 = memory[fcb + 14];
        unsigned r = cpm86_bdos_via_dos(func == 44 ? 0x0F : 0x16);
        if(r != 0)
        {
            ret_al(0xFF);
            break;
        }
        if(func == 44)
            memory[fcb + 14] = s2; // S2 is not zeroed by T-fcn 44
        FILE *f = dos_fcb_file(fcb);
        if(apply_sharing(f, ch))
        {
            cpm86_bdos_via_dos(0x10); // close: sharing denied
            ret_al(0xFF);
            break;
        }
        if(func == 44 && f)
        {
            struct stat st;
            uint32_t len = 0;
            if(!fstat(fileno(f), &st))
                len = (uint32_t)st.st_size;
            if(bl == 1)
                memory[fcb + 32] = (uint8_t)(len & 0x7F); // directory S1 byte
            else if(bl == 0xFF)
                put32(fcb + 32, len);
        }
        ret_al(0);
        break;
    }

    case 46: // Lock Region: offset and length (32-bit) at DMA and DMA+4
    case 47: // Unlock Region
    {
        FILE *f = dos_fcb_file(cpuGetAddrDS(dx));
        uint32_t d = dma_addr();
        if(!f)
        {
            ret_al(0xFF);
            break;
        }
        fflush(f);
        ret_al(region_lock(f, get32(d), get32(d + 4), func == 46) ? 0xFF : 0);
        break;
    }

    case 48: // Set File Length (32-bit at DMA)
    {
        uint32_t fcb = cpuGetAddrDS(dx);
        FILE *f = dos_fcb_file(fcb);
        uint32_t len = get32(dma_addr());
        if(!f)
        {
            ret_al(0xFF);
            break;
        }
        fflush(f);
        if(ftruncate(fileno(f), (off_t)len))
        {
            ret_al(0xFF);
            break;
        }
        put32(fcb + 0x10, len);
        ret_al(0);
        break;
    }

    case 49: // Return File Length (32-bit at DMA)
    {
        uint32_t fcb = cpuGetAddrDS(dx);
        FILE *f = dos_fcb_file(fcb);
        struct stat st;
        if(f)
            fflush(f);
        if(f && !fstat(fileno(f), &st))
        {
            put32(dma_addr(), (uint32_t)st.st_size);
            ret_al(0);
            break;
        }
        // Not open: resolve by name.
        long sz = dos_fcb_size_by_name(fcb);
        if(sz < 0)
        {
            ret_al(0xFF);
            break;
        }
        put32(dma_addr(), (uint32_t)sz);
        ret_al(0);
        break;
    }

    case 41: // User-Defined Function: none defined.
    default:
        debug(debug_dos, "TurboDOS T-fcn %u: UNSUPPORTED\n", func);
        cpuSetAX(0);
        break;
    }

    (void)bh;
    // T-functions preserve CS, DS, SS, SP and IP.
    cpuSetDS(saved_ds);
    cpuSetSS(saved_ss);
}

// ---------------------------------------------------------------------------
// File attributes (f1-f4, t2, t3) and FIFO files
// ---------------------------------------------------------------------------

#include <sys/xattr.h>

#define TDOS_XATTR "user.turbodos.attr"

unsigned tdos_attr_get(const char *path)
{
    uint8_t b = 0;
    if(!path || getxattr(path, TDOS_XATTR, &b, 1) != 1)
        return 0;
    return b & 0x3F;
}

int tdos_attr_set(const char *path, unsigned bits)
{
    uint8_t b = bits & 0x3F;
    if(!path)
        return -1;
    if(!b)
    {
        if(removexattr(path, TDOS_XATTR) && errno != ENODATA && errno != ENOTSUP)
            return -1;
        return 0;
    }
    if(setxattr(path, TDOS_XATTR, &b, 1, 0))
    {
        debug(debug_dos, "TurboDOS: cannot store attributes on '%s': %s\n", path,
              strerror(errno));
        return -1;
    }
    return 0;
}

// FCB byte offsets (from the drive byte) of f1-f4, t2 and t3.
static const uint8_t attr_pos[6] = {1, 2, 3, 4, 10, 11};

unsigned tdos_attr_from_fcb(const uint8_t *fcb)
{
    unsigned bits = 0;
    for(int i = 0; i < 6; i++)
        if(fcb[attr_pos[i]] & 0x80)
            bits |= 1u << i;
    return bits;
}

void tdos_attr_to_fcb(uint8_t *fcb, unsigned bits)
{
    for(int i = 0; i < 6; i++)
        if(bits & (1u << i))
            fcb[attr_pos[i]] |= 0x80;
}


static int tfile_find(FILE *fp)
{
    for(int i = 0; fp && i < MAX_TFILES; i++)
        if(tfiles[i].fp == fp)
            return i;
    return -1;
}

void tdos_file_opened(void *fp, unsigned bits)
{
    int i = tfile_find(fp);
    if(!(bits & (TDOS_ATTR_FIFO | TDOS_ATTR_ARCH)))
    {
        if(i >= 0)
            tfiles[i].fp = 0;
        return;
    }
    for(int j = 0; i < 0 && j < MAX_TFILES; j++)
        if(!tfiles[j].fp)
            i = j;
    if(i < 0)
        return;
    tfiles[i].fp = fp;
    tfiles[i].bits = bits;
}

void tdos_file_closed(void *fp)
{
    int i = tfile_find(fp);
    if(i >= 0)
        tfiles[i].fp = 0;
}

// Writing or renaming a file clears its archived attribute (t3).
void tdos_file_written(void *fp)
{
    int i = tfile_find(fp);
    if(i < 0 || !(tfiles[i].bits & TDOS_ATTR_ARCH))
        return;
    tfiles[i].bits &= ~TDOS_ATTR_ARCH;
    uint8_t b = tfiles[i].bits;
    int fd = fileno(tfiles[i].fp);
    if(b)
        fsetxattr(fd, TDOS_XATTR, &b, 1, 0);
    else
        fremovexattr(fd, TDOS_XATTR);
    if(!(tfiles[i].bits & TDOS_ATTR_FIFO))
        tfiles[i].fp = 0;
}

static int rec_io(FILE *fp, unsigned rec, uint8_t *buf, int write)
{
    if(fseek(fp, (long)rec * 128, SEEK_SET))
        return -1;
    if(write)
        return fwrite(buf, 1, 128, fp) == 128 ? 0 : -1;
    size_t n = fread(buf, 1, 128, fp);
    if(n < 128)
        memset(buf + n, 0x1A, 128 - n);
    return 0;
}

// FIFO record 0 header: type, mode, max size, current size, last record read,
// last record written.  The body is a ring of records 1..max.  Only one
// process runs, so a "suspend" FIFO that is empty or full returns end-of-file
// or disk-full like an "error code" FIFO.  RAM FIFOs are kept on disk too.
int tdos_seq_io(void *vfp, int write, uint32_t dma, unsigned *ret)
{
    FILE *fp = vfp;
    int i = tfile_find(fp);
    if(i < 0)
        return 0;
    if(!(tfiles[i].bits & TDOS_ATTR_FIFO))
    {
        if(write)
            tdos_file_written(fp);
        return 0;
    }
    uint8_t hdr[128];
    fflush(fp);
    if(rec_io(fp, 0, hdr, 0))
    {
        *ret = write ? 2 : 1;
        return 1;
    }
    unsigned max = hdr[2] | (hdr[3] << 8);
    unsigned cur = hdr[4] | (hdr[5] << 8);
    unsigned last_rd = hdr[6] | (hdr[7] << 8);
    unsigned last_wr = hdr[8] | (hdr[9] << 8);
    if(!max)
        max = 1;
    if(write)
    {
        if(cur >= max)
        {
            *ret = 2; // FIFO full
            return 1;
        }
        last_wr = last_wr % max + 1;
        if(rec_io(fp, last_wr, memory + dma, 1))
        {
            *ret = 2;
            return 1;
        }
        cur++;
    }
    else
    {
        if(cur == 0)
        {
            *ret = 1; // FIFO empty
            return 1;
        }
        last_rd = last_rd % max + 1;
        rec_io(fp, last_rd, memory + dma, 0);
        cur--;
    }
    hdr[4] = cur;
    hdr[5] = cur >> 8;
    hdr[6] = last_rd;
    hdr[7] = last_rd >> 8;
    hdr[8] = last_wr;
    hdr[9] = last_wr >> 8;
    rec_io(fp, 0, hdr, 1);
    fflush(fp);
    *ret = 0;
    return 1;
}
