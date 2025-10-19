# Design Document: Ping/Pong IPI Implementation

## 1. New Data Structures

### 1.1 Enhanced `m_ipi_hart_t` Structure

```c
struct m_ipi_hart_t {
    volatile uint64 cnt;      // Total ping() invocations (incremented on each interrupt)
    volatile uint64 pending;  // Number of pending IPIs waiting to be delivered
    volatile uint64 lock;     // Spinlock for this hart's IPI data
    char _pad[40];            // Pad to 64 bytes (cache line size)
} __attribute__((aligned(64)));
```

**Modifications from skeleton:**
- Added `pending` field to handle level-triggered MSIP behavior
- Added `lock` field for atomic operations and race condition prevention
- Maintained 64-byte alignment to prevent false sharing between CPU cores

### 1.2 Complete `m_ipi_page_t` Layout

```c
struct m_ipi_page_t {
    struct m_ipi_hart_t hart[NCPU];  // 8 * 64 = 512 bytes
    char _pad[3584];                  // 4096 - 512 = 3584 bytes
} __attribute__((aligned(4096)));
```

**Memory Layout Details:**
- Total size: exactly 4096 bytes (4 KiB)
- Each hart entry: 64 bytes (cache line aligned)
- Supports up to 8 harts (NCPU = 8)
- M-mode accessible only via PMP (Physical Memory Protection)

### 1.3 Rationale for Data Structure Design

**`pending` field necessity:**
- MSIP is level-triggered, not edge-triggered
- Writing 1 to MSIP while it's already 1 doesn't create additional interrupts
- `pending` tracks queued IPI requests to prevent lost interrupts
- Ensures all ping requests are eventually delivered

**`lock` field necessity:**
- Prevents race conditions between concurrent ping operations
- Ensures atomic updates to `cnt` and `pending` fields
- Uses RISC-V atomic operations (`amoswap.d.aq`) for lock implementation

## 2. Algorithm Design

### 2.1 Corner Cases Addressed

#### 2.1.1 Level-Triggered MSIP Behavior
**Problem:** MSIP is level-triggered, so writing 1 while already 1 doesn't queue additional interrupts.

**Solution:**
- Maintain `pending` counter for each hart
- In `handle_ping()`: increment `pending`, then set MSIP
- In `handle_msi()`: decrement `pending`, check if re-triggering needed
- If `pending > 0` after handling interrupt, re-assert MSIP

#### 2.1.2 Race Conditions in Concurrent Ping Operations
**Problem:** Multiple harts calling `ping()` to same target simultaneously could corrupt counters.

**Solution:**
- Per-hart spinlocks using atomic `amoswap.d.aq` operations
- Critical sections protect all counter modifications
- Acquire-release semantics ensure proper memory ordering

#### 2.1.3 M-mode Stack Management
**Problem:** When entering M-mode, the stack pointer (sp) points to a virtual address in S-mode, which is invalid in M-mode.

**Solution:**
- Allocate dedicated M-mode stacks in `ipi.c`: `char m_stack[4096 * NCPU]`
- In `machinevec.S`: save S-mode sp in `mscratch`, then switch to M-mode stack
- M-mode stack calculation: `&m_stack[hartid * 4096 + 4096]` (top of stack)
- Restore original sp before returning to S-mode

#### 2.1.4 Delegation Bit Conflicts
**Problem:** `start.c` sets delegation bits to `0xffff`, but we need specific bits cleared.

**Solution:**
- Clear bit 9 in `medeleg` (ecall from S-mode) - handled in M-mode
- Clear bit 3 in `mideleg` (machine software interrupt) - handled in M-mode
- Preserve other delegation settings


### 2.2 Core Algorithms

#### 2.2.1 Ping Algorithm (M-mode handler)
```
1. Acquire lock for target hart (atomic amoswap.d.aq)
2. Increment pending counter
3. Set MSIP bit for target hart
4. Release lock
5. mret
```

#### 2.2.2 MSI Handling Algorithm
```
1. Acquire lock for current hart
2. Decrement pending counter
3. Increment cnt counter
5. If pending > 0: reassert MSIP. Else, deassert MSIP.
6. Release lock
7. mret
```

#### 2.2.3 Pong Algorithm (M-mode handler)
```
1. Read cnt counter for specified hart
2. mret
```

### 2.3 Optimizations

#### 2.3.1 Cache Line Alignment
- Each hart structure aligned to 64 bytes (typical cache line size)
- Prevents false sharing between CPU cores
- Improves performance in multi-hart scenarios

#### 2.3.2 Lock-Free Read Operations
- `pong()` operations are read-only
- No locking required for counter reads
- Minimizes contention for read-heavy workloads

## 3. Testing and Validation

### 3.1 Test Cases Created

#### 3.1.1 Basic Functionality Tests (`pingtest.c`)
- **Basic ping test**: Single ping to another hart
- **Multiple pings test**: Multiple pings to same hart
- **Self-ping test**: Hart pinging itself
- **Invalid hart test**: Error handling for invalid hart IDs
- **Different harts test**: Ping to multiple different harts
- **Rapid ping test**: Stress test with rapid ping sequences

#### 3.1.2 Concurrent Tests (`pingconcurrent.c`)
- **Concurrent pings test**: Multiple processes pinging same target simultaneously

### 3.2 Corner Case Verification

#### 3.2.1 Level-Triggered MSIP
- Verified through high-frequency ping tests
- Confirmed `pending` counter prevents lost interrupts

#### 3.2.2 Delegation Bit Handling
- Verified M-mode handling of ecall and MSI
- Confirmed delegation bits are properly cleared
- Tested that interrupts reach M-mode handler

#### 3.2.3 Self-Ping Behavior
- Verified self-ping works identically to cross-hart ping
- Confirmed same interrupt handling path
- Validated counter increments correctly

### 3.3 Most Time-Consuming Aspects

#### 3.3.1 Race Condition Analysis
**Reason:** 
- Complex interaction between level-triggered interrupts and concurrent access
- Required careful analysis of atomic operations and memory ordering
- Shared memory area (e.g, `pending` counter) could be accessed by multiple harts
