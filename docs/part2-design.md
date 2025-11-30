# Part 2: Per-Process Paging with FIFO Replacement

## 1. New Data Structures

### 1.1 PTE Encoding for Swapped Pages (`riscv.h`)

We repurpose RSW bit 9 as `PTE_S` to mark swapped-out pages:

```c
#define PTE_S (1L << 9)
```

**Swapped PTE layout:**

-   `PTE_V = 0` (invalid to MMU, triggers page fault)
-   `PTE_S = 1` (software flag: page is in swap)
-   Bits 10-53: Swap slot number
-   Bits 1-4: Original R/W/X/U flags (preserved for restoration)

```c
// Encode: clear V, set S, store slot, preserve flags
*pte = ((uint64)slot << 10) | (flags & 0x1E) | PTE_S;

// Decode: extract slot, restore V, clear S
int slot = *pte >> 10;
*pte = PA2PTE(pa) | (flags & 0x1E) | PTE_V;
```

### 1.2 Per-Process FIFO Queue (`swap.h`, `proc.h`)

```c
// swap.h - Queue node
struct rssq_entry {
    uint64 va;
    struct rssq_entry *next;
};

// proc.h - Per-process queue pointers
struct rssq_entry *rssq_head;  // Oldest (victim)
struct rssq_entry *rssq_tail;  // Newest (O(1) append)
```

### 1.3 Static Entry Pool (`swap.c`)

Using `kalloc()` for 16-byte entries wastes 4KB each. Instead, we pre-allocate a static pool:

```c
#define NRSSQENTRY (NPROC * 400)  // 64 × 400 = 25,600 entries
static struct rssq_entry rssq_pool[NRSSQENTRY];  // ~400KB in .bss
static struct rssq_entry *rssq_freelist;
```

Initialized at boot via `rssq_pool_init()`. Allocation/free is O(1) freelist push/pop.

### 1.4 Swap Slot Bitmap (`swap.c`)

```c
static char *swap_bitmap;  // One bit per slot
```

-   Slot 0 reserved (superblock), usable: 1 to `sb_swap.size - 1`
-   `freeswap` counter maintained per spec

---

## 2. Algorithm Design

### 2.1 Quota Enforcement

**When:** Once in `prepare_return()`, before every return to user space.

**Why not incrementally?** Per spec line 206, syscalls may temporarily exceed quota; enforcement happens only after all user page accesses complete.

```c
// trap.c: prepare_return()
if (enforce_rss_quota(p) < 0)
    kexit(-1);  // Out of swap space
```

### 2.2 Swap-Out Flow (`swapout()`)

1. Get victim VA from `rssq_victim(p)` (FIFO head)
2. Allocate swap slot via `swapalloc()`
3. Write page to swap via `swapwrite(pa, slot)`
4. Free physical page via `kfree()`
5. Update PTE: encode slot, set `PTE_S`, clear `PTE_V`
6. Flush TLB via `sfence_vma()`
7. Remove from FIFO queue
8. Update stats: `rss--`, `nrss++`, `swapouts++`

### 2.3 Swap-In Flow (`swapin()`)

1. Extract slot from PTE
2. Allocate physical page via `kalloc()`
3. Read from swap via `swapread(pa, slot)`
4. Free swap slot via `swapfree(slot)` (immediate reclamation)
5. Update PTE: store PA, set `PTE_V`, clear `PTE_S`
6. Flush TLB
7. Add to FIFO queue tail
8. Update stats: `rss++`, `nrss--`, `swapins++`

### 2.4 FIFO Policy Implementation

-   **Add:** New resident pages appended to tail (`rssq_add`)
-   **Remove:** Specific VA removed on dealloc/swapout (`rssq_remove`)
-   **Victim:** Head of queue is oldest, selected for eviction (`rssq_victim`)
-   **Rebuild:** After fork/exec, scan pagetable and rebuild queue (`build_rssq`)

### 2.5 Page Fault Discrimination

```c
// usertrap() for scause 12/13/15
pte_t *pte = walk(p->pagetable, va, 0);

if (pte && (*pte & PTE_S)) {
    // Case 1: Swapped page → swapin
    swapin(va);
    p->rss.faults++;
} else if (scause != 12 && vmfault(...)) {
    // Case 2: Lazy allocation (load/store only)
    p->rss.faults++;
} else {
    // Case 3: Invalid access
    setkilled(p);
}
```

**Key insight:** scause 12 (instruction fault) cannot be lazy allocation—code pages are always eagerly loaded.

---

## 3. Corner Cases

### 3.1 copyout in exec (`copyouteager`)

**Problem:** `kexec()` copies arguments to a NEW pagetable before switching `p->pagetable`. If `copyout()` triggers swapin, it operates on the OLD pagetable.

**Solution:** Introduced `copyouteager()` that expects pages already resident, used only in exec.

### 3.2 uvmcopy and Swapped Parent Pages

**Problem:** During `fork()`, parent may have swapped pages that need copying.

**Solution:** `uvmcopy()` detects `PTE_S` and calls `swapin()` before copying. Parent's stats updated accordingly.

### 3.3 uvmunmap and Swapped Pages

**Problem:** When freeing address space (exit, exec, sbrk shrink), swapped pages must release their slots.

**Solution:** `uvmunmap()` checks for `PTE_S`:

```c
if ((*pte & PTE_V) == 0 && (*pte & PTE_S)) {
    swapfree(*pte >> 10);  // Free swap slot
    *pte = 0;
}
```

### 3.4 rss_stat Self-Swap

**Problem:** `copyout()` to user buffer may trigger swapout, changing stats mid-syscall.

**Solution:** Snapshot stats before copyout:

```c
struct rss_stats snapshot = p->rss;
copyout(..., &snapshot, ...);
```

### 3.5 Stack Guard Page

The guard page (`PTE_V=1, PTE_U=0`) is eligible for eviction. It remains in the FIFO queue and can be swapped normally.

---

## 4. RSS Counter Update Points

| Event       | Location     | Updates                      |
| ----------- | ------------ | ---------------------------- |
| Heap grow   | `growproc()` | rss++, rssq_add              |
| Heap shrink | `growproc()` | rss-- or nrss--, rssq_remove |
| Lazy fault  | `vmfault()`  | rss++, rssq_add              |
| Swapout     | `swapout()`  | rss--, nrss++, swapouts++    |
| Swapin      | `swapin()`   | rss++, nrss--, swapins++     |
| Page fault  | `usertrap()` | faults++                     |

**Design decision:** Low-level VM functions (`uvmalloc`, `uvmunmap`) do NOT update counters. Higher-level callers (`growproc`, `vmfault`, `swapout/in`) handle stats.

---

## 5. Syscall-Specific Handling

### fork()

-   Parent: swapins may occur in `uvmcopy()`
-   Child: fresh stats (quota=DEFAULT, rss=ncopied, nrss=0, faults/swapins/swapouts=0)
-   Child FIFO: built via `build_rssq()` after copy

### exec()

-   **Preserves:** quota, faults, swapins, swapouts
-   **Resets:** rss, nrss
-   Uses `copyouteager()` for argument copying
-   Old FIFO cleared before pagetable switch; new FIFO built after

---

## 6. Error Handling

| Condition           | Detection                      | Action                                           |
| ------------------- | ------------------------------ | ------------------------------------------------ |
| Out of swap slots   | `swapalloc()` returns -1       | `enforce_rss_quota()` returns -1, process killed |
| Out of memory       | `kalloc()` returns 0 in swapin | Return 0, caller kills process                   |
| No victim available | `rssq_victim()` returns -1     | Should never happen if RSS tracking is correct   |

---

## 7. Files Modified Summary

| File      | Key Changes                                               |
| --------- | --------------------------------------------------------- |
| `riscv.h` | `PTE_S` macro                                             |
| `swap.h`  | `struct rssq_entry`                                       |
| `proc.h`  | `rssq_head/tail` in proc                                  |
| `swap.c`  | Pool, bitmap, FIFO ops, swapout/in, enforce_quota         |
| `vm.c`    | `uvmunmap` (PTE_S), `copyouteager`, `vmfault` (rssq_add)  |
| `trap.c`  | Page fault handling, `enforce_rss_quota` call             |
| `proc.c`  | `freeproc` (rssq_clear), `growproc`, `kfork` (build_rssq) |
| `exec.c`  | `copyouteager`, stats preservation, `build_rssq`          |
| `defs.h`  | Function declarations                                     |
