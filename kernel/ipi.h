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

// Per-hart IPI counter entry (64 bytes to avoid false sharing)
struct m_ipi_hart_t {
	volatile uint64 cnt;      // Total ping() invocations (incremented on each interrupt)
	volatile uint64 pending;  // Number of pending IPIs waiting to be delivered
	volatile uint64 lock;     // Spinlock for this hart's IPI data
	char _pad[40];            // Pad to 64 bytes (cache line size)
} __attribute__((aligned(64)));

// M-mode IPI page (exactly 4096 bytes, M-mode accessible only)
struct m_ipi_page_t {
	struct m_ipi_hart_t hart[NCPU];  // 8 * 64 = 512 bytes
	char _pad[3584];                  // 4096 - 512 = 3584 bytes
} __attribute__((aligned(4096)));

extern struct m_ipi_page_t m_ipi_page;
extern volatile int nharts;

extern void ipi_init();
extern void machinevec();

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


