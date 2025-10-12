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

// M-mode trap handler (called from machinevec assembly)
// Returns non-zero if mepc should be incremented (for ecall)
int
machinetrap(uint64 mcause, int target_hart)
{
  // Check if it's an ecall from S-mode (mcause == 9)
  if (mcause == 9) {
    // Send IPI by writing to CLINT MSIP register
    volatile uint32 *msip = (uint32*)CLINT_MSIP(target_hart);
    *msip = 1;  // Now set MSIP to trigger the interrupt
    return 1;   // Increment mepc to skip ecall instruction
  }
  
  // Check if it's a machine software interrupt (mcause MSB set, code 3)
  if ((mcause & (1ULL << 63)) && ((mcause & 0xFF) == 3)) {
    uint64 hartid = r_mhartid();
    
    // Increment the counter for this hart
    m_ipi_page.hart[hartid].cnt++;
    
    // Clear MSIP to acknowledge the interrupt
    volatile uint32 *msip = (uint32*)CLINT_MSIP(hartid);
    *msip = 0;
    
    return 0;  // Don't increment mepc
  }
  
  // Unknown trap cause - shouldn't happen
  return 0;
}

// Initialize whatever needed
void
ipi_init()
{

  // nharts count the total number of actual harts
  __sync_fetch_and_add(&nharts, 1);
  
  // Clear ecall from S-mode delegation (bit 9) to ensure it traps to M-mode
  uint64 medeleg = r_medeleg();
  medeleg &= ~(1L << 9);  // Clear bit 9: don't delegate S-mode ecall
  w_medeleg(medeleg);
  
  // Clear machine software interrupt delegation to prevent delegation to S-mode
  // We need to handle machine software interrupts in M-mode
  uint64 mideleg = r_mideleg();
  mideleg &= ~(1L << 3);  // Clear bit 3: don't delegate machine software interrupts
  w_mideleg(mideleg);
  
  // Set mtvec to point to machinevec (M-mode trap handler)
  w_mtvec((uint64)machinevec);
  
  // Enable machine software interrupts in MIE register
  // MIE_MSIE is bit 3
  uint64 mie = r_mie();
  mie |= (1L << 3);  // Enable machine software interrupt
  w_mie(mie);
  
  // Clear any pending machine software interrupt for this hart
  uint64 hartid = r_mhartid();
  volatile uint32 *msip = (uint32*)CLINT_MSIP(hartid);
  *msip = 0;
}

#endif
