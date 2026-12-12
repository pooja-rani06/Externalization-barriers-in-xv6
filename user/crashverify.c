#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

int
main(void)
{
  char buf[32];
  int fd, r = 0, b;

  fd = open("ct_a", O_RDONLY);
  if (fd >= 0) {
    r = read(fd, buf, sizeof buf - 1);
    close(fd);
  }
  if (r < 0)
    r = 0;
  buf[r] = 0;
  b = open("ct_b", O_RDONLY);
  if (b >= 0)
    close(b);
  printf("VERIFY a=%s b=%s\n", buf, b >= 0 ? "exists" : "missing");
  exit(0);
}
