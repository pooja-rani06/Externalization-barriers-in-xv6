#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  int n = argc > 1 ? atoi(argv[1]) : 1, fd, r;

  unlink("ct_a");
  unlink("ct_b");
  fd = open("ct_a", O_CREATE | O_RDWR);
  write(fd, "OLDOLDOLD", 9);
  close(fd);

  xbegin();
  fd = open("ct_a", O_WRONLY | O_TRUNC);
  write(fd, "NEWNEWNEW", 9);
  close(fd);
  fd = open("ct_b", O_CREATE | O_RDWR);
  write(fd, "B", 1);
  close(fd);

  crashat(n); // armed only for xcommit
  r = xcommit();
  crashat(0);
  printf("COMMIT-DONE r=%d\n", r);
  exit(0);
}
