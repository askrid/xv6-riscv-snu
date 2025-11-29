//----------------------------------------------------------------
//
//  4190.307 Operating Systems (Fall 2025)
//
//  Project #5: P3: Per-Process Paging
//
//  November 11, 2025
//
//  Jin-Soo Kim (jinsoo.kim@snu.ac.kr)
//  Systems Software & Architecture Laboratory
//  Dept. of Computer Science and Engineering
//  Seoul National University
//
//----------------------------------------------------------------

#include "types.h"
#include "param.h"
#include "riscv.h"
#include "memlayout.h"
#include "defs.h"
#include "stat.h"
#include "spinlock.h"
#include "swap.h"
#include "proc.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"
#include "file.h"

struct superblock_swap sb_swap;
int freeswap =  0;

static inline void
read_swapsb(int dev, struct superblock_swap *sb)
{
  struct buf *bp;

  bp = bread(dev, 0);
  memmove(sb, bp->data, sizeof(*sb));
  brelse(bp);
}

void
swapinit(int dev)
{
  read_swapsb(dev, &sb_swap);
  if (sb_swap.magic != SWAP_MAGIC)
    panic("invalid swap disk");
  printf("swap magic: %x\n", sb_swap.magic);
  printf("swap blocks: %d\n", sb_swap.size);    
  freeswap = sb_swap.size - 1;        // swap block 0 is reserved for swap superblock
}

void 
swapread(uint64 pa, int slot)
{
  int blk = SBLK(slot);
  struct buf *b;

  for (int i = 0; i < SWAP_CHUNK; i++)
  {
    b = bread(SWAPDEV, blk + i);
    memmove((void *)(pa + i*BSIZE), b->data, BSIZE);
    brelse(b);
  }
}

void
swapwrite(uint64 pa, int slot)
{
  int blk = SBLK(slot);
  struct buf *b;

  for (int i = 0; i < SWAP_CHUNK; i++)
  {
    b = bread(SWAPDEV, blk + i);
    memmove(b->data, (void *)(pa + i*BSIZE), BSIZE);
    bwrite(b);
    brelse(b);
  }
}

uint64
sys_rss_set(void)
{
  int quota;
  struct proc *p = myproc();

  argint(0, &quota);
  if(quota <= 0)
    return 0;

  p->rss.quota = quota;
  return 1;
}

uint64
sys_rss_get(void)
{
  struct proc *p = myproc();

  return p->rss.quota;
}

uint64
sys_rss_stat(void)
{
  uint64 addr;
  struct proc *p = myproc();

  argaddr(0, &addr);
  if(copyout(p->pagetable, addr, (char *)&p->rss, sizeof(p->rss)) < 0)
    return 0;

  return 1;
}

uint64
sys_meminfo(void)
{

  return freemem + freeswap;
}
