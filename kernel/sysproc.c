#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "vm.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  kexit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return kfork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return kwait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int t;
  int n;

  argint(0, &n);
  argint(1, &t);
  addr = myproc()->sz;

  if(t == SBRK_EAGER || n < 0) {
    if(growproc(n) < 0) {
      return -1;
    }
  } else {
    // Lazily allocate memory for this process: increase its memory
    // size but don't allocate memory. If the processes uses the
    // memory, vmfault() will allocate it.
    if(addr + n < addr)
      return -1;
    myproc()->sz += n;
  }
  return addr;
}

uint64
sys_pause(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if(n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(killed(myproc())){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kkill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

#ifdef SNU
uint64
sys_time(void)
{
  return r_time();
}

uint64
sys_pin(void)
{
  int mask;
  struct proc *p = myproc();
  
  argint(0, &mask);
  
  acquire(&p->lock); // It is assured that p->state is RUNNING.
  
  // Query mode
  if(mask == -1) {
    int curmask = p->mask;
    release(&p->lock);
    return curmask;
  }
  
  // Unpin mode
  if(mask == 0) {
    p->mask = 0;
    release(&p->lock);
    return 0;
  }
  
  // Set mode
  if(mask > 0) {
    int valid_mask = mask;
    for(int i = nharts; i < NCPU; i++) {
      valid_mask &= ~(1 << i);
    }
    if(valid_mask == 0) {
      release(&p->lock);
      return -1;
    }

    p->mask = valid_mask;
    
    // Yield if current hart is no longer permitted.
    int hart = cpuid();
    if((p->mask & (1 << hart)) == 0) {
      rqpop(p);
      if (rqpush(p) < 0) {
        panic("sys_pin: queues are full"); // Return error instead of panicking? -> Nowhere to return since the process is gone.
      }
      p->state = RUNNABLE;
#ifdef LOG
      PRINTLOG_END;
#endif
      sched();
    }

    release(&p->lock);
    return 0;
  }
  
  // Invalid mask (negative but not -1)
  release(&p->lock);
  return -1;
}
#endif
