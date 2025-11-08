# Design Document – PA3: The Road to Balance

---

## 1. New Data Structures

**Per-hart circular queues**

```c
// kernel/proc.h
struct runq {
  struct spinlock lock;
  struct proc *slots[QPROC]; // has only RUNNABLE processes.
  int head;
  int tail;
  int count;
};

// kernel/proc.c
struct runq runqs[NCPU];
static int runqpush(struct runq*, struct proc*);
static struct proc *runqpop(struct runq*);
static struct proc *runqpeek(struct runq*);
```

- The circular queue is chosen to implement the round-robin scheduler on per-hart process queues.
- `slots` is an array of pointers so pop or push operations do not need copying the `proc` structure.
- The xv6 default global process queue is untouched.
- Holding only `RUNNABLE` processes helps simplifying the implementations.
  - No need to find and pop specific process since exiting process is always `RUNNING` before.
  - No need to track additional per-hart metric that attributes only the `RUNNABLE` processes without `SLEEPING` or `ZOMBIE`. `runq.count` is directly usable in the load balancing policy.
- However, the maximum number of processes (on `fork()`) should be restricted in another way.

## 2. Algorithm Design

### 2.1 Placement Policy

- **`runqspush`**: The common function to target and enqueue a process.
  - Fast path prefers `lasthart` if permitted and not overloaded.
  - First pass scans allowed harts, immediately enqueuing on queues lighter than `QPROC/4`.
  - Tracks a `bestcnt` hart as fallback when no light queue accepts the task.
  - If the load in `lasthart` is less than `bestcnt + 2` choose `lasthart` instead.
  - Final loop tries every eligible queue under before retry.

- **Affinity changes (`sys_pin`)**: Narrowing the mask forces the caller to yield so the scheduler re-enqueues via `runqspush` within the new allowed set. Broadening simply enlarges the candidate list on future pushes.

- **Fork**: Children inherit parent masks; `runqspush` selects the actual queue.

- **Wake**: Also calls `runqspush` to prioritize the last runned hart before sleeping.

### 2.2 Load-Balancing Policy

- **Idle stealing (`scheduler`)**: Idle harts probe neighbors in modular order, starting from `(hartid + 1) % nharts`. For each victim with load ≥2, lock both queues (ascending order), migrate the process, and then unlock the queues (descending order). The victim load threshold (=2) could be adjusted to reduce oscillation and migration penalties. The processes are migrated in batch, which is `runqs[victim].count / 2`. If nothing is stolen and still the queue is empty, wait for the next interrupt.

- **Requeue-on-yield**: A yielded process is always pushed back to the same queue if `RUNNABLE`. Affinity check is performed when the process is popped.

### 2.3 Corner Cases

- Queue saturation: `runqspush` hits every eligible queue under lock before returning `-1`. Critical callers (e.g., `wakeup()`) panic if no queue can accept the task. This happens when there is sleeping processes while `fork()` is called repeatedly until the queue is full. So we need to track the actual number of processes that could be re-enqueued. Thus the global variable `nact` is defined, and this tracks the number of processes that are `RUNNABLE`, `RUNNING`, or `SLEEPING`. When creating a new process, it checks whether `nact < nharts * QPROC` so that sleeping processes can always be re-enqueued.
- Mask excludes current hart: `pin()` forces the process to yield immediately, guaranteeing it reappears on an allowed queue. In the scheduler loop, the popped process that doesn't pass the affinity check is spilled to another hart by `runqspush`.
- Deadlock avoidance: Strict lock-ordering on multi-queue operations. Also, the locking order between `proc->lock` and `runq->lock` is fixed.
- The implementation is generalized to work also on single hart.

### 2.4 Optimizations

- Process placement prefers lighter queues with early exit (fast-paths such as when `lasthart` load < 4) to make common cases faster.
- Circular queues contain the pointer to `proc` so there's no copying the struct on queue opeartions.
- Circular queues operations are `O(1)` instead of `O(QPROC)`.
- Lock contention is minimized.
  - Migrating processes without touching the `proc` fields between harts does not require acquiring `proc->lock`.
  - Small critical sections.

## 3. Testing and Validation

### 3.1 Functional Tests

- `usertests` with single/multiple harts – baseline for functionality check.
- `task` workloads – affinity inheritance, migration after pin, and load balancing with various workloads.
- Stress tests forced queue saturation, rapid forks, etc.

### 3.2 Performance Experiment

| Scheduler | Workload | Completion Time (cycles) |
| -------- | -------- | --------------------: |
| Per-core queues, no stealing | Small jobs | 12,408,850 |
| Per-core queues, no stealing | Large jobs | 36,930,440 |
| Per-core queues, no stealing | Mixed (Uniform) | 58,846,930 |
| Per-core queues, no stealing | Mixed (Pareto) | 13,030,190 |
| Per-core queues, no stealing | Sum | 121,216,410 |
| Per-core queues + stealing   | Small jobs | 12,395,660 |
| Per-core queues + stealing   | Large jobs | 30,838,860 |
| Per-core queues + stealing   | Mixed (Uniform) | 50,458,920 |
| Per-core queues + stealing   | Mixed (Pareto) | 12,365,860 |
| Per-core queues + stealing   | Sum | 106,059,300 |

Ran each experiment 5 times, discarded two extremes, and averaged the remaining three. Overall, scheduler with idle-stealing has better performance in the experimented workloads.

### 3.3 Corner Case Verification

- Queue saturation: Confirmed panic paths never trigger under expected workloads with repeated `usertests` runs.
- Mask shrink on pin: Confirmed immediate yield and relocation to an allowed hart when picked up by the scheduler.

### 3.4 Effort Reflection

- Keeping the process migration deadlock-proof was the most time consuming part. There are several callers that can enqueue or dequeue the shared queues.
- Adding more implementations such as early-exit process pushing or idle-stealing made the functionality test results different. Even when the test passed with individual implementation applied, combined version had suffered from failing.
