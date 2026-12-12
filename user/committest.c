#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

static void
readfile(char *path, char *buf, int n)
{
  int fd = open(path, O_RDONLY), r = 0;
  if (fd >= 0) {
    r = read(fd, buf, n - 1);
    close(fd);
  }
  if (r < 0)
    r = 0;
  buf[r] = 0;
}

static void
wr(char *path, char *s, int flags)
{
  int fd = open(path, flags);
  if (fd >= 0) {
    write(fd, s, strlen(s));
    close(fd);
  }
}

static int
exists(char *path)
{
  int fd = open(path, O_RDONLY);
  if (fd >= 0)
    close(fd);
  return fd >= 0;
}

int
main(void)
{
  char buf[64], c;
  int p[2], q[2], r, b0, i_a, i_b;

  // ---------- T1: rm a + write b, visible all at once on commit ----------
  unlink("cm_a");
  unlink("cm_b");
  wr("cm_a", "OLD", O_CREATE | O_RDWR);
  pipe(p);
  pipe(q);
  if (fork() == 0) { // outside observer
    close(p[1]);
    close(q[0]);
    pause(20);
    printf("T1 outside, before commit: cm_a exists=%d (want 1)\n", exists("cm_a"));
    printf("T1 outside, before commit: cm_b exists=%d (want 0)\n", exists("cm_b"));
    write(q[1], "y", 1);
    read(p[0], &c, 1); // arrives only when xcommit releases the held pipe write
    printf("T1 outside, after commit:  cm_a exists=%d (want 0)\n", exists("cm_a"));
    readfile("cm_b", buf, sizeof buf);
    printf("T1 outside, after commit:  cm_b = %s (want hi)\n", buf);
    exit(0);
  }
  close(p[0]);
  close(q[1]);
  b0 = xbegin();
  unlink("cm_a");
  wr("cm_b", "hi", O_CREATE | O_RDWR);
  i_a = exists("cm_a");
  i_b = exists("cm_b");
  write(p[1], "c", 1); // held: its reader is outside
  read(q[0], &c, 1);   // outside has looked at the real disk
  r = xcommit();
  printf("T1 xbegin: %d (want 0)\n", b0);
  printf("T1 inside: cm_a exists=%d (want 0), cm_b exists=%d (want 1)\n", i_a, i_b);
  printf("T1 xcommit: %d (want 0)\n", r);
  close(p[1]);
  close(q[0]);
  wait(0);
  unlink("cm_b");

  // ---------- T2: conflict, outside changes the same file ----------
  unlink("cf_a");
  wr("cf_a", "BASE", O_CREATE | O_RDWR);
  pipe(q);
  if (fork() == 0) {
    close(q[0]);
    pause(20);
    wr("cf_a", "OUTS", O_WRONLY | O_TRUNC);
    write(q[1], "y", 1);
    exit(0);
  }
  close(q[1]);
  b0 = xbegin();
  wr("cf_a", "SPEC", O_WRONLY | O_TRUNC);
  read(q[0], &c, 1); // outside has now written cf_a
  r = xcommit();
  printf("T2 xbegin: %d (want 0)\n", b0);
  printf("T2 xcommit with conflict: %d (want -1)\n", r);
  readfile("cf_a", buf, sizeof buf);
  printf("T2 cf_a after = %s (want OUTS: outside change survives)\n", buf);
  close(q[0]);
  wait(0);
  unlink("cf_a");

  // ---------- T3: commit with no outside activity ----------
  unlink("cg_a");
  b0 = xbegin();
  wr("cg_a", "KEEP", O_CREATE | O_RDWR);
  r = xcommit();
  printf("T3 xbegin: %d (want 0)\n", b0);
  printf("T3 xcommit: %d (want 0)\n", r);
  readfile("cg_a", buf, sizeof buf);
  printf("T3 cg_a = %s (want KEEP)\n", buf);
  unlink("cg_a");
  exit(0);
}
