//----------------------------------------------------------------
//
//  4190.307 Operating Systems (Fall 2025)
//
//  Project #5: xFFS: Faster File System for xv6
//
//  December 4, 2025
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
#include "kernel/fs.h"
#include "kernel/fcntl.h"

struct file_desc {
  char  *name;
  int   blocks;
  char  c;
};

struct file_desc files[] = { {"fsmall", 5, 's'},
                              {"fmedium", 20, 'm'}, 
                              {"flarge", 300, 'l'}
                            };

#define NFILES  (sizeof(files)/sizeof(struct file_desc))

void 
writefile(int i)
{
  int fd, b;
  char buf[BSIZE];

  memset(buf, files[i].c, sizeof(buf));
  printf("Writing file %s...\n", files[i].name);
  bdrop();
  fd = open(files[i].name, O_CREATE | O_RDWR);
  if (fd < 0)
  {
    printf("file open \"%s\" failed.\n", files[i].name);
    exit(1);
  }
  for (b = 0; b < files[i].blocks; b++)
    write(fd, buf, sizeof(buf));
  close(fd);

}

void
readfile(int i)
{
  int fd;
  char buf[BSIZE];

  printf("Reading file %s...\n", files[i].name);
  bdrop();
  fd = open(files[i].name, O_RDONLY);
  if (fd < 0)
  {
    printf("file open \"%s\" failed.\n", files[i].name);
    exit(2);
  }

  while (read(fd, buf, BSIZE));
  close(fd);
}

int
main(int argc, char *argv[])
{
  int i, rok, wok;

  if (argc == 1)
  {
    for (i = 0; i < NFILES; i++)
    { 
      writefile(i);
      readfile(i);
    }
  }
  else if ((argc == 2) && ((i = atoi(argv[1])) >= 0) && (i < NFILES))
  {
      writefile(i);
      readfile(i);
  }
  else if ((argc == 3) && ((i = atoi(argv[2])) >= 0) && (i < NFILES)
    && ((rok = (strcmp(argv[1], "r") == 0)) || (wok = strcmp(argv[1], "w") == 0)))
  {
    if (rok)
      readfile(i);
    else if (wok)
      writefile(i);
  }
  else
    printf("Usage: %s ['r'|'w'] [0|1|2]\n", argv[0]);

  exit(0);
}
