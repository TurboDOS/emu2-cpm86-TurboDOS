// emu2's 8086, without its debug output.  Included rather than linked, so
// that the test for the debug output, done for each instruction, costs
// nothing.
#include "../src/dbg.h"

#define debug_active(type) 0
#define debug(...)         ((void)0)

// A variable for debug() only
#pragma GCC diagnostic ignored "-Wunused-variable"

#include "../src/cpu.c"
