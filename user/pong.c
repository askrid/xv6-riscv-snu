#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  int h, n;

  if (argc != 2)
	{
    fprintf(2, "usage: %s hart\n", argv[0]);
    exit(1);
  }

  h = atoi(argv[1]);
	n = pong(h);
  printf("%s: hart %d count = %d\n", argv[0], h, n);
  return 0;
}
