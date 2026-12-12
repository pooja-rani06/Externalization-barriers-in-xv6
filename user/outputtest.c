#include "kernel/types.h"
#include "user/user.h"

int
main(void)
{
  int p[2], q[2], st, n;
  char buf[32];

  // ---- A: abort. Neither console text nor pipe data may escape ----
  pipe(p);
  if (fork() == 0) {
    close(p[1]);
    n = read(p[0], buf, sizeof buf - 1);
    printf("A outside reader got %d bytes (want 0)\n", n);
    exit(0);
  }
  close(p[0]);
  xbegin();
  printf("A-GHOST: this console line must NEVER appear\n");
  write(p[1], "GHOST", 5);
  xabort();
  close(p[1]);
  wait(0);

  // ---- B: commit. Both are released at xcommit ----
  pipe(p);
  if (fork() == 0) {
    close(p[1]);
    n = read(p[0], buf, sizeof buf - 1); // blocks until commit releases it
    if (n < 0)
      n = 0;
    buf[n] = 0;
    printf("B outside reader got %d bytes: %s (want 6: COMMIT)\n", n, buf);
    exit(0);
  }
  close(p[0]);
  printf("B before xbegin\n");
  xbegin();
  printf("B-HELD: console line released at xcommit\n");
  write(p[1], "COMMIT", 6);
  pause(10);
  n = xcommit();
  printf("B xcommit: %d (want 0)\n", n);
  close(p[1]);
  wait(0);

  // ---- C: a pipe created INSIDE the speculation is not held ----
  xbegin();
  pipe(q);
  if (fork() == 0) {
    close(q[1]);
    n = read(q[0], buf, sizeof buf);
    exit(n);
  }
  close(q[0]);
  write(q[1], "INNER", 5);
  close(q[1]);
  wait(&st);
  n = xcommit();
  printf("C inner pipe delivered %d bytes (want 5), xcommit=%d (want 0)\n", st, n);
  exit(0);
}
