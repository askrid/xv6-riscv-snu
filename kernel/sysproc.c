#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "vm.h"

#ifdef SNU
#include "ipi.h"
#endif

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
sys_ping(void)
{
	int hart;
	
	// Get the hart number argument from user space
	argint(0, &hart);
	
	// Validate hart number against actual number of harts
	if (hart < 0 || hart >= nharts) {
		return -1;
	}
	
	// Issue ecall to M-mode with hart number in a0, command in a1
	// The M-mode handler will send the IPI
	asm volatile(
		"mv a0, %0\n\t"
		"li a1, %1\n\t"
		"ecall"
		: : "r"(hart), "i"(MCMD_PING) : "a0", "a1", "memory"
	);
	
	return 0;
}


uint64
sys_pong(void)
{
	int hart;
	uint64 cnt;
	
	// Get the hart number argument from user space
	argint(0, &hart);
	
	// Validate hart number against actual number of harts
	if (hart < 0 || hart >= nharts) {
		return -1;
	}
	
	// Issue ecall to M-mode with hart number in a0, command in a1
	// The M-mode handler will read and return the counter value
	asm volatile(
		"mv a0, %1\n\t"
		"li a1, %2\n\t"
		"ecall\n\t"
		"mv %0, a0"
		: "=r"(cnt)
		: "r"(hart), "i"(MCMD_PONG)
		: "a0", "a1", "memory"
	);
	
	return cnt;
}
#endif
