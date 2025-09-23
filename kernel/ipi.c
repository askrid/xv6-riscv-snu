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

// Initialize whatever needed
void
ipi_init()
{

  // nharts count the total number of actual harts
  __sync_fetch_and_add(&nharts, 1);
















}

#endif

