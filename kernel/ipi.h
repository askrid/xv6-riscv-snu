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

// m_ipi_page is accessible only in machine mode (M-mode).
// You may add additional per-hart fields here, as long as the total
// size does not exceed 4096 bytes.
// Resize pad[] so the overall structure size is exactly 4096 bytes.

struct m_ipi_page_t {
	struct {
		volatile uint64 cnt;
		// Pad to cache line size (64 bytes) to prevent false sharing
		// When multiple harts update counters simultaneously, this avoids
		// cache line bouncing between cores
		char pad[64 - sizeof(uint64)];
	} hart[NCPU];

	char pad[4096 - (64 * NCPU)];
} __attribute__((aligned(4096)));

extern struct m_ipi_page_t m_ipi_page;
extern volatile int nharts;

extern void ipi_init();
extern void machinevec();
extern uint64 machinetrap(uint64 mcause, uint64 arg0, uint64 arg1);

// M-mode ecall command codes
#define MCMD_PING 0
#define MCMD_PONG 1

static inline void
w_mtvec(uint64 x)
{
  asm volatile("csrw mtvec, %0" : : "r" (x));
}

static inline uint64
r_mtvec()
{
  uint64 x;
  asm volatile("csrr %0, mtvec" : "=r" (x) );
  return x;
}

#endif


