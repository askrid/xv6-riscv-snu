#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  int h, n;

  if (!(argc == 2 || argc == 3))
	{
    fprintf(2, "usage: %s hart count\n", argv[0]);
    exit(1);
  }

  h = atoi(argv[1]);
  n = (argv[2])? atoi(argv[2]) : 1;
  if (n <= 0)
  {
	  printf("%s: invalid count %d\n", argv[0], n);
	  return -1;
  }

  for (int i = 0; i < n; i++)
	{
		if (ping(h) < 0)
		{
			printf("%s: ping(%d) failed\n", argv[0], h);
			return -1;
		}
	}
  printf("%s: sent %d IPI%s to hart %d\n", argv[0], n, (n>1)? "s":"", h);
  return 0;
}
