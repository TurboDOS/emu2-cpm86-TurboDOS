#pragma once
// TurboDOS 8086 support for native CP/M-86 programs.
//
// TurboDOS 8086 programs call the CP/M-compatible "C-functions" through
// INT 0E0h like any CP/M-86 program, and the TurboDOS-unique "T-functions"
// through INT 0DFh with the function number in CL (TurboDOS 1.4 8086
// Programmer's Guide, chapter 5).  This module implements the T-functions and
// the host-side state that a few TurboDOS C-functions share with them (the
// list device, serial number and system clock).

#include <stdint.h>
#include <time.h>

// T-function entry point, invoked from bios_routine() on guest INT 0DFh.
void intr_tdos_tfunc(void);

// --- Shared with the C-function dispatcher in cpm86.c ----------------------

// List (printer) device.  EMU2_CPM_LIST selects where printer output goes:
//   unset or empty  discard (default)
//   "-"             the emulator's standard error
//   "|command"      pipe each print job to a host command (e.g. "|lpr")
//   anything else   append to that host file
void tdos_list_putc(uint8_t c);
// End the current print job (C-fcn 159, T-fcn 28, program exit).
void tdos_list_end(void);

// Serial number reported by T-fcn 12 and C-fcn 107 (EMU2_TDOS_SERIAL="origin/unit").
void tdos_serial(uint16_t *origin, uint16_t *unit);

// System time: host clock plus any offset set by T-fcn 9 or C-fcn 104.
time_t tdos_now(void);
void tdos_set_time(time_t t);

// System tick rate in Hz (EMU2_TDOS_TICK, default 60).
unsigned tdos_tick_hz(void);
// Sleep for the given number of system ticks (T-fcn 2, C-fcn 141).
void tdos_delay_ticks(unsigned ticks);

// Called when a CP/M-86 program terminates: resets per-program TurboDOS state
// and ends any open print job.
void tdos_program_end(void);

// --- File attributes and FIFOs ----------------------------------------------
// TurboDOS records attributes f1-f4 (f1 = FIFO) and t2 (global), t3 (archived)
// in the directory.  The host has no place for them, so they are kept in the
// extended attribute "user.turbodos.attr" (bit 0-3 = f1-f4, bit 4 = t2,
// bit 5 = t3).  t1 (read-only) stays mapped to the host write permission.
#define TDOS_ATTR_FIFO 0x01
#define TDOS_ATTR_ARCH 0x20
// Attribute bits of a host file (0 if none or unsupported).
unsigned tdos_attr_get(const char *path);
// Store attribute bits for a host file.  Returns 0 on success.
int tdos_attr_set(const char *path, unsigned bits);
// Convert between attribute bits and the high bits of FCB name bytes 1-11.
unsigned tdos_attr_from_fcb(const uint8_t *fcb);
void tdos_attr_to_fcb(uint8_t *fcb, unsigned bits);

// Open-file bookkeeping: note a just-opened host file and its attributes, and
// forget it at close.
void tdos_file_opened(void *fp, unsigned bits);
void tdos_file_closed(void *fp);
// Sequential I/O hook (C-fcn 20/21).  If fp is an open FIFO, performs the
// FIFO read or write of the 128-byte record at dma and returns 1 with the
// C-function result in *ret; otherwise returns 0.  A write to a non-FIFO
// file clears its archived attribute.
int tdos_seq_io(void *fp, int write, uint32_t dma, unsigned *ret);
// Random write hook (C-fcn 34/40): clears the archived attribute.
void tdos_file_written(void *fp);
