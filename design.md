# Design Document – PA3: The Road to Balance

---

## 1. New Data Structures

- **`struct runq runqs[NCPU]` (`kernel/proc.c`)**  
  Per-hart circular queues (`slots`, `head`, `tail`, `count`, `lock`)

## 2. Algorithm Design

### 2.1 Placement Policy

- **Initial enqueue (`runqspush`)**:
  - Fast path prefers `lasthart` if permitted and not overloaded.
  - First pass scans allowed harts, immediately enqueuing on queues lighter than `QPROC/4`.
  - Tracks a `bestcnt` hart as fallback when no light queue accepts the task.
  - If the load in `lasthart` is less than `bestcnt + 2` choose `lasthart` instead.
  - Final loop tries every eligible queue under before retry.

- **Affinity changes (`sys_pin`)**: Narrowing the mask forces the caller to yield so the scheduler re-enqueues via `runqspush` within the new allowed set. Broadening simply enlarges the candidate list on future pushes.

- **Fork/exec inheritance**: Children inherit parent masks; `runqspush` selects the actual queue. `exec` leaves the mask untouched.

### 2.2 Load-Balancing Policy

- **Idle stealing (`scheduler`)**: Idle harts probe neighbors in modular order. For each victim with load ≥2, lock both queues (ascending order), migrate the process, and then unlock the queues (descending order). The victim load threshold (=2) could be adjusted to reduce oscillation and migration penalties.

- **Requeue-on-yield**: We attempt to push yielded process back onto the local queue. On failure, spill over via `runqspush`.

### 2.4 Corner Cases

- Queue saturation: `runqspush` hits every eligible queue under lock before returning `-1`. Critical callers panic if no queue can accept the task. Retries are attempted to mitigate this.
- Mask excludes current hart: `pin()` forces the process to yield immediately, guaranteeing it reappears on an allowed queue. In the scheduler loop, the popped process that doesn't pass the affinity check is spilled to another hart by `runqspush`.
- Deadlock avoidance: Strict lock-ordering on multi-queue operations. Also, the locking order between `proc->lock` and `runq->lock` is fixed.
- Single-hart case verified.

### 2.5 Optimizations

- Process placement prefers lighter queues with early exit (fast-paths such as when `lasthart` load < 4) to make common cases faster.
- Circular queues contain the pointer to `proc` so there's no copying the struct on queue opeartions.
- Circular queues operations are `O(1)` instead of `O(QPROC)`.
- Lock contention should be minimized.
  - Migrating processes without touching the `proc` fields between harts does not require acquiring `proc->lock`.
  - Minimal critical sections.

## 3. Testing and Validation

### 3.1 Functional Tests

- `usertests` with multiple harts – baseline.
- `task` workload – verifies affinity inheritance, migration after pin, and load balancing with various workloads.
- Stress tests forced queue saturation, affinity mask toggling, rapid forks, and so on.

### 3.2 Performance Experiment

| Scheduler | Workload | Completion Time (cycles) |
| -------- | -------- | -------------------- |
| Per-core queues, no stealing | Mixed (Uniform) | 48,607,340 |
| Per-core queues, no stealing | Short jobs | 7,305,230 |
| Per-core queues, no stealing | Long jobs | 67,414,030 |
| Per-core queues, no stealing | Total (sum) | **123,326,600** |
| Per-core queues + stealing   | Mixed (Uniform) | 37,069,280 |
| Per-core queues + stealing   | Short jobs | 7,276,150 |
| Per-core queues + stealing   | Long jobs | 62,773,490 |
| Per-core queues + stealing   | Total (sum) | **107,118,920** |

Ran each experiment 5 times, discarded two extremes, and averaged the remaining three.
Overall, scheduler with idle-stealing has better performance in the experimented workloads.

### 3.3 Corner Case Verification

- Queue saturation: Confirmed panic paths never trigger under expected workloads with repeated runs.
- Mask shrink on pin: Confirmed immediate yield and relocation to an allowed hart when picked up by the scheduler.
- Steal of disallowed process: Confirmed requeue via `runqspush` in the scheduler without running the process.
- Single-hart: Confirmed with `CPUS := 1`.

### 3.4 Effort Reflection

- Keeping the process migration deadlock-proof was the most time consuming part. There are several callers that can enqueue or dequeue the shared queues.
- Adding more implementations such as early-exit process pushing or idle-stealing made the functionality test results different. Even when the test passed with individual implementation applied, combined version had suffered from failing.
