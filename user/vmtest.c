#include "kernel/types.h"
#include "kernel/param.h"
#include "user/user.h"

#define   N  20      

struct rss_stats r;

volatile int a[N][1024] __attribute__((aligned(4096)));        

void
rssdump(void)
{
  rss_stat(&r);
  printf("** quota:%d, rss:%d, nrss:%d, faults:%d, swapins:%d, swapouts:%d\n",
      r.quota, r.rss, r.nrss, r.faults, r.swapins, r.swapouts);
}

int
main(int argc, char *argv[])
{
  int res = 0;

  printf("a[]: 0x%lx - 0x%lx\n", (uint64)&a[0], ((uint64)&a[N]-1));
  for (int i = 0; i < N; i++)
  {
    printf("Writing to 0x%lx (%d)\n", (uint64)&a[i][i], i);
    a[i][i] = i;
    rssdump();
  }

  for (int i = 0; i < N; i++)
  {
    printf("Reading from 0x%lx (%d)\n", (uint64)&a[i][i], i);
    res += a[i][i];
    rssdump();
  }

  printf("%s\n", (res == N*(N-1)/2)? "correct" : "wrong");

  return res;
}


