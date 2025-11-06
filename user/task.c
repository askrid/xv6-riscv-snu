//----------------------------------------------------------------
//
//  4190.307 Operating Systems (Fall 2025)
//
//  Project #3: The Road to Balance
//
//  October 14, 2025
//
//  Jin-Soo Kim (jinsoo.kim@snu.ac.kr)
//  Systems Software & Architecture Laboratory
//  Dept. of Computer Science and Engineering
//  Seoul National University
//
//----------------------------------------------------------------

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

__attribute__((optimize("Og"), noinline))
void
busyloop(int n)
{
  for (int i = 0; i < 100000000*n; i++)
    asm volatile("nop");
}


int
main(int argc, char *argv[])
{
  uint64 begin, end;
  // Imbalanced workload: varying workloads to test load balancing
  int workloads[] = {10, 10, 10, 10, 1, 1, 1, 1, 5, 5, 5, 5, 2, 2, 2, 2};

  pin(0);  // Unpinned - allow load balancing
  pause(1);
  begin = time();
  for (int i = 0; i < sizeof(workloads)/sizeof(int); i++)
  {
    if (fork() == 0)
    {
      pin(0);  // Unpinned - allow load balancing
      busyloop(workloads[i]);
      exit(0);
    }
  }

  for (int i = 0; i < sizeof(workloads)/sizeof(int); i++)
    wait(0);

  end = time();
  printf("done\n");
  printf("elapsed time: %lu (%lu - %lu)\n", end-begin, begin, end);
  exit(end-begin);
}
