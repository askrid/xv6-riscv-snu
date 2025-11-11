//----------------------------------------------------------------
//
//  4190.307 Operating Systems (Fall 2025)
//
//  Project #4: P3: Per-Process Paging
//
//  November 11, 2025
//
//  Jin-Soo Kim (jinsoo.kim@snu.ac.kr)
//  Systems Software & Architecture Laboratory
//  Dept. of Computer Science and Engineering
//  Seoul National University
//
//----------------------------------------------------------------

#include <assert.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>

#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/fs.h"
#include "kernel/swap.h"

/* Swap disk layout:
   +----------+----------+----------+----------+----------+
   |swap      | swap     | swap     |          | swap     |
   |superblock| slot 0   | slot 1   |    ...   | slot n-1 |
   |(4KiB)    | (4KiB)   | (4KiB)   |          | (4KiB)   |
   +----------+----------+----------+----------+----------+
*/


int swfd;
char zeroes[SBSIZE];

uint
xint(uint x)
{
  uint y;
  uchar *a = (uchar*)&y;
  a[0] = x;
  a[1] = x >> 8;
  a[2] = x >> 16;
  a[3] = x >> 24;
  return y;
}

void
die(const char *s)
{
  perror(s);
  exit(1);
}


void
wswapblock(uint blk, void *buf)
{
  if(lseek(swfd, blk * SBSIZE, 0) != blk * SBSIZE)
    die("lseek");
  if(write(swfd, buf, SBSIZE) != SBSIZE)
    die("write");
}

int
main(int argc, char *argv[])
{
  struct stat st;
  int swapblks;
  char buf[SBSIZE];
  struct superblock_swap sb;

  static_assert(sizeof(int) == 4, "Integers must be 4 bytes!");

  if(argc < 2){
    fprintf(stderr, "Usage: mkswap swap.img\n");
    exit(1);
  }

  swfd = open(argv[1], O_RDWR, 0666);
  if(swfd < 0)
    die(argv[1]);

  if (fstat(swfd, &st) < 0)
    die(argv[1]);
  swapblks = st.st_size / SBSIZE;

  sb.magic = xint(SWAP_MAGIC);
  sb.size = xint(swapblks);
  printf("swap: total %d 4KiB blocks\n", swapblks);

  for(int i = 0; i < swapblks; i++)
    wswapblock(i, zeroes);

  memset(buf, 0, sizeof(buf));
  memmove(buf, &sb, sizeof(sb));
  wswapblock(0, buf);
  close(swfd);

  exit(0);
}

