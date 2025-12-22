#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <assert.h>

#define stat xv6_stat  // avoid clash with host struct stat
#include "kernel/types.h"
#include "kernel/fs.h"
#include "kernel/stat.h"
#include "kernel/param.h"

#ifndef static_assert
#define static_assert(a, b) do { switch (0) case 0: case (a): ; } while (0)
#endif

#ifdef SNU
#define NINODES (NBG * INODE_PER_BG * IPB)  // 1280
#else
#define NINODES 200  // Original xv6
#endif

// Disk layout:
// [ boot block | sb block | log | inode blocks | free bit map | data blocks ]

#ifndef SNU
int nbitmap = FSSIZE/BPB + 1;
int ninodeblocks = NINODES / IPB + 1;
#endif
int nlog = LOGBLOCKS+1;   // Header followed by LOGBLOCKS data blocks.
int nmeta;    // Number of meta blocks (boot, sb, nlog, inode, bitmap)
int nblocks;  // Number of data blocks

int fsfd;
struct superblock sb;
char zeroes[BSIZE];
uint freeinode = 1;
#ifndef SNU
uint freeblock;
#endif

#ifdef SNU
// xFFS global variables
struct gdt_t gdt;           // GDT structure
uint used_data_bg[NBG];     // Data blocks used per group
uint used_inodes_bg[NBG];   // Inodes used per group (for GDT)
uint dirs_per_bg[NBG];      // Directories per group (for ndirs)
#endif


#ifndef SNU
void balloc(int);
#endif
void wsect(uint, void*);
void winode(uint, struct dinode*);
void rinode(uint inum, struct dinode *ip);
void rsect(uint sec, void *buf);
uint ialloc(ushort type);
void iappend(uint inum, void *p, int n);
void die(const char *);

#ifdef SNU
uint dalloc(void);
void bmwrite(void);
#endif

// convert to riscv byte order
ushort
xshort(ushort x)
{
  ushort y;
  uchar *a = (uchar*)&y;
  a[0] = x;
  a[1] = x >> 8;
  return y;
}

uint
xint(uint x)
{
  uint y;
  uchar *a = (uchar*)&y;
  a[0] = x;
  a[1] = x >> 8;
  a[2] = x >> 16;
  a[3] = x >> 24;
  return y;
}

int
main(int argc, char *argv[])
{
  int i, cc, fd;
  uint rootino, inum, off;
  struct dirent de;
  char buf[BSIZE];
  struct dinode din;


  static_assert(sizeof(int) == 4, "Integers must be 4 bytes!");

  if(argc < 2){
    fprintf(stderr, "Usage: mkfs fs.img files...\n");
    exit(1);
  }

  assert((BSIZE % sizeof(struct dinode)) == 0);
  assert((BSIZE % sizeof(struct dirent)) == 0);
#ifdef SNU
  assert(sizeof(struct superblock) <= BSIZE);
  assert(sizeof(struct gdt_t) <= BSIZE);
#endif

  fsfd = open(argv[1], O_RDWR|O_CREAT|O_TRUNC, 0666);
  if(fsfd < 0)
    die(argv[1]);

#ifdef SNU
  // xFFS layout
  nmeta = HEADER_BLOCKS;  // boot + super + log + GDT = 40
  nblocks = NBG * DATA_PER_BG;  // 10 * 2039 = 20390

  sb.magic = FSMAGIC;
  sb.size = xint(FSSIZE);
  sb.nblocks = xint(nblocks);
  sb.ninodes = xint(NINODES);
  sb.nlog = xint(nlog);
  sb.logstart = xint(2);
  sb.nbg = xint(NBG);
  sb.nblks_per_bg = xint(BLOCKS_PER_BG);
  sb.nblks_inode_per_bg = xint(INODE_PER_BG);
  sb.nblks_bitmap_per_bg = xint(BITMAP_PER_BG);
  // Legacy fields - set to 0 for xFFS
  sb.inodestart = xint(0);
  sb.bmapstart = xint(0);

  // Initialize block group tracking
  for(i = 0; i < NBG; i++){
    used_data_bg[i] = 0;
    used_inodes_bg[i] = 0;
    dirs_per_bg[i] = 0;
  }
#else
  // Original xv6 layout
  // 1 fs block = 1 disk sector
  nmeta = 2 + nlog + ninodeblocks + nbitmap;
  nblocks = FSSIZE - nmeta;

  sb.magic = FSMAGIC;
  sb.size = xint(FSSIZE);
  sb.nblocks = xint(nblocks);
  sb.ninodes = xint(NINODES);
  sb.nlog = xint(nlog);
  sb.logstart = xint(2);
  sb.inodestart = xint(2+nlog);
  sb.bmapstart = xint(2+nlog+ninodeblocks);

  printf("nmeta %d (boot, super, log blocks %u, inode blocks %u, bitmap blocks %u) blocks %d total %d\n",
         nmeta, nlog, ninodeblocks, nbitmap, nblocks, FSSIZE);

  freeblock = nmeta;     // the first free block that we can allocate
#endif

  // Zero the entire disk
  for(i = 0; i < FSSIZE; i++)
    wsect(i, zeroes);

  // Write superblock
  memset(buf, 0, sizeof(buf));
  memmove(buf, &sb, sizeof(sb));
  wsect(1, buf);

  // Create root directory
  rootino = ialloc(T_DIR);
  assert(rootino == ROOTINO);

  bzero(&de, sizeof(de));
  de.inum = xshort(rootino);
  strcpy(de.name, ".");
  iappend(rootino, &de, sizeof(de));

  bzero(&de, sizeof(de));
  de.inum = xshort(rootino);
  strcpy(de.name, "..");
  iappend(rootino, &de, sizeof(de));

  // Add files to file system
  for(i = 2; i < argc; i++){
    // get rid of "user/"
    char *shortname;
    if(strncmp(argv[i], "user/", 5) == 0)
      shortname = argv[i] + 5;
    else
      shortname = argv[i];

    assert(index(shortname, '/') == 0);

    if((fd = open(argv[i], 0)) < 0)
      die(argv[i]);

    // Skip leading _ in name when writing to file system.
    // The binaries are named _rm, _cat, etc. to keep the
    // build operating system from trying to execute them
    // in place of system binaries like rm and cat.
    if(shortname[0] == '_')
      shortname += 1;

    assert(strlen(shortname) <= DIRSIZ);

    inum = ialloc(T_FILE);

    bzero(&de, sizeof(de));
    de.inum = xshort(inum);
    strncpy(de.name, shortname, DIRSIZ);
    iappend(rootino, &de, sizeof(de));

    while((cc = read(fd, buf, sizeof(buf))) > 0)
      iappend(inum, buf, cc);

    close(fd);
  }

  // fix size of root inode dir
  rinode(rootino, &din);
  off = xint(din.size);
  off = ((off/BSIZE) + 1) * BSIZE;
  din.size = xint(off);
  winode(rootino, &din);

#ifdef SNU
  // Write per-group bitmaps
  bmwrite();

  // Write GDT with free counts
  for(i = 0; i < NBG; i++){
    gdt.bg[i].freeinodes = xint(INODE_PER_BG * IPB - used_inodes_bg[i]);
    gdt.bg[i].freeblocks = xint(DATA_PER_BG - used_data_bg[i]);
    gdt.bg[i].ndirs = xint(dirs_per_bg[i]);
    gdt.bg[i].last_alloc = xint(0);
  }
  memset(buf, 0, sizeof(buf));
  memmove(buf, &gdt, sizeof(gdt));
  wsect(2 + nlog, buf);  // GDT at block 39 (2 + 37 = 39)
#else
  balloc(freeblock);
#endif

  exit(0);
}

void
wsect(uint sec, void *buf)
{
  if(lseek(fsfd, sec * BSIZE, 0) != sec * BSIZE)
    die("lseek");
  if(write(fsfd, buf, BSIZE) != BSIZE)
    die("write");
}

void
winode(uint inum, struct dinode *ip)
{
  char buf[BSIZE];
  uint bn;
  struct dinode *dip;

#ifdef SNU
  bn = IBLOCK(inum);
#else
  bn = IBLOCK(inum, sb);
#endif
  rsect(bn, buf);
  dip = ((struct dinode*)buf) + (inum % IPB);
  *dip = *ip;
  wsect(bn, buf);
}

void
rinode(uint inum, struct dinode *ip)
{
  char buf[BSIZE];
  uint bn;
  struct dinode *dip;

#ifdef SNU
  bn = IBLOCK(inum);
#else
  bn = IBLOCK(inum, sb);
#endif
  rsect(bn, buf);
  dip = ((struct dinode*)buf) + (inum % IPB);
  *ip = *dip;
}

void
rsect(uint sec, void *buf)
{
  if(lseek(fsfd, sec * BSIZE, 0) != sec * BSIZE)
    die("lseek");
  if(read(fsfd, buf, BSIZE) != BSIZE)
    die("read");
}

uint
ialloc(ushort type)
{
  uint inum = freeinode++;
  struct dinode din;

#ifdef SNU
  // Track which block group this inode belongs to
  int bg = (inum / IPB) / INODE_PER_BG;
  used_inodes_bg[bg]++;
  if(type == T_DIR)
    dirs_per_bg[bg]++;
#endif

  bzero(&din, sizeof(din));
  din.type = xshort(type);
  din.nlink = xshort(1);
  din.size = xint(0);
  winode(inum, &din);
  return inum;
}

#ifndef SNU
void
balloc(int used)
{
  uchar buf[BSIZE];
  int i;

  printf("balloc: first %d blocks have been allocated\n", used);
  assert(used < BPB);
  bzero(buf, BSIZE);
  for(i = 0; i < used; i++){
    buf[i/8] = buf[i/8] | (0x1 << (i%8));
  }
  printf("balloc: write bitmap block at sector %d\n", sb.bmapstart);
  wsect(sb.bmapstart, buf);
}
#endif

#define min(a, b) ((a) < (b) ? (a) : (b))

void
iappend(uint inum, void *xp, int n)
{
  char *p = (char*)xp;
  uint fbn, off, n1;
  struct dinode din;
  char buf[BSIZE];
  uint indirect[NINDIRECT];
#ifdef SNU
  uint dindirect[NINDIRECT];  // Double-indirect block
#endif
  uint x;

  rinode(inum, &din);
  off = xint(din.size);
  // printf("append inum %d at off %d sz %d\n", inum, off, n);
  while(n > 0){
    fbn = off / BSIZE;
    assert(fbn < MAXFILE);
    if(fbn < NDIRECT){
      // Direct block
      if(xint(din.addrs[fbn]) == 0){
#ifdef SNU
        din.addrs[fbn] = xint(dalloc());
#else
        din.addrs[fbn] = xint(freeblock++);
#endif
      }
      x = xint(din.addrs[fbn]);
    } else if(fbn < NDIRECT + NINDIRECT){
      // Single indirect block
      if(xint(din.addrs[NDIRECT]) == 0){
#ifdef SNU
        din.addrs[NDIRECT] = xint(dalloc());
#else
        din.addrs[NDIRECT] = xint(freeblock++);
#endif
      }
      rsect(xint(din.addrs[NDIRECT]), (char*)indirect);
      if(indirect[fbn - NDIRECT] == 0){
#ifdef SNU
        indirect[fbn - NDIRECT] = xint(dalloc());
#else
        indirect[fbn - NDIRECT] = xint(freeblock++);
#endif
        wsect(xint(din.addrs[NDIRECT]), (char*)indirect);
      }
      x = xint(indirect[fbn-NDIRECT]);
    }
#ifdef SNU
    else {
      // Double indirect block (xFFS only)
      if(xint(din.addrs[NDIRECT + 1]) == 0){
        din.addrs[NDIRECT + 1] = xint(dalloc());
      }
      rsect(xint(din.addrs[NDIRECT + 1]), (char*)dindirect);

      uint dbn = fbn - NDIRECT - NINDIRECT;
      uint first_idx = dbn / NINDIRECT;
      uint second_idx = dbn % NINDIRECT;

      // Allocate second-level indirect block if needed
      if(dindirect[first_idx] == 0){
        dindirect[first_idx] = xint(dalloc());
        wsect(xint(din.addrs[NDIRECT + 1]), (char*)dindirect);
      }

      // Read second-level indirect block
      rsect(xint(dindirect[first_idx]), (char*)indirect);

      // Allocate data block if needed
      if(indirect[second_idx] == 0){
        indirect[second_idx] = xint(dalloc());
        wsect(xint(dindirect[first_idx]), (char*)indirect);
      }
      x = xint(indirect[second_idx]);
    }
#endif
    n1 = min(n, (fbn + 1) * BSIZE - off);
    rsect(x, buf);
    bcopy(p, buf + off - (fbn * BSIZE), n1);
    wsect(x, buf);
    n -= n1;
    off += n1;
    p += n1;
  }
  din.size = xint(off);
  winode(inum, &din);
}

void
die(const char *s)
{
  perror(s);
  exit(1);
}

#ifdef SNU
// Allocate a data block from block groups without marking the bitmap
uint
dalloc(void)
{
  for (int bg = 0; bg < NBG; bg++) {
    if (used_data_bg[bg] < DATA_PER_BG) {
      return BG_DATA(bg) + used_data_bg[bg]++;
    }
  }
  die("dalloc");
  return 0;  // Not reached
}

// Write per-group bitmaps after all files created
void
bmwrite(void)
{
  for (int bg = 0; bg < NBG; bg++) {
    uchar buf[BSIZE];
    bzero(buf, BSIZE);
    // Mark only data blocks as allocated
    int used = used_data_bg[bg];
    for (int i = 0; i < used; i++) {
      buf[i / 8] |= (1 << (i % 8));
    }
    wsect(BG_BITMAP(bg), buf);
  }
}
#endif
