#pragma once
// Internal interface between the CP/M-86 BDOS (cpm86.c) and the TurboDOS
// T-function layer (tdos86.c).  Not for use outside those two files.

#include <stdint.h>

// Current CP/M DMA address (segment:offset).
void cpm86_get_dma(uint16_t *seg, uint16_t *off);

// Logical geometry of a fabricated CP/M drive (0 = A).  Returns 0 on success.
//   blk_size    allocation block size in bytes
//   total       total blocks on the disk (DSM + 1)
//   dir_blocks  blocks reserved for the directory
//   free_blocks blocks not used by the directory or the drive's files
int cpm86_disk_info(int drive, unsigned *blk_size, unsigned *total, unsigned *dir_blocks,
                    unsigned *free_blocks);

// Current default drive (0 = A).
int cpm86_cur_drive(void);

// Delegate a CP/M FCB function to the DOS INT 21h FCB handler (AH = ah),
// returning AL.  The FCB must already be at DS:DX.
unsigned cpm86_bdos_via_dos(unsigned ah);
