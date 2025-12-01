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
// Statically allocate the rssq pool to avoid kalloc memory overhead.
#define NRSSQENTRY (NPROC * 400)
static struct rssq rssq_pool[NRSSQENTRY];
static struct rssq *rssq_freelist;
static struct spinlock rssq_freelist_lk;

// Swap slots bitmap tracks which slots are in use.
static char *swapslots;
static struct spinlock swapslots_lk;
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
// Initialize the rssq freelist.
static void
rssq_init(void)
{
  rssq_freelist = 0;
  for (int i = 0; i < NRSSQENTRY; i++) {
    rssq_pool[i].next = rssq_freelist;
    rssq_freelist = &rssq_pool[i];
  }
}

// Allocate an entry from the rssq freelist.
static struct rssq *
rssq_alloc(void)
{
  acquire(&rssq_freelist_lk);
  struct rssq *e = rssq_freelist;
  if (e) {
    rssq_freelist = e->next;
    e->next = 0;
  }
  release(&rssq_freelist_lk);
  return e;
}

// Return an entry to the rssq freelist.
static void
rssq_free(struct rssq *e)
{
  acquire(&rssq_freelist_lk);
  e->va = 0;
  e->next = rssq_freelist;
#ifdef BONUS
  e->prev = 0; // Treat as singly-linked list in the freelist.
  e->freq = 0;
#endif
  rssq_freelist = e;
  release(&rssq_freelist_lk);
}

// Initialize the swapslots bitmap page.
static void
swapslots_init(void)
{
  if ((swapslots = kalloc()) == 0) // Maximum 4,096 * 8 = 32,768 slots.
    panic("swapslots_init: kalloc fail");
  memset(swapslots, 0, PGSIZE);
  // The first slot is used for the superblock.
  swapslots[0] |= 1;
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
  initlock(&rssq_freelist_lk, "rssq_freelist");
  initlock(&swapslots_lk, "swapslots");
  rssq_init();
  swapslots_init();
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
  int slot = -1;
  acquire(&swapslots_lk);
  // Search for a free slot starting from 1 (slot 0 is superblock)
  for (int i = 1; i < (int)sb_swap.size; i++) {
    int byte = i / 8;
    int bit = i % 8;
    if ((swapslots[byte] & (1 << bit)) == 0) {
      swapslots[byte] |= (1 << bit);
      freeswap--;
      slot = i;
      break;
    }
  }
  release(&swapslots_lk);
  return slot;
}

// Free a swap slot
void
swapfree(int slot)
{
  if (slot <= 0 || slot >= (int)sb_swap.size)
    panic("swapfree: invalid slot");
  acquire(&swapslots_lk);
  int byte = slot / 8;
  int bit = slot % 8;
  if ((swapslots[byte] & (1 << bit)) == 0)
    panic("swapfree: slot not allocated");
  swapslots[byte] &= ~(1 << bit);
  freeswap++;
  release(&swapslots_lk);
}

// Add a page's VA to the process's rss queue.
void
rssq_add(struct proc *p, uint64 va)
{
  struct rssq *e = rssq_alloc();
  if (!e)
    panic("rssq_add: pool exhausted");
  
  e->va = va;

#ifdef BONUS
  e->freq = 0;  // New pages start with no frequency history
  
  // Thrashing detection: check if this page was recently evicted
  for (int i = 0; i < EVICT_HISTSIZE; i++) {
    if (p->evict_hist[i] == va) {
      e->freq = REFAULTED_FREQ_BOOST;  // Boost protection for thrashing pages
      p->evict_hist[i] = 0;  // Clear from history
      break;
    }
  }
  
  // New entry becomes clock's prev.
  if (p->rssq_clock == 0) {
    e->next = e;
    e->prev = e;
    p->rssq_clock = e;
  } else {
    e->next = p->rssq_clock;
    e->prev = p->rssq_clock->prev;
    p->rssq_clock->prev->next = e;
    p->rssq_clock->prev = e;
  }
#else
  // New entry becomes tail.
  e->next = 0;
  if (p->rssq_tl) {
    p->rssq_tl->next = e;
  } else {
    p->rssq_hd = e;
  }
  p->rssq_tl = e;
#endif
}

// Remove a specific page's VA from the process's rss queue.
void
rssq_remove(struct proc *p, uint64 va)
{
#ifdef BONUS
  if (p->rssq_clock == 0)
    return;

  struct rssq *cur = p->rssq_clock;
  do {
    if (cur->va == va) {
      if (cur->next == cur) { // Only one entry in the queue
        p->rssq_clock = 0;
      } else {
        cur->prev->next = cur->next;
        cur->next->prev = cur->prev;
        if (p->rssq_clock == cur) // Proceed clock if removed
          p->rssq_clock = cur->next;
      }
      rssq_free(cur);
      return;
    }
    cur = cur->next;
  } while (cur != p->rssq_clock);
#else
  struct rssq **pp = &p->rssq_hd;
  struct rssq *prev = 0;
  
  while (*pp) {
    if ((*pp)->va == va) {
      struct rssq *e = *pp;
      *pp = e->next;
      if (p->rssq_tl == e) {
        p->rssq_tl = prev;
      }
      rssq_free(e);
      return;
    }
    prev = *pp;
    pp = &(*pp)->next;
  }
#endif
}

// Clear the entire rss queue.
void
rssq_clear(struct proc *p)
{
#ifdef BONUS
  if (p->rssq_clock != 0) {
    struct rssq *start = p->rssq_clock;
    struct rssq *cur = start;
    do {
      struct rssq *next = cur->next;
      rssq_free(cur);
      cur = next;
    } while (cur != start);
    p->rssq_clock = 0;
  }
  
  for (int i = 0; i < EVICT_HISTSIZE; i++)
    p->evict_hist[i] = 0;
  p->evict_idx = 0;
#else
  struct rssq *e = p->rssq_hd;
  while (e) {
    struct rssq *next = e->next;
    rssq_free(e);
    e = next;
  }
  p->rssq_hd = p->rssq_tl = 0;
#endif
}

// Get victim VA from the head of the rss queue (oldest page).
uint64
rssq_victim(struct proc *p)
{
#ifdef BONUS
  // Second chance with frequency counter
  if (p->rssq_clock == 0)
    return -1;
  
  struct rssq *start = p->rssq_clock;
  struct rssq *best_victim = 0;
  uint8 best_freq = 255;
  
  // Scan for victim: prefer A=0 pages with lowest freq
  do {
    pte_t *pte = walk(p->pagetable, p->rssq_clock->va, 0);
    if (pte && (*pte & PTE_V)) {
      if (*pte & PTE_A) {
        // Page accessed: clear A, increment freq, give second chance
        *pte &= ~PTE_A;
        if (p->rssq_clock->freq < 255)
          p->rssq_clock->freq++;
      } else {
        // Page not accessed: candidate for eviction
        if (p->rssq_clock->freq < best_freq) {
          best_freq = p->rssq_clock->freq;
          best_victim = p->rssq_clock;
        }
      }
    }
    p->rssq_clock = p->rssq_clock->next;
  } while (p->rssq_clock != start);
  
  // If found a victim with A=0, use it
  if (best_victim) {
    p->rssq_clock = best_victim;
    return best_victim->va;
  }
  
  // All pages had A bit set - apply decay and pick lowest freq
  best_freq = 255;
  best_victim = p->rssq_clock;
  do {
    // Decay: right-shift to forget old history
    p->rssq_clock->freq >>= 1;
    if (p->rssq_clock->freq < best_freq) {
      best_freq = p->rssq_clock->freq;
      best_victim = p->rssq_clock;
    }
    p->rssq_clock = p->rssq_clock->next;
  } while (p->rssq_clock != start);
  
  p->rssq_clock = best_victim;
  return best_victim->va;
#else
  // FIFO
  if (!p->rssq_hd)
    return -1;
  return p->rssq_hd->va;
#endif
}

// Build the rss queue by scanning the pagetable (for fork child and exec).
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
int
swapout(struct proc *p, uint64 va)
{
  pte_t *pte = walk(p->pagetable, va, 0);
  if (pte == 0 || (*pte & PTE_V) == 0)
    panic("swapout: invalid page");
  
  // Allocate a swap slot
  int slot = swapalloc();
  if (slot < 0)
    return -1;  // Out of swap slots.
  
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
  
  // Remove from the rss queue.
  rssq_remove(p, va);
  
  // Update stats
  p->rss.rss--;
  p->rss.nrss++;
  p->rss.swapouts++;

#ifdef BONUS
  // Record evicted VA for thrashing detection
  p->evict_hist[p->evict_idx % EVICT_HISTSIZE] = va;
  p->evict_idx++;
#endif
  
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
#ifdef BONUS
  *pte |= PTE_A;
#endif
  
  // Flush TLB
  sfence_vma();
  
  // Add back to the rss queue.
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
