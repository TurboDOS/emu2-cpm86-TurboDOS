# EMU86, which runs .CMD programs on TurboDOS-Zig: see README.md
#
#   make                               EMU86.X64, with GCC or Clang on x86-64
#   make ARCH=rv64 CC="zig cc"         EMU86.R64, with any Clang that has LLD
#   make ARCH=rv32 CC="zig cc"         EMU86.R32
#   make test                          tests on this machine

ARCH?=x64
OUT?=build

SRCS=start.S main.c sys.c core.c memmgr.c loader.c parse.c functions.c tfunctions.c
HDRS=emu86.h $(wildcard include/*.h) $(wildcard ../src/*.h) ../src/cpu.c emu86.ld

OPT=-O3
WARN=-Wall -Wextra
EMU_CFLAGS=-std=gnu11 $(OPT) $(WARN) -ffreestanding -fno-builtin -Iinclude\
 -fno-stack-protector -fno-pic -fno-asynchronous-unwind-tables

ARCH_x64=-m64 -mno-red-zone -fcf-protection=none -no-pie
ARCH_rv64=-target riscv64-freestanding-none -mcpu=baseline_rv64 -mcmodel=medany
ARCH_rv32=-target riscv32-freestanding-none -mcpu=baseline_rv32 -mcmodel=medany
EXT_x64=X64
EXT_rv64=R64
EXT_rv32=R32

PROGRAM=$(OUT)/EMU86.$(EXT_$(ARCH))

.PHONY: all test clean
all: $(PROGRAM)

$(PROGRAM): $(SRCS) $(HDRS) GNUmakefile | $(OUT)
	$(CC) $(EMU_CFLAGS) $(ARCH_$(ARCH)) -static -nostdlib -Wl,-T,emu86.ld -Wl,--build-id=none -s -o $@ $(SRCS)

$(OUT):
	mkdir -p $(OUT)

test: $(OUT)/test_emu86
	$(OUT)/test_emu86

$(OUT)/test_emu86: tests/test_emu86.c main.c core.c memmgr.c loader.c parse.c functions.c tfunctions.c $(HDRS) | $(OUT)
	$(CC) -std=gnu11 -O1 -g $(WARN) -o $@ -x c tests/test_emu86.c -Dmain=emu86_main -Dexit=emu86_exit main.c core.c memmgr.c loader.c parse.c functions.c tfunctions.c

clean:
	rm -f $(OUT)/EMU86.X64 $(OUT)/EMU86.R64 $(OUT)/EMU86.R32 $(OUT)/test_emu86
	test ! -d $(OUT) || rmdir $(OUT)
