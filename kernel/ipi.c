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
// arg0: data (e.g., target hart)
// arg1: command code (MCMD_PING or MCMD_PONG)
// Returns: value to put in a0, or special mepc handling code
uint64
machinetrap(uint64 mcause, uint64 arg0, uint64 arg1)
{
  // Check if it's an ecall from S-mode (mcause == 9)
  if (mcause == 9) {
    uint64 cmd = arg1;
    
    if (cmd == MCMD_PING) {
      // Send IPI by writing to CLINT MSIP register
      int target_hart = (int)arg0;
      volatile uint32 *msip = (uint32*)CLINT_MSIP(target_hart);
      *msip = 1;  // Set MSIP to trigger the interrupt
      return 0;   // Return value doesn't matter for ping
    }
    else if (cmd == MCMD_PONG) {
      // Read and return the counter value for the specified hart
      int hart = (int)arg0;
      if (hart >= 0 && hart < nharts) {
        return m_ipi_page.hart[hart].cnt;
      }
      return 0;  // Invalid hart
    }
    
    return 0;  // Unknown command
  }
  
  // Check if it's a machine software interrupt (mcause MSB set, code 3)
  if ((mcause & (1ULL << 63)) && ((mcause & 0xFF) == 3)) {
    uint64 hartid = r_mhartid();
    
    // Must do this before re-enabling interrupts to avoid immediate re-entry
    volatile uint32 *msip = (uint32*)CLINT_MSIP(hartid);
    *msip = 0;
    
    // Increment the counter atomically
    // Use atomic fetch-and-add to prevent races with nested interrupts
    __sync_fetch_and_add(&m_ipi_page.hart[hartid].cnt, 1);
    
    // Re-enable machine interrupts to allow nested interrupts
    // mstatus.MIE is bit 3
    uint64 mstatus = r_mstatus();
    mstatus |= (1L << 3);  // Set MIE bit
    w_mstatus(mstatus);
    
    // Note: Interrupts are now enabled, nested M-mode interrupts can occur
    // When we return via mret, hardware will restore the previous interrupt state
    
    return 0;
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
