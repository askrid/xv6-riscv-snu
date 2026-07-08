//
// RAM-backed block disk
//
#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"

static uchar *disk = (uchar *)RAMDISK;

void
virtio_disk_init(void)
{
  // fs.img is already in RAM at RAMDISK.
}

void
virtio_disk_rw(struct buf *b, int write)
{
  uchar *blk = disk + (uint64)b->blockno * BSIZE;
  if(write)
    memmove(blk, b->data, BSIZE);   // bwrite
  else
    memmove(b->data, blk, BSIZE);   // bread
  b->disk = 0;
}

void
virtio_disk_intr(void)
{
  // synchronous ramdisk raises no interrupt.
}
