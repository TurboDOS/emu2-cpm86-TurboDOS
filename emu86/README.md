# EMU86: `.CMD` programs on TurboDOS‑Zig

`EMU86` is a program for the TurboDOS‑Zig kernel
([TurboDOS/TurboDOS-Zig](https://github.com/TurboDOS/TurboDOS-Zig)).  It runs
16‑bit TurboDOS 8086 and CP/M‑86 `.CMD` programs, unchanged, on every CPU that
the kernel runs on.  The user doesn't see it:

```
0A}TASM DIR.A
```

The kernel finds `TASM.CMD`, starts `EMU86.X64` (`.R64`, `.R32`) and tells it
the file.  `EMU86 PROGRAM {ARGUMENTS}` does the same by hand.  The kernel needs
the module `EMU86` in its `.GEN` file, and the `EMU86` program must be on the
current or the search drive, marked Global for users other than 0.

`EMU86` is a second program of this repository, not a port of `emu2`:

* The 8086 is `src/cpu.c`, the same file as in `emu2`, unchanged.  It is an
  80286 without protected mode, without an 8087.
* `emu2` answers a program's calls itself, on a host with POSIX.  `EMU86`
  passes them on to the TurboDOS kernel, which has the files, the console,
  the network and the sessions.  None of the other files in `src/` are used,
  only headers.

## Building

```sh
make emu86                                    # emu86/build/EMU86.X64, on x86-64
make -C emu86 ARCH=rv64 CC="zig cc"           # EMU86.R64
make -C emu86 ARCH=rv32 CC="zig cc"           # EMU86.R32
make -C emu86 test                            # also part of "make test"
```

No library is needed: `sys.c` has the system call and the few C library
functions that are used.  A RISC‑V build needs a Clang with LLD; `zig cc`
(tested with 0.17.1) is one.

`make test` checks the loader, the memory manager, the file name parser and the
functions on the host, against a small stand‑in for the kernel.  The test with
the real kernel is `tests/run_cmd.py` in TurboDOS‑Zig.

## Files

| File | What it is |
|---|---|
| `main.c` | start and end of a program, errors, what `cpu.c` calls |
| `loader.c` | loads `.CMD` files, makes the base page (`PGMLOD.A`) |
| `memmgr.c` | memory, C‑functions 53 to 58 (`MEMMGR.A`) |
| `parse.c` | file names, C‑function 152 (`CMDINT.A`) |
| `functions.c`, `tfunctions.c` | C‑functions (`INT 0E0h`) and T‑functions (`INT 0DFh`) |
| `core.c` | includes `src/cpu.c` without its debug output |
| `sys.c`, `start.S`, `emu86.ld`, `include/` | runtime |

The names in parentheses are the modules of TurboDOS86 that the code follows.

## What a program gets

* 638 KB of memory for programs, at 0080:0000.  Each program has its own
  machine: sessions don't share memory.
* The files, drives, user numbers and locks of the kernel, on network and
  local drives.  At the end, the drive and the user number are restored.
* All C‑functions and T‑functions that the kernel can do.  Unknown ones
  return 0, as in TurboDOS.

What doesn't work, because the kernel or the emulated machine has nothing to
do it with:

* Printing: the output is discarded, and T‑functions 29 and 30 fail.
* Log‑on and log‑off (T‑14), queues (C‑134 to 140), comm channels (T‑34 to 40),
  physical disk access (T‑22), and so `LOGON`, `FORMAT`, `BACKUP`, `VERIFY` and
  the like.
* Traps for disk errors and aborts (T‑7 and T‑8) are accepted but not called.
  An abort ends the program.
* Programs that use the hardware or the BIOS of a PC.  An interrupt that
  nobody handles ends the program with a message that names it.
* `.EXE` and `.COM` programs of DOS.

## The kernel's side

Functions have the numbers of TurboDOS and go through `INT 30h` or `ECALL`.
Besides the native ones, `EMU86` uses:

| Function | What it does |
|---|---|
| 31 | disk parameter block of the current drive, 16 bytes at the first argument |
| 262 | a T‑function: first argument the 8 bytes `CL CH DL DH BL BH AL 0`, second an FCB or 0, record at the DMA address; returns 0 if the kernel did it |

The kernel gives the `.CMD` file as the first 12 bytes of an FCB (drive, name,
type) at offset `40h` of the base page.  They are 0 if the user typed `EMU86`.
