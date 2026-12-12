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

int
main(void)
{
  char buf[64], a[64], b[64], c;
  int fd, q[2], r0, r1, e;

  unlink("sh_a");
  unlink("sh_b");
  fd = open("sh_a", O_CREATE | O_RDWR);
  write(fd, "REAL", 4);
  close(fd);
  pipe(q);

  if (fork() == 0) { // outside observer (forked before xbegin)
    close(q[0]);
    pause(20); // look while the parent is speculating
    readfile("sh_a", buf, sizeof buf);
    printf("outside sees sh_a = %s (want REAL)\n", buf);
    fd = open("sh_b", O_RDONLY);
    printf("outside open sh_b = %d (want -1)\n", fd);
    write(q[1], "y", 1);
    exit(0);
  }
  close(q[1]);

  r0 = xbegin();
  fd = open("sh_a", O_WRONLY | O_TRUNC);
  write(fd, "FAKE!", 5);
  close(fd);
  fd = open("sh_b", O_CREATE | O_RDWR);
  write(fd, "NEW", 3);
  close(fd);
  readfile("sh_a", a, sizeof a);
  readfile("sh_b", b, sizeof b);
  read(q[0], &c, 1); // wait until the outside observer has looked
  r1 = xabort();

  printf("xbegin: %d (want 0)\n", r0);
  printf("inside sees sh_a = %s (want FAKE!)\n", a);
  printf("inside sees sh_b = %s (want NEW)\n", b);
  printf("xabort: %d (want 0)\n", r1);
  readfile("sh_a", buf, sizeof buf);
  printf("after abort sh_a = %s (want REAL)\n", buf);
  e = open("sh_b", O_RDONLY);
  printf("after abort open sh_b = %d (want -1)\n", e);
  close(q[0]);
  wait(0);
  unlink("sh_a");
  exit(0);
}
