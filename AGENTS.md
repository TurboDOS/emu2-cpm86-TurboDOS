# AGENTS.md: working on emu2-cpm86-TurboDOS

A fork of [emu2-cpm86](https://github.com/johnsonjh/emu2-cpm86) (an
8086/80186/80286 emulator with MS-DOS and CP/M-86 system calls) that also
runs native TurboDOS 8086 programs: T-functions on INT 0DFh, the extra
TurboDOS C-functions, TurboDOS file attributes and FIFO files. Its main job
in the TurboDOS projects is to run the TurboDOS build tools on Linux: TASM,
TLINK and PACKAGE for 8086 systems, and Z80 tools (M80, GEN, RS16) through
`TZ80.CMD`. Read TURBODOS.md before changing TurboDOS behaviour.

The default branch is `local/cpm86`. PRs go to it, in this repository, not
to upstream.

## Layout

| Path | What it is |
|---|---|
| `src/tdos86.c`, `tdos86.h` | TurboDOS T-functions (INT 0DFh), attributes in xattrs, FIFO files, print jobs |
| `src/cpm86.c` | CP/M-86 BDOS, including the TurboDOS C-functions; calls into tdos86 |
| `src/dos.c` | MS-DOS INT 21h |
| `src/cpu.c`, `dis.c`, `dbg.c` | CPU core, disassembler, debug logging (`EMU2_DEBUG`) |
| `src/main.c`, `loader.c` | options, program loading (.CMD, .EXE, .COM) |
| `tests/` | `make test`: CP/M-86 relocation, CPU level, timer, ASM86 truncation |
| `TURBODOS.md` | TurboDOS support, limits and `EMU2_TDOS_*` / `EMU2_CPM_LIST` variables |

## Build and test

```sh
make            # GNUmakefile + platform.mk, C99, builds ./emu2
make test       # all suites must pass; the ASM86 one SKIPs without asm86.cmd
```

Run `make test` after any change to `src/`. A new source file goes into
`OBJS` and the dependency list in GNUmakefile.

The TurboDOS checks need the TurboDOS distribution, which is not in this
repository (`/home/jrl/src/turbodos86` and `turbodos_z80` on John's machine):

```sh
script -qc "emu2 TASM.CMD S16SIO.A -1" /dev/null
script -qc "emu2 TLINK.CMD S86MASTR -S" /dev/null
script -qc "emu2 TZ80.CMD M80 =CKTWBW" /dev/null
```

A change that touches the BDOS, the parser or the T-functions should be
checked by building a system: tdfsd `scripts/sysgen.sh` (8086) and a
RomWBW `GEN WBWNET.SYS ;UF8D0` (Z80), or `./lab build x86` and
`./lab build z80` in the lab.

## Rules and gotchas

* **A real tty.** The emulator wants a terminal on standard input. In
  scripts and in agent sessions, run programs under
  `script -qc "emu2 ..." /dev/null`, or give them `</dev/null` and expect
  console input to fail. `make test` itself runs without one.
* **Serial numbers.** TLINK checks the serial origin of every `.O` module
  against its own ("Serial number violation"). That is not an emulator bug.
  Re-serialize the modules (`emu2 TZ80.CMD RS16 '*.O'`, quote the wildcard)
  or use the set with origin 0x18. RS16 skips a file whose unit already
  matches, so to change only the origin run it twice with different units.
* **C-152 (parse filename)** must leave DX at the end of the parsed name,
  as TurboDOS does: TZ80 takes the Z80 command tail from there, and GEN
  options (`;UF8D0`) depend on it.
* **C-13 (reset disk)** resets the DMA offset to 0080h; TZ80 relies on it.
* **Memory.** A 64K data group reports a base-page length of 0xFFFF; the
  TurboDOS C runtime (TASM, TLINK, PACKAGE) hangs in malloc otherwise.
* **Empty command tail** has length 0, as the TurboDOS command processor
  gives it.
* **Attributes** f1-f4, t2, t3 live in the host xattr `user.turbodos.attr`
  (the same one tdfsd uses), t1 is the host write bit. The filesystem needs
  user xattrs (ext4, xfs, btrfs; not tmpfs on older kernels).
* **Version.** T-12 reports TurboDOS 1.4 (0x14), John's decision.
* Unknown T-functions return AX = 0, as TurboDOS does. Things that can't
  work with one program at a time (DO, comm channels, network calls,
  physical disk utilities) fail with their documented failure value. Keep
  that, rather than faking success.
* The upstream code supports many compilers and Unix systems (AIX, Solaris,
  the BSDs, Haiku). Keep new code portable C99. The TurboDOS code already
  uses `<sys/xattr.h>` unguarded, so it builds on Linux only today; guard
  any new platform-specific call (as `F_OFD_SETLK` is) rather than add to
  that.

## Conventions

* C formatting follows `.clang-format` (Allman braces, 4-space indent).
  Keep the existing comment style: `//` comments, T-functions written
  `T-fcn N`, C-functions `C-fcn N`.
* Commit messages: a subject line, then a short body on what changed and
  why.
* Update TURBODOS.md when TurboDOS behaviour or an `EMU2_TDOS_*` variable
  changes; README.md stays mostly upstream's.
* Don't commit TurboDOS or CP/M programs (.CMD, .COM, .O): they are not
  ours to publish.

## Related repositories

All in the TurboDOS GitHub organisation:

| Repository | What it is |
|---|---|
| [tdfsd](https://github.com/TurboDOS/tdfsd) | Linux file server: node 0x0101, the link protocol, the 8086 drivers (CKTSER, CKTNE2, CKTVIO) and boot loaders |
| [RomWBW](https://github.com/TurboDOS/RomWBW) | Z80 TurboDOS 1.43 drivers for RomWBW boards (M80), incl. CKTWBW (serial) and CKTW55 (W5500) to tdfsd |
| [tpcnet](https://github.com/TurboDOS/tpcnet) | DOS clients of tdfsd over a packet driver: TPCRDR (INT 2Fh redirector) and TURBOPC.DRV |
| [emu2-cpm86-TurboDOS](https://github.com/TurboDOS/emu2-cpm86-TurboDOS) | CP/M-86 emulator with TurboDOS T-functions; runs TASM, TLINK, PACKAGE, and Z80 tools (M80, GEN) under TZ80.CMD |
| [TurboDOS86](https://github.com/TurboDOS/TurboDOS86) | TurboDOS 8086 1.43 OS module sources (.A), verified against the shipped .O files |

How they depend on each other:

* The link protocol lives in tdfsd `docs/link-protocol.md`. A change to it
  goes into `src/link.c`, the three 8086 drivers, CKTWBW and CKTW55 in
  RomWBW, and `src/link.inc` in tpcnet (which still speaks version 1).
* All TurboDOS system builds (8086 sysgen, Z80 M80/GEN) run under emu2 from
  emu2-cpm86-TurboDOS. Use a build from its default branch `local/cpm86`:
  older emus lack fixes the builds need (C-152 parse leaves DX at the end of
  the name, needed for GEN options under TZ80).
* The TurboDOS distribution itself (.O, .REL, .CMD, .COM, STDSLAVE.PKG) is
  not in any of these repositories and must not be committed: it is not ours
  to publish.

## The lab (John's machine)

`~/src/turbodos-lab` on nexus2 runs everything together: one tdfsd, three
8086 slaves in QEMU (serial, NE2000, virtio-net), three Z80 RomWBW masters
in SIMH, an SC126 (Z180, W5500) in EmulatorKit, and MS-DOS and FreeDOS PCs
with TPCRDR or TurboDOS/PC. Its README.md is the reference.

* `./lab up` / `./lab down` start and stop it, `./lab test` checks that
  every machine answers and sees the shared drive, `./lab status`,
  `./lab restart NAME`, `./lab log NAME`, `./lab build x86|z80|sc126|rom|tools`.
  Settings are in `lab.conf`; `./lab down; ./lab up` after a change.
* Its `tdfsd/`, `RomWBW/` and `emu2-cpm86-TurboDOS/` are clones of these
  repositories, and `./lab build` builds from them. tpcnet is in `~/src/tpcnet`.
* The lab machine cannot push to GitHub. Work done there comes back as a
  git bundle (plus a PR description) in the project files; a cloud session
  fetches the bundle, pushes the branch and opens the PR. Don't expect
  `git push` to work on nexus2.
* Consoles are telnet ports 2301-2303 (8086), 2311-2313 (Z80), 2321
  (SC126), 2331 (dos-1); fdos-1 is VNC only.
