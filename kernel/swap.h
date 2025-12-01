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

#define SWAP_MAGIC 0x4190307U // our course number!

#define SBSIZE (4096) // swap slot size
#define SWAP_CHUNK (SBSIZE / BSIZE)
#define SBLK(slot) ((slot) * SWAP_CHUNK) // swap slot offset in BSIZE

#ifdef BONUS
#define REFAULTED_FREQ_BOOST 16
#endif

struct superblock_swap {
  uint magic; // must be SWAP_MAGIC
  uint size;  // size of swap image (in 4KiB) including superblock
};

#ifdef SWAP
struct rssq {
  uint64 va;
  struct rssq *next;
#ifdef BONUS
  struct rssq *prev;
  uint8 freq;  // Frequency counter for enhanced second chance
#endif
};
#endif

extern struct superblock_swap sb_swap;
