# PA5: xFFS Design Document

## 1. New Data Structures

### 1.1 GDT Entry Extension (`kernel/fs.h`)

I added the `ndirs` field to track directory count per block group:

```c
struct gdt_entry {
  uint freeinodes;  // Number of free inodes in block group i
  uint freeblocks;  // Number of free data blocks in block group i
  uint ndirs;       // Number of allocated directories in block group i  [NEW]
};
```

**Why `ndirs`?** To implement directory spreading, the allocator needs to know how many directories exist in each block group. This allows preferring block groups with fewer directories, preventing hotspots.

### 1.2 GDT Lock (`kernel/fs.c`)

```c
struct spinlock gdtlock;
```

A spinlock protects concurrent access to the in-memory GDT for multi-core correctness.

---

## 2. Algorithm Design

### 2.1 mkfs Changes (`mkfs/mkfs.c`)

To produce an xFFS image, I modified mkfs as follows:

1. **Block group tracking arrays:** Added three arrays to track per-group usage during image construction:
   ```c
   uint used_data_bg[NBG];     // Data blocks used per group
   uint used_inodes_bg[NBG];   // Inodes used per group
   uint dirs_per_bg[NBG];      // Directories per group (for ndirs)
   ```

2. **Modified `ialloc()`:** Computes which block group the inode belongs to and increments the appropriate counter:
   ```c
   int bg = inum / (INODE_PER_BG * IPB);
   used_inodes_bg[bg]++;
   if(type == T_DIR)
     dirs_per_bg[bg]++;
   ```

3. **`dalloc()`:** Allocates data blocks in ascending order, tracking usage in `used_data_bg[]`.

4. **`bmwrite()`:** Write the per-group bitmaps according to the data blocks allocated, at once.

5. **GDT initialization:** After all files are written, compute and write the GDT:
   ```c
   for(i = 0; i < NBG; i++){
     gdt.bg[i].freeinodes = INODE_PER_BG * IPB - used_inodes_bg[i];
     gdt.bg[i].freeblocks = DATA_PER_BG - used_data_bg[i];
     gdt.bg[i].ndirs = dirs_per_bg[i];
   }
   ```

### 2.2 Large File Support via Double-Indirect Pointer

#### mkfs Implementation

For files larger than what direct + single-indirect can address, mkfs uses the double-indirect pointer:

```c
// In mkfs's bmap-equivalent
if(bn < NDIRECT) {
  // Direct block
} else if(bn < NDIRECT + NINDIRECT) {
  // Single indirect
} else {
  // Double indirect: allocate double-indirect block if needed,
  // then secondary indirect block, then data block
  uint di_bn = bn - NDIRECT - NINDIRECT;
  uint di_idx = di_bn / NINDIRECT;   // Which secondary indirect (0-3)
  uint ind_idx = di_bn % NINDIRECT;  // Index within secondary indirect
  // Allocate chain: double-indirect -> secondary indirect -> data block
}
```

#### Kernel Implementation (`kernel/fs.c`)

The `bmap()` function handles three addressing levels:

```c
static uint bmap(struct inode *ip, uint bn) {
  int bghint = (ip->inum / IPB) / INODE_PER_BG;

  // Level 1: Direct blocks (bn < 11)
  if(bn < NDIRECT){
    if(ip->addrs[bn] == 0)
      ip->addrs[bn] = balloc(ip->dev, bghint);
    return ip->addrs[bn];
  }
  bn -= NDIRECT;

  // Level 2: Single indirect (bn < 256)
  if(bn < NINDIRECT){
    // Allocate indirect block if needed
    // Then allocate/return data block from indirect
  }
  bn -= NINDIRECT;

  // Level 3: Double indirect (bn < 1024)
  if(bn < NINDIRECT * 4){
    uint di_idx = bn / NINDIRECT;   // Secondary indirect index (0-3)
    uint ind_idx = bn % NINDIRECT;  // Data block index within secondary

    // 1. Allocate double-indirect block (addrs[NDIRECT+1]) if needed
    // 2. Allocate secondary indirect block if needed
    // 3. Allocate data block if needed
    return data_block_addr;
  }
}
```

The `itrunc()` function mirrors this structure to free blocks in reverse order.

### 2.3 Block-Group-Aware Allocation Policy

#### 2.3.1 File Creation

When a file is created, `create()` passes the parent directory's block group as hint:

```c
// sysfile.c: create()
int bghint = (dp->inum / IPB) / INODE_PER_BG;
ip = ialloc(dp->dev, type, bghint);
```

`ialloc()` searches block groups starting from this hint, ensuring files are allocated near their parent directory.

#### 2.3.2 Directory Creation (Directory Spreading)

For directories, I override the hint with a smarter selection that considers both capacity and directory distribution:

```c
if(type == T_DIR) {
  for(int bg = 0; bg < NBG; bg++) {
    if(gdt.bg[bg].freeinodes == 0) continue;
    int score = gdt.bg[bg].freeinodes - (weight * gdt.bg[bg].ndirs);
    if(score > best_score) {
      best_score = score;
      best_bg = bg;
    }
  }
}
```

**Design decisions:**
- **Scoring formula:** `freeinodes - (weight * ndirs)` balances capacity and directory distribution

#### 2.3.3 Data Block Allocation

`bmap()` calls `balloc()` with the file's inode block group as hint, keeping data blocks close to metadata.

#### 2.3.4 GDT Counter Maintenance

| Event | Counter Updates |
|-------|-----------------|
| `ialloc()` | `freeinodes--`; if directory: `ndirs++` |
| `iput()` (nlink=0) | `freeinodes++`; if directory: `ndirs--` |
| `balloc()` | `freeblocks--` |
| `bfree()` | `freeblocks++` |

---

## 3. Corner Cases and Strategies

### 3.1 Identifying When an Inode is Truly Freed

**Problem:** I initially placed `freeinodes++` in `itrunc()`, but `itrunc()` is called in two contexts:
1. **O_TRUNC** — truncates file, inode stays allocated
2. **iput() when nlink=0** — actually frees the inode

This caused `freeinodes` to incorrectly exceed 128 after running tests.

**Solution:** Move counter updates to `iput()`, the only place where an inode is truly freed:

```c
void iput(struct inode *ip) {
  if(ip->ref == 1 && ip->valid && ip->nlink == 0){
    // Update GDT BEFORE clearing ip->type
    gdt.bg[bg].freeinodes++;
    if(ip->type == T_DIR)
      gdt.bg[bg].ndirs--;

    itrunc(ip);
    ip->type = 0;  // Clear after checking type
  }
}
```

### 3.2 Counter Update Order

The `ndirs--` check must happen BEFORE `ip->type = 0`, otherwise the type check always fails.

### 3.3 Off-by-One in Inode Search

**Bug:** `start_inum = bg * INODE_PER_BG * IPB + 1` skips inode 0 in every block group.

**Fix:** `start_inum = bg * INODE_PER_BG * IPB + (bg == 0)` — only skip inode 0 in block group 0.

---

## 4. Testing and Validation

1. **usertests on 3 harts:** Verified multi-core correctness and that GDT counters remain valid after concurrent operations.

2. **GDT counter bounds:** Confirmed `freeinodes` stays within [0, 128] and `ndirs` accurately tracks directory count.

3. **Large file test:** Verified `kjv.txt` (406KB) is correctly written and readable using double-indirect addressing.

4. **Seek distance:** Measured with `bdrop` + `fstest` to verify locality improvements.
