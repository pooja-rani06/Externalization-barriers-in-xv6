#include "kernel/types.h"
#include "user/user.h"
int main(void)
{
  int p[2], q[2]; char c;
  pipe(p); pipe(q);
  if (fork() == 0) {
    close(p[1]); close(q[0]);
    read(p[0], &c, 1);
    write(q[1], "y", 1);
    exit(0);
  }
  close(p[0]); close(q[1]);
  xbegin();
  write(p[1], "g", 1);
  read(q[0], &c, 1);
  xcommit();
  exit(0);
}
