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

### 1.2 Per-Process RSS Queue (`swap.h`, `proc.h`)

```c
// swap.h - Queue node
struct rssq {
    uint64 va;
    struct rssq *next;
};

// proc.h - Per-process queue pointers
struct rssq *rssq_hd;  // Oldest (victim)
struct rssq *rssq_tl;  // Newest (O(1) append)
```

### 1.3 Static RSS Queue Pool (`swap.c`)

Using `kalloc()` for 16-byte entries wastes 4KB each. Instead, we pre-allocate a static pool:

```c
#define NRSSQENTRY (NPROC * 400)  // 64 × 400 = 25,600 entries
static struct rssq rssq_pool[NRSSQENTRY];  // ~400KB in .bss
static struct rssq *rssq_freelist;
static struct spinlock rssq_freelist_lk;  // Protects rssq_freelist
```

Initialized at boot via `rssq_init()`. Allocation/free is O(1) freelist push/pop.

### 1.4 Swap Slots Bitmap (`swap.c`)

```c
static char *swapslots;  // One bit per slot
static struct spinlock swapslots_lk;  // Protects swapslots and freeswap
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

-   **Add:** New resident pages appended to tail (`rssq_add`) using `rssq_alloc()`
-   **Remove:** Specific VA removed on dealloc/swapout (`rssq_remove`) using `rssq_free()`
-   **Victim:** Head of queue (`rssq_hd`) is oldest, selected for eviction (`rssq_victim`)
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

### 3.3 Spinlock and Sleep Invariant

**The Principle:** When `sleep()` is called:

1. It acquires `p->lock` (noff++)
2. Releases the lock passed as argument (noff--)
3. Calls `sched()` which **requires noff == 1**

If ANY other spinlock is held when entering a code path that might sleep (disk I/O via `swapin`/`swapout`/`bread`/`bwrite`), `sched()` will panic because noff > 1.

**Why noff == 1?** To prevent deadlocks. If a process could sleep while holding multiple locks, circular wait scenarios become possible. By requiring exactly one lock (the process lock) when sleeping, xv6 ensures no deadlocks.

**Rule:** Never hold spinlocks when calling functions that might do disk I/O.

### 3.4 Lock Ordering in fork() (`kfork`)

**Problem:** `uvmcopy()` can call `swapin()` which performs disk I/O and can sleep. If `kfork()` holds `np->lock` (child's lock) during `uvmcopy()`, the sleep path leads to:

```
kfork(): acquire(&np->lock)                    → noff = 1
uvmcopy() → swapin() → swapread() → bread()
  → virtio_disk_rw(): acquire(&vdisk_lock)     → noff = 2
  → sleep(b, &vdisk_lock):
      acquire(&p->lock)                        → noff = 3
      release(&vdisk_lock)                     → noff = 2
      sched()                                  → PANIC "sched locks" (noff != 1)
```

The `sleep()` function releases the lock it's sleeping on (`vdisk_lock`), but `np->lock` is still held. Since `sched()` requires exactly one lock held (`noff == 1`), it panics.

**Solution:** Release `np->lock` before `uvmcopy()`, reacquire after.

**Safety:** The child is in `USED` state (not `RUNNABLE`), so no other code will access it during this window.

### 3.5 Lock Ordering in wait() (`kwait`)

**Problem:** `kwait()` holds `wait_lock` + `pp->lock` when calling `copyout()` to write the child's exit status to the user buffer. If that buffer page is swapped out, `copyout()` → `swapin()` → disk I/O → sleep → panic.

**Solution:** Copy `xstate` to a local variable while holding locks, release both locks, then `copyout()`:

```c
pid = pp->pid;
xstate = pp->xstate;  // Copy locally
freeproc(pp);
release(&pp->lock);
release(&wait_lock);
// Now safe to copyout (no spinlocks held)
if(addr != 0 && copyout(..., &xstate, ...) < 0)
    return -1;
return pid;
```

**Safety:** The zombie child is already freed (`state = UNUSED`), data is in local variables.

### 3.6 Lock Ordering in Pipes (`piperead`/`pipewrite`)

**Problem:** Pipe operations hold `pi->lock` while calling `copyout()`/`copyin()`. If user buffer pages are swapped out, the same panic occurs.

**Solution:** Release `pi->lock` before copy operations, reacquire after:

```c
// piperead: release lock before copyout
ch = pi->data[pi->nread++ % PIPESIZE];
release(&pi->lock);
if(copyout(pr->pagetable, addr + i, &ch, 1) == -1) {
    acquire(&pi->lock);
    break;
}
acquire(&pi->lock);
```

For `pipewrite`, must re-check conditions after reacquiring lock (pipe may have been closed or filled).

### 3.7 uvmunmap and Swapped Pages

**Problem:** When freeing address space (exit, exec, sbrk shrink), swapped pages must release their slots.

**Solution:** `uvmunmap()` checks for `PTE_S`:

```c
if ((*pte & PTE_V) == 0 && (*pte & PTE_S)) {
    swapfree(*pte >> 10);  // Free swap slot
    *pte = 0;
}
```

### 3.8 rss_stat Self-Swap

**Problem:** `copyout()` to user buffer may trigger swapout, changing stats mid-syscall.

**Solution:** Snapshot stats before copyout:

```c
struct rss_stats snapshot = p->rss;
copyout(..., &snapshot, ...);
```

### 3.9 Stack Guard Page

The guard page (`PTE_V=1, PTE_U=0`) is eligible for eviction. It remains in the FIFO queue and can be swapped normally.

---

## 4. RSS Counter Update Points

| Event       | Location     | Updates                        |
| ----------- | ------------ | ------------------------------ |
| Heap grow   | `growproc()` | rss++                          |
| Heap shrink | `growproc()` | rss-- or nrss--                |
| Lazy fault  | `vmfault()`  | rss++                          |
| Swapout     | `swapout()`  | rss--, nrss++, swapouts++      |
| Swapin      | `swapin()`   | rss++, nrss--, swapins++       |
| Page fault  | `usertrap()` | faults++                       |

---

## 5. Syscall-Specific Handling

### fork()

-   Parent: swapins may occur in `uvmcopy()`
-   Child: fresh stats (quota=DEFAULT, rss=ncopied, nrss=0, faults/swapins/swapouts=0)
-   Child FIFO: built via `build_rssq()` after copy
-   **Lock ordering:** Must release `np->lock` before `uvmcopy()` to avoid panic (see §3.4)

### wait()

-   **Lock ordering:** Must release `wait_lock` + `pp->lock` before `copyout()` to user buffer (see §3.5)
-   Copy exit status to local variable before releasing locks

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

| File      | Key Changes                                                    |
| --------- | -------------------------------------------------------------- |
| `riscv.h` | `PTE_S` macro                                                  |
| `swap.h`  | `struct rssq`                                                  |
| `proc.h`  | `rssq_hd/tl` in proc                                           |
| `swap.c`  | Pool, swapslots bitmap, rssq ops, swapout/in, enforce_quota    |
| `vm.c`    | `uvmunmap` (PTE_S), `copyouteager`, `vmfault` (rssq_add)       |
| `trap.c`  | Page fault handling, `enforce_rss_quota` call                  |
| `proc.c`  | `freeproc`, `growproc`, `kfork` (lock fix), `kwait` (lock fix) |
| `pipe.c`  | `piperead`/`pipewrite` (release lock around copyin/copyout)    |
| `exec.c`  | `copyouteager`, stats preservation, `build_rssq`               |
| `defs.h`  | Function declarations                                          |
