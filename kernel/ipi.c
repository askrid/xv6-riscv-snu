//-------------------------------------------------------------------
//
// 4190.307: Operating Systems (Fall 2025)
//
// Project #2: Ping, Pong
//
// Jin-Soo Kim (jinsoo.kim@snu.ac.kr)
// Dept. of Computer Science and Enginnering
// Seoul National University
//
//-------------------------------------------------------------------

#ifdef SNU
#include "param.h"
#include "types.h"
#include "memlayout.h"
#include "riscv.h"
#include "ipi.h"

struct m_ipi_page_t m_ipi_page;
volatile int nharts = 0;

// M-mode stack for each hart (4KB per hart)
__attribute__ ((aligned (16))) char m_stack[4096 * NCPU];

// Initialize whatever needed
void
ipi_init()
{

  // nharts count the total number of actual harts
  __sync_fetch_and_add(&nharts, 1);
  
  // Initialize this hart's IPI data
  uint64 hartid = r_mhartid();
  m_ipi_page.hart[hartid].cnt = 0;
  m_ipi_page.hart[hartid].pending = 0;
  m_ipi_page.hart[hartid].lock = 0;
  
  // Clear ecall from S-mode delegation
  uint64 medeleg = r_medeleg();
  medeleg &= ~(1L << 9);
  w_medeleg(medeleg);
  
  // Clear machine software interrupt delegation
  uint64 mideleg = r_mideleg();
  mideleg &= ~(1L << 3);
  w_mideleg(mideleg);
  
  // Set mtvec to point to machinevec
  w_mtvec((uint64)machinevec);
  
  // Enable machine software interrupts in MIE register
  uint64 mie = r_mie();
  mie |= (1L << 3);
  w_mie(mie);
  
  // Clear any pending machine software interrupt for this hart
  volatile uint32 *msip = (uint32*)CLINT_MSIP(hartid);
  *msip = 0;
}

#endif
