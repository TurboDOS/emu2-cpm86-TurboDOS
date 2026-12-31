# TurboDOS 8086 support in emu2‑cpm86

Native TurboDOS 8086 programs run like any CP/M‑86 `.CMD` program.  No
switch is needed: TurboDOS‑unique calls are recognized automatically.

* **T‑functions** (`INT 0DFh`, function in `CL`), as documented in the
  TurboDOS 1.4 8086 *Programmer's Guide* and the 1.43 release notes,
  T‑functions 0 to 49:
  * Implemented: system clock (T‑9/T‑10; setting the time changes only the emulator's
    clock), delay, serial number, version (reported as 1.4), disk
    information, list device, print and despool modes, queue to printer,
    shared file open/make (T‑44/45, host `flock`), record locks (T‑46/47,
    host `fcntl` locks), and byte‑exact file length (T‑48/49).
  * Single‑user stand‑ins: drive locks, buffers, log‑on/log‑off and
    autoload store and return their settings.
  * Refused with their documented failure value: the command queue (`DO`),
    comm channels, network calls and physical sector access.
  * Unknown T‑function numbers return `AX = 0`, as TurboDOS does.
* **TurboDOS C‑functions** added to the BDOS: 3, 4, 5, 7, 8, 28, 37, 40, 44,
  46, 52, 104, 105, 107, 108, 110, 111, 112, 141, 142, 153, 155, 159, 160 and 161.
  C‑function 13 (reset disk) resets the DMA offset to `0080h`, which the
  TurboDOS Z80 emulator `TZ80.CMD` relies on.
* **File attributes**: TurboDOS attributes f1–f4 (f1 = FIFO), t2 (global)
  and t3 (archived) are stored in the host extended attribute
  `user.turbodos.attr`, so `SET` and `SHOW` keep them.  t1 (read‑only)
  maps to the host write permission.  The host filesystem must support
  user extended attributes (ext4, xfs, btrfs, ...); elsewhere these
  attributes are not kept.  Writing or renaming a file clears t3.
* **FIFO files**: files with the FIFO attribute use the TurboDOS record‑0
  header, so `FIFO`, `SEND`, `RECEIVE` and `BATCH` work.  Since only one
  program runs at a time, a "suspend" FIFO that is empty or full returns
  end‑of‑file or disk‑full instead of waiting.  A FIFO cannot be deleted
  until its F attribute is cleared.
* **Memory**: a 64K data group reports a base‑page length of `0xFFFF`,
  which the TurboDOS C runtime (TASM, TLINK, PACKAGE) needs.
* **Command tail**: an empty command line gives an empty tail (length 0),
  as the TurboDOS command processor does.

## Generating a TurboDOS 8086 system

TASM, PACKAGE and TLINK from the TurboDOS 8086 distribution run under the
emulator, so a new system can be generated on the host:

```sh
emu2 TASM.CMD S16SIO.A -1          # -1 allows 80186 instructions
emu2 PACKAGE.CMD STDMASTR          # build a package from STDMASTR.PKG
emu2 TLINK.CMD S86MASTR -S         # link from S86MASTR.GEN / .PAR
```

TLINK refuses `.O` modules whose serial origin differs from its own
("Serial number violation").  Re‑serialize them with the Z80 tool `RS16.COM`
under `TZ80.CMD`, quoting wildcards so the host shell doesn't expand them:

```sh
emu2 TZ80.CMD RS16 '*.O'
```

## Limitations

* The emulator runs one program and exits; there is no resident TurboDOS
  command processor, so `DO` files and command‑queue functions are not
  supported.
* `LABEL` (the `$.DIR` pseudo‑file), the physical‑disk utilities (`FORMAT`,
  `VERIFY`, `BACKUP`, `FIXDIR`, ...) and networking (`MASTER`, comm
  channels) report that no device is present.
* The emulator needs a terminal on standard input.  For scripted runs, use
  `script -qc "emu2 PROG.CMD ..." /dev/null`.

## TurboDOS‑Zig

`emu86/` builds `EMU86`, a program for the TurboDOS‑Zig kernel that runs
`.CMD` programs there with the CPU emulation of this repository.  What this file
says about calls, attributes and limits is about `emu2`; see
[emu86/README.md](emu86/README.md) for `EMU86`.

## Environment variables

| Variable | Description |
|---------:|:------------|
| `EMU2_CPM_LIST` | Where CP/M‑86 and TurboDOS printer (list device) output goes.<br><br>Unset or empty: discarded (default). `-`: the emulator's standard error. `\|command`: each print job is piped to a host command, e.g. `\|lpr`. Anything else: appended to that host file.<br><br>A print job ends when the program exits, or on C‑function 159 or T‑function 28. |
| `EMU2_TDOS_SERIAL` | TurboDOS serial number reported by T‑function 12 and C‑function 107, as decimal `origin/unit`, e.g. `24/1118` (origin `0x18`, unit `0x45E`). Default `0/0`.<br><br>TLINK checks the origin of the `.O` modules it links against its own, so this matters only to programs that check the running system's serial number. |
| `EMU2_TDOS_TICK` | TurboDOS system tick rate in Hz, used by the delay functions (T‑function 2, C‑function 141) and the clock tick count. Default `60`. |
| `EMU2_TDOS_COMPAT` | Default TurboDOS compatibility flags (the T‑function 13 byte) at program start, e.g. `0x40`. Default `0`. |

See [README.md](README.md) for the rest of the emulator's options and environment variables.
