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
  int span[] = {1, 2, 1, 4, 5, 3, 3, 2};

  pin(3);
  pause(1);
  begin = time();
  for (int i = 0; i < sizeof(span)/sizeof(int); i++)
  {
    if (fork() == 0)
    {
      pin(11);
      busyloop(span[i]);
      exit(0);
    }
  }

  for (int i = 0; i < sizeof(span)/sizeof(int); i++)
    wait(0);

  end = time();
  printf("done\n");
#ifndef LOG
  printf("elapsed time: %lu (%lu - %lu)\n", end-begin, begin, end);
#endif
  exit(end-begin);
}
