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
  int small[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
  int large[] = {8, 8, 8, 8, 8, 8, 8, 8};
  int uniform[] = {10, 10, 10, 10, 1, 1, 1, 1, 5, 5, 5, 5, 2, 2, 2, 2, 8, 8, 8, 8};
  int pareto[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 8, 8, 8, 8, 8, 8, 8, 8};

  int smallcnt = sizeof(small) / sizeof(int);
  int largecnt = sizeof(large) / sizeof(int);
  int uniformcnt = sizeof(uniform) / sizeof(int);
  int paretocnt = sizeof(pareto) / sizeof(int);

  int *workloads = 0;
  int workloadscnt = 0;

  // Take the second argument as the workload name and choose it from the above workloads
  if (argc != 2) {
    workloads = pareto;
    workloadscnt = paretocnt;
  } else {
    char *workload_name = argv[1];
    if (strcmp(workload_name, "uniform") == 0) {
      workloads = uniform;
      workloadscnt = uniformcnt;
    } else if (strcmp(workload_name, "small") == 0) {
      workloads = small;
      workloadscnt = smallcnt;
    } else if (strcmp(workload_name, "large") == 0) {
      workloads = large;
      workloadscnt = largecnt;
    } else if (strcmp(workload_name, "pareto") == 0) {
      workloads = pareto;
      workloadscnt = paretocnt;
    } else {
      printf("Invalid workload name\n");
      exit(1);
    }
  }

  pin(0);  // Unpinned - allow load balancing
  pause(1);
  begin = time();
  for (int i = 0; i < workloadscnt; i++)
  {
    if (fork() == 0)
    {
      pin(0);  // Unpinned - allow load balancing
      busyloop(workloads[i]);
      exit(0);
    }
  }

  for (int i = 0; i < workloadscnt; i++)
    wait(0);

  end = time();
  printf("done\n");
  printf("elapsed time: %lu (%lu - %lu)\n", end-begin, begin, end);
  exit(end-begin);
}
