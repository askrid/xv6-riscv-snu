// On-disk file system format.
// Both the kernel and user programs use this header file.


#define ROOTINO  1   // root i-number
#define BSIZE 1024  // block size

// Disk layout:
// [ boot block | super block | log | inode blocks |
//                                          free bit map | data blocks]
//
// mkfs computes the super block and builds an initial file system. The
// super block describes the disk layout:
struct superblock {
  uint magic;        // Must be FSMAGIC
  uint size;         // Size of file system image (blocks)
  uint nblocks;      // Number of data blocks
  uint ninodes;      // Number of inodes.
  uint nlog;         // Number of log blocks
  uint logstart;     // Block number of first log block
#ifdef SNU
  uint nbg;                 // Number of block groups
  uint nblks_per_bg;        // Block group size in blocks 
  uint nblks_inode_per_bg;  // Number of inode blocks per block group
  uint nblks_bitmap_per_bg; // Number of bitmap blocks per block group

  // <you may add your own fields here for xFFS>
 
#endif
  // SNU: you may remove these..
  uint inodestart;   // Block number of first inode block
  uint bmapstart;    // Block number of first free map block
};

#ifdef SNU
struct gdt_entry {
  uint freeinodes;  // Number of free inodes in block group i
  uint freeblocks;  // Number of free data blocks in block group i
  uint ndirs;       // Number of allocated directories in block group i
  uint last_alloc;  // Last allocated block index within this BG
};

#ifndef NBG
#define NBG     10
#endif

struct gdt_t {
  struct gdt_entry bg[NBG];
};

// xFFS layout constants
#define HEADER_BLOCKS   (2 + LOGBLOCKS + 1 + GDTBLOCKS)  // 40: boot + super + log(37) + GDT
#define DATA_PER_BG     (BLOCKS_PER_BG - BITMAP_PER_BG - INODE_PER_BG)  // 2039

// Block group helper macros
#define BG_START(bg)    (HEADER_BLOCKS + (bg) * BLOCKS_PER_BG)
#define BG_BITMAP(bg)   (BG_START(bg))
#define BG_INODES(bg)   (BG_START(bg) + BITMAP_PER_BG)
#define BG_DATA(bg)     (BG_START(bg) + BITMAP_PER_BG + INODE_PER_BG)
#endif

#ifdef SNU
#define FSMAGIC 0x000F0F05
#define NDIRECT 11
#define NINDIRECT (BSIZE / sizeof(uint))
#define DINDIRECT (NINDIRECT * NINDIRECT)
#define MAXFILE (NDIRECT + NINDIRECT + NINDIRECT*4)
#else
#define FSMAGIC 0x10203040
#define NDIRECT 12
#define NINDIRECT (BSIZE / sizeof(uint))
#define MAXFILE (NDIRECT + NINDIRECT)
#endif


// On-disk inode structure
struct dinode {
  short type;           // File type
  short major;          // Major device number (T_DEVICE only)
  short minor;          // Minor device number (T_DEVICE only)
  short nlink;          // Number of links to inode in file system
  uint size;            // Size of file (bytes)
#ifdef SNU
  uint addrs[NDIRECT+2];   // Data block addresses 
                           // (11 direct, 1 indirect, 1 double-indirect)
#else
  uint addrs[NDIRECT+1];   // Data block addresses 
                           // (12 direct, 1 indirect)
#endif
};

// Inodes per block.
#define IPB           (BSIZE / sizeof(struct dinode))

// Block containing inode i
#ifdef SNU
#define IBLOCK(inum)  (BG_INODES(((inum) / IPB) / INODE_PER_BG) + (((inum) % (INODE_PER_BG * IPB)) / IPB))
#else
#define IBLOCK(i, sb)     ((i) / IPB + sb.inodestart)
#endif

// Bitmap bits per block
#define BPB           (BSIZE*8)

// Block of free map containing bit for block b
#define BBLOCK(b, sb) ((b)/BPB + sb.bmapstart)

// Directory is a file containing a sequence of dirent structures.
#define DIRSIZ 14

struct dirent {
  ushort inum;
  char name[DIRSIZ];
};

