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

#ifdef SWAP
// FIFO entry pool - static allocation to avoid kalloc overhead
#define NRSSQENTRY (NPROC * 400)
static struct rssq_entry rssq_entries[NRSSQENTRY];
static struct rssq_entry *rssq_freelist;

// Swap slot bitmap - track which slots are in use
// Slot 0 is reserved for superblock, usable slots are 1 to sb_swap.size-1
static char *swap_bitmap;
static int swap_bitmap_size;
#endif

static inline void
read_swapsb(int dev, struct superblock_swap *sb)
{
  struct buf *bp;

  bp = bread(dev, 0);
  memmove(sb, bp->data, sizeof(*sb));
  brelse(bp);
}

#ifdef SWAP
// Initialize the FIFO entry pool
static void
rssq_entries_init(void)
{
  rssq_freelist = 0;
  for (int i = 0; i < NRSSQENTRY; i++) {
    rssq_entries[i].next = rssq_freelist;
    rssq_freelist = &rssq_entries[i];
  }
}

// Allocate an entry from the pool
static struct rssq_entry *
rssq_entries_alloc(void)
{
  struct rssq_entry *e = rssq_freelist;
  if (e) {
    rssq_freelist = e->next;
    e->next = 0;
  }
  return e;
}

// Return an entry to the pool
static void
rssq_entries_free(struct rssq_entry *e)
{
  e->next = rssq_freelist;
  rssq_freelist = e;
}
#endif

void
swapinit(int dev)
{
  read_swapsb(dev, &sb_swap);
  if (sb_swap.magic != SWAP_MAGIC)
    panic("invalid swap disk");
  printf("swap magic: %x\n", sb_swap.magic);
  printf("swap blocks: %d\n", sb_swap.size);    
  freeswap = sb_swap.size - 1;        // swap block 0 is reserved for swap superblock

#ifdef SWAP
  // Initialize FIFO entry pool
  rssq_entries_init();
  
  // Allocate and initialize swap bitmap
  // Each byte tracks 8 slots, round up
  swap_bitmap_size = (sb_swap.size + 7) / 8;
  swap_bitmap = kalloc();
  if (swap_bitmap == 0)
    panic("swapinit: cannot allocate swap bitmap");
  memset(swap_bitmap, 0, PGSIZE);
  // Mark slot 0 as used (superblock)
  swap_bitmap[0] |= 1;
#endif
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

#ifdef SWAP
// Allocate a swap slot. Returns slot number or -1 if no slots available.
int
swapalloc(void)
{
  // Search for a free slot starting from 1 (slot 0 is superblock)
  for (int i = 1; i < (int)sb_swap.size; i++) {
    int byte = i / 8;
    int bit = i % 8;
    if ((swap_bitmap[byte] & (1 << bit)) == 0) {
      swap_bitmap[byte] |= (1 << bit);
      freeswap--;
      return i;
    }
  }
  return -1;  // No free slots
}

// Free a swap slot
void
swapfree(int slot)
{
  if (slot <= 0 || slot >= (int)sb_swap.size)
    panic("swapfree: invalid slot");
  int byte = slot / 8;
  int bit = slot % 8;
  if ((swap_bitmap[byte] & (1 << bit)) == 0)
    panic("swapfree: slot not allocated");
  swap_bitmap[byte] &= ~(1 << bit);
  freeswap++;
}

// Add a page's VA to the process's FIFO queue (at tail)
void
rssq_add(struct proc *p, uint64 va)
{
  struct rssq_entry *e = rssq_entries_alloc();
  if (!e)
    panic("rssq_add: pool exhausted");
  
  e->va = va;
  e->next = 0;
  
  if (p->rssq_tail) {
    p->rssq_tail->next = e;
  } else {
    p->rssq_head = e;
  }
  p->rssq_tail = e;
}

// Remove a specific page's VA from the process's FIFO queue
void
rssq_remove(struct proc *p, uint64 va)
{
  struct rssq_entry **pp = &p->rssq_head;
  struct rssq_entry *prev = 0;
  
  while (*pp) {
    if ((*pp)->va == va) {
      struct rssq_entry *e = *pp;
      *pp = e->next;
      if (p->rssq_tail == e) {
        p->rssq_tail = prev;
      }
      rssq_entries_free(e);
      return;
    }
    prev = *pp;
    pp = &(*pp)->next;
  }
}

// Clear the entire FIFO queue (for freeproc)
void
rssq_clear(struct proc *p)
{
  struct rssq_entry *e = p->rssq_head;
  while (e) {
    struct rssq_entry *next = e->next;
    rssq_entries_free(e);
    e = next;
  }
  p->rssq_head = p->rssq_tail = 0;
}

// Get victim VA from head (oldest page)
uint64
rssq_victim(struct proc *p)
{
  if (!p->rssq_head)
    return -1;
  return p->rssq_head->va;
}

// Build FIFO queue by scanning pagetable (for fork child and exec)
void
build_rssq(struct proc *p)
{
  rssq_clear(p);
  for (uint64 va = 0; va < p->sz; va += PGSIZE) {
    pte_t *pte = walk(p->pagetable, va, 0);
    if (pte && (*pte & PTE_V)) {
      rssq_add(p, va);
    }
  }
}

// Swap out a page. Returns 0 on success, -1 on failure.
// Note that this function can sleep.
static int
swapout(struct proc *p, uint64 va)
{
  pte_t *pte = walk(p->pagetable, va, 0);
  if (pte == 0 || (*pte & PTE_V) == 0)
    panic("swapout: invalid page");
  
  // Allocate a swap slot
  int slot = swapalloc();
  if (slot < 0)
    return -1;  // Out of swap space
  
  // Get physical address and write to swap
  uint64 pa = PTE2PA(*pte);
  swapwrite(pa, slot);
  
  // Free the physical page
  kfree((void *)pa);
  
  // Update PTE: clear V, set S, store slot in upper bits, preserve flags
  uint flags = *pte & (PTE_R | PTE_W | PTE_X | PTE_U);
  *pte = ((uint64)slot << 10) | flags | PTE_S;
  
  // Flush TLB
  sfence_vma();
  
  // Remove from FIFO queue
  rssq_remove(p, va);
  
  // Update stats
  p->rss.rss--;
  p->rss.nrss++;
  p->rss.swapouts++;
  
  return 0;
}

// Swap in a page. Returns physical address on success, 0 on failure.
// Note that this function can sleep.
uint64
swapin(uint64 va)
{
  struct proc *p = myproc();
  va = PGROUNDDOWN(va);
  
  pte_t *pte = walk(p->pagetable, va, 0);
  if (pte == 0 || (*pte & PTE_S) == 0)
    panic("swapin: not a swapped page");
  
  // Extract slot number from PTE
  int slot = *pte >> 10;
  
  // Allocate physical memory
  char *mem = kalloc();
  if (mem == 0)
    return 0;  // Out of memory
  
  // Read from swap
  swapread((uint64)mem, slot);
  
  // Free the swap slot
  swapfree(slot);
  
  // Restore PTE: set V, clear S, store PA, restore flags
  uint flags = *pte & (PTE_R | PTE_W | PTE_X | PTE_U);
  *pte = PA2PTE(mem) | flags | PTE_V;
  
  // Flush TLB
  sfence_vma();
  
  // Add back to FIFO queue
  rssq_add(p, va);
  
  // Update stats
  p->rss.rss++;
  p->rss.nrss--;
  p->rss.swapins++;
  
  return (uint64)mem;
}

// Enforce RSS quota by swapping out pages until rss <= quota
// Returns 0 on success, -1 on failure
int
enforce_rss_quota(struct proc *p)
{
  while (p->rss.rss > p->rss.quota) {
    uint64 victim_va = rssq_victim(p);
    if (victim_va == (uint64)-1) {
      return -1;  // No pages to evict
    }
    if (swapout(p, victim_va) < 0) {
      return -1;  // Out of swap space
    }
  }
  return 0;
}
#endif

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
#ifdef SWAP
  // Snapshot stats BEFORE copyout to avoid self-swap issues
  struct rss_stats snapshot = p->rss;
  if(copyout(p->pagetable, addr, (char *)&snapshot, sizeof(snapshot)) < 0)
    return 0;
#else
  if(copyout(p->pagetable, addr, (char *)&p->rss, sizeof(p->rss)) < 0)
    return 0;
#endif

  return 1;
}

uint64
sys_meminfo(void)
{

  return freemem + freeswap;
}
