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

## Git workflow (required)

These rules apply to every agent and every change, including one-line and
documentation changes. They are the same in all TurboDOS repositories. Only
John can waive one, for the change at hand.

"The default branch" is `main`, except in emu2-cpm86-TurboDOS, where it is
`local/cpm86`.

**Branch, commit, pull request**

1. **Never commit or push to the default branch.** Check with
   `git status -sb` before the first edit and again before each commit. If
   you are on the default branch, make a branch first.
2. **Start from the current default branch:** `git fetch origin`, then
   `git switch -c TOPIC origin/DEFAULT`. Use a short topic name
   (`assign-keep-node`), or the branch your session was given. If the
   checkout has someone else's changes, or another agent is using it, leave
   it alone and work in your own `git worktree` or clone.
3. **One subject per branch.** Put unrelated fixes in their own branch and
   pull request. Split large work into commits that each build.
4. **Stage files by name** and read `git diff --cached` before you commit.
   Leave out build outputs, logs, credentials and stray edits.
5. **Push the branch and open a pull request** to the default branch. Work
   that is only in a local clone is not finished.
6. **Don't merge until John says so for that pull request.** Passing checks
   are not permission. Merge with a merge commit, as the history does.
7. **Don't rewrite shared history.** No force-push to the default branch or
   to a branch someone else uses, and no deleting branches, tags or commits
   you didn't make.

If you find you have committed to the default branch but not pushed, move
the commits to a branch. If you have pushed, stop and tell John: don't
revert or force-push on your own.

**Check your work before you ask for a merge**

1. Run the checks in this file that cover what you changed, on the commit
   you push. If you change anything afterwards, run them again.
2. For a bug fix or a new feature, show it working: add or extend a test
   where the repository has a place for one, otherwise run the real program.
3. Read the whole diff against the default branch (`git diff
   origin/DEFAULT...HEAD`) as a reviewer would. Look for leftovers, files
   that don't belong, and documentation the change makes wrong.
4. If the change affects another repository (see "Related repositories"),
   open its pull request too and link the two.
5. In the pull request, say what changed and why, list the commands you ran
   with their results, and list what you did **not** test and why (no
   hardware, no TurboDOS tools, and so on).
6. Report failures as they are. Never skip, weaken or delete a test to make
   it pass, and never write "verified" about something you didn't run.

## Read the TurboDOS manuals first (required)

Before you plan any code, read what the TurboDOS manuals say about the
part you are changing, starting with the Implementor's Guide. TurboDOS
already decides where most things belong: which module, which driver
entry, which message. A plan made from memory, or from how other systems
work, puts things in the wrong place. Example: a plan put the slave
download in the wrong place, while the Implementor's Guide (chapter 5,
"Driver Interface") makes failure recovery and the download the circuit
driver's job, and the CompuPro master circuit driver MCNCPS (TurboDOS86
`MCNCPS.A`) shows how it is done.

Say in your plan, and in the pull request, which chapters you read. If
the manuals and existing code disagree, tell John before you pick one.

Where to find them: the Markdown manuals (converted from the original
manuals, with the 1.43 release updates) are in the TurboDOS86 repository,
[`docs/manuals/`](https://github.com/TurboDOS/TurboDOS86/tree/main/docs/manuals),
which every agent can read; start at its README.md. In a TurboDOS86
checkout they are at `docs/manuals/`. The roadmap and its plans are in
TurboDOS86 [`docs/plans/`](https://github.com/TurboDOS/TurboDOS86/tree/main/docs/plans),
starting at `ROADMAP.md`: read those too before planning bigger work.

Other copies: `/home/jrl/turbodos_docs/markdown/` on nexus2 (the
working copy, with `pdf/` and `docx/` next to it) and
`/mnt/project-files/turbodos_markdown/` in cloud sessions of John's
TurboDOS project. A correction to a manual goes into TurboDOS86
`docs/manuals/` through a pull request, like any other change.

What to read:

| Manual (folder in `docs/manuals/`) | Read it for |
|---|---|
| 8086 Implementor's Guide (`8086-implementors-guide/`) | architecture, system generation (TLINK, .GEN/.PAR), coding conventions, the driver interface (console, disk, circuit, download), the sample drivers |
| Z80 Implementor's Guide (`z80-implementors-guide/`) | the same for Z80 (GEN, M80 drivers): RomWBW work |
| 8086 and Z80 Programmer's Guides | file system, C-functions and T-functions, TASM, TLINK, TBUG |
| User's Guide (`users-guide/`) | commands and what the user sees |
| TurboDOS/PC Guide (`turbodos-pc-guide/`) | TurboDOS/PC and its network driver: tpcnet work |
| `release-1.43-bulletin.md` | what 1.43 changed (T-functions 44-49 and more) |

The module sources in TurboDOS86 (8086) and TurboDOS_Z80 show how the
shipped system does what the manuals describe.

## Layout

| Path | What it is |
|---|---|
| `src/tdos86.c`, `tdos86.h` | TurboDOS T-functions (INT 0DFh), attributes in xattrs, FIFO files, print jobs |
| `src/cpm86.c` | CP/M-86 BDOS, including the TurboDOS C-functions; calls into tdos86 |
| `src/dos.c` | MS-DOS INT 21h |
| `src/cpu.c`, `dis.c`, `dbg.c` | CPU core, disassembler, debug logging (`EMU2_DEBUG`) |
| `src/main.c`, `loader.c` | options, program loading (.CMD, .EXE, .COM) |
| `emu86/` | `EMU86`, the program that runs `.CMD` files on the TurboDOS-Zig kernel: `src/cpu.c` and its own loader and functions (`emu86/README.md`) |
| `tests/` | `make test`: CP/M-86 relocation, CPU level, timer, ASM86 truncation |
| `TURBODOS.md` | TurboDOS support, limits and `EMU2_TDOS_*` / `EMU2_CPM_LIST` variables |

## Build and test

```sh
make            # GNUmakefile + platform.mk, C99, builds ./emu2
make test       # all suites must pass; the ASM86 one SKIPs without asm86.cmd
make emu86      # emu86/build/EMU86.X64
```

Run `make test` after any change to `src/` or `emu86/`. A change to
`src/cpu.c` also changes `EMU86`: run `tests/run_cmd.py` of TurboDOS-Zig too. A new source file goes into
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

## Nightly and stable systems (required)

John (2026-12-28): the systems built from these repositories come in two
kinds, so that none of them falls behind and visitors only get tested
builds.

* **Nightly: the lab** on nexus2 follows the default branch of every
  repository. It is rebuilt from them every night and checked with
  `./lab test`.
* **Stable: everything else.** The live demo, the board zips, the release
  images, pxe01's images and floppies, turbodos01, `tdfsd-member` on the
  Pi and the boards themselves change only at a release that John tags
  (`v1.44`, `v1.45` and so on). The published manuals are the exception: see
  "Manuals and PDFs".

**Nightly**

1. A nightly job on nexus2 pulls each default branch, rebuilds the lab
   machines the new commits reach (table below), runs `./lab test`, and
   reports the result. It keeps the build it replaces, as
   `work/lab-before-<commit>/RESTORE.txt` does, and puts it back if the test
   fails. The job runs at 04:00 (`nightly/nightly.py` in the lab, see "The
   nightly update" in its README), so don't rebuild the lab by hand after a
   merge. `./lab nightly` shows the last result.
2. A failed nightly is a bug in the default branch: fix it with a pull
   request, as any other.
3. The lab's pcsmp-fat: check for Telnet and VNC users before a restart. If
   someone is connected, leave it for the next night (the job) or ask John
   (by hand).
4. After a new tdfsd binary in the lab, John reruns `setcap` with sudo. The
   nightly job leaves the running tdfsd alone until he has.

**Stable**

1. Only when John tags a release, build every stable system from that tag,
   not from the default branch, and test each as its README says.
2. Files in git (the zips and images) go into a follow-up pull request.
   Every version stays in the history, so they change only at a release.
   Copy them to `/mnt/project-files/` as well, beside the copies that are
   already there.
3. Running machines get the new build only then. First keep what you
   replace, and say where the copy is.
4. Proxmox only through proxmox-iac, never by hand. Files on a board's own
   disk (the Min-eZ's M:, the Agon's SD card) need John's yes each time.
5. If a session can't reach a machine (nexus2, the Pi, a board), say so and
   list what is still to be updated.

| Source | Nightly (the lab) | Stable (at a release) |
|---|---|---|
| tdfsd `src/` | the lab's tdfsd | `tdfsd-member` on the Pi |
| tdfsd `turbodos/`, `boot/` | x86-1 to x86-3, the pcsmp machines | the live demo, the pcsmp image (`pcsmp/build.sh` takes `CONANS.A`), pxe01's images, turbodos01 |
| RomWBW | z80-1 to z80-3, sc126-1 (`./lab build z80`, `sc126`) | `turbodos-VERSION-z80-simh.zip` in TurboDOS_Z80 `images/` (`release/mkz80.sh`) |
| TurboDOS86 OS modules, `pcsmp/`, `tools/` | pcsmp, pcsmp-fat, smp, smp-sa, the x86 slaves | the live demo (`live-demo/`), `images/turbodos-VERSION-pcsmp.zip` (`release/mkpcsmp.sh`), the SMP PCs that pxe01 boots, turbodos01 |
| TurboDOS86 `docs/manuals/` | none | the manuals in the live demo (the PDFs and nexus2: at every change, see "Manuals and PDFs") |
| TurboDOS_Z80 OS modules, `cmds/` | every Z80 machine in the lab | the Z80 SIMH image, the Min-eZ and Agon zips, the Z80 part of the pcsmp image, the Min-eZ, the Agon |
| TurboDOS_Z80 `Min-Ez/`, `Agon/` | none (the boards are not in the lab) | that board's zip, that board (John's yes for its disk) |
| tpcnet | the dos-1 and fdos-1 floppies | the live demo (TPCRDR, and CKTRDR built from `tpcrdr.asm`), pxe01's floppies, turbodos01 |
| emu2-cpm86-TurboDOS | the lab's tools (`./lab build tools`) | none: it builds the others |

## Manuals and PDFs (required)

John (2026-12-28): whenever the manuals change, make their PDFs again and
put them in the repository and on nexus2. This also holds between releases.
The quick start guides count as manuals.

| Text (the master) | PDF | Command |
|---|---|---|
| TurboDOS86 `docs/manuals/` | TurboDOS86 `docs/pdf/` | `python3 docs/tools/build_pdfs.py docs/manuals docs/pdf` |
| TurboDOS_Z80 `Min-Ez/package/Min-eZ-Quick-Start.md`, `Agon/package/AgonLight2-Quick-Start.md` | beside the text | `DOCTOOLS=.../TurboDOS86/docs/tools package/mkpackage.py --guide BOARD` |

1. Commit the new PDFs in the same pull request as the text, and look at the
   changed pages first. Commit only the PDFs whose text changed.
2. After the merge, copy the changed PDFs from the default branch to
   `/home/jrl/turbodos_docs/pdf/` on nexus2, and the changed files of its
   `markdown/`, `wiki/` and `docx/` too. If you can't reach nexus2, say so and
   list the files.
3. A change in another repository that changes what a manual says needs the
   manual's pull request, with the PDFs, too.

TurboDOS86 `docs/tools/README.md` has the requirements and the details.

## Related repositories

All in the TurboDOS GitHub organisation:

| Repository | What it is |
|---|---|
| [tdfsd](https://github.com/TurboDOS/tdfsd) | Linux file server: node 0x0101, the link protocol, the 8086 drivers (CKTSER, CKTNE2, CKTVIO) and boot loaders |
| [RomWBW](https://github.com/TurboDOS/RomWBW) | Z80 TurboDOS drivers for RomWBW boards (M80), incl. CKTWBW (serial) and CKTW55 (W5500) to tdfsd |
| [tpcnet](https://github.com/TurboDOS/tpcnet) | DOS clients of tdfsd over a packet driver: TPCRDR (INT 2Fh redirector) and TURBOPC.DRV |
| [emu2-cpm86-TurboDOS](https://github.com/TurboDOS/emu2-cpm86-TurboDOS) | CP/M-86 emulator with TurboDOS T-functions; runs TASM, TLINK, PACKAGE, and Z80 tools (M80, GEN) under TZ80.CMD |
| [TurboDOS86](https://github.com/TurboDOS/TurboDOS86) | TurboDOS 8086 OS module sources (.A), verified against the shipped .O files |
| [TurboDOS_Z80](https://github.com/TurboDOS/TurboDOS_Z80) | TurboDOS Z80 OS module sources (.MAC), verified against the shipped .REL files, and the Min-eZ (eZ80) drivers |

How they depend on each other:

* The link protocol lives in tdfsd `docs/link-protocol.md`. A change to it
  goes into `src/link.c`, the three 8086 drivers, CKTWBW and CKTW55 in
  RomWBW, and `src/link.inc` in tpcnet (which still speaks version 1).
* All TurboDOS system builds (8086 sysgen, Z80 M80/GEN) run under emu2 from
  emu2-cpm86-TurboDOS. Use a build from its default branch `local/cpm86`:
  older emus lack fixes the builds need (C-152 parse leaves DX at the end of
  the name, needed for GEN options under TZ80).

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
* nexus2 can push to GitHub: `gh` is signed in as John and is git's
  credential helper for github.com. Push a branch and open the PR from
  there; git bundles are no longer needed.
* Consoles are telnet ports 2301-2303 (8086), 2311-2313 (Z80), 2321
  (SC126), 2331 (dos-1); fdos-1 is VNC only.
