#include "kernel/types.h"
#include "user/user.h"

int
main(void)
{
  int r1, r2, r3, r5, r6, r7, st;

  r1 = xcommit();
  r2 = xbegin();
  r3 = xbegin();
  if (fork() == 0)
    exit(xabort() == 0 ? 0 : 1);
  wait(&st);
  r5 = xcommit();
  r6 = xbegin();
  r7 = xabort();
  // printed only now: output from inside a speculation is held / discarded
  printf("xcommit w/o begin: %d (want -1)\n", r1);
  printf("xbegin: %d (want 0)\n", r2);
  printf("nested xbegin: %d (want -1)\n", r3);
  printf("child xabort returned 0: %d (want 0)\n", st);
  printf("parent xcommit after child abort: %d (want -1)\n", r5);
  printf("xbegin again: %d (want 0)\n", r6);
  printf("xabort: %d (want 0)\n", r7);
  exit(0);
}
