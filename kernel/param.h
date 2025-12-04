#define NPROC        64  // maximum number of processes
#define NCPU          8  // maximum number of CPUs
#define NOFILE       16  // open files per process
#define NFILE       100  // open files per system
#define NINODE       50  // maximum number of active i-nodes
#define NDEV         10  // maximum major device number
#define ROOTDEV       1  // device number of file system root disk
#define MAXARG       32  // max exec arguments
#ifdef SNU
#define MAXOPBLOCKS  12  // max # of blocks any FS op writes
#define LOGBLOCKS    (MAXOPBLOCKS*3)  // max data blocks in on-disk log
#define GDTBLOCKS     1  // max GDT blocks
#define NBG          10  // number of block groups
#define BITMAP_PER_BG 1
#define INODE_PER_BG  8
#define BLOCKS_PER_BG 2048 // size of block group in blocks
#define FSSIZE         (BLOCKS_PER_BG * NBG + LOGBLOCKS + GDTBLOCKS + 3)
                       // +1 for boot
                       // +1 for superblock
                       // +1 for logblock header
#else
#define MAXOPBLOCKS  10  // max # of blocks any FS op writes
#define LOGBLOCKS    (MAXOPBLOCKS*3)  // max data blocks in on-disk log
#define FSSIZE       2000  // size of file system in blocks
#endif
#define NBUF         (MAXOPBLOCKS*3)  // size of disk block cache
#define MAXPATH      128   // maximum file path name
#define USERSTACK    1     // user stack pages

