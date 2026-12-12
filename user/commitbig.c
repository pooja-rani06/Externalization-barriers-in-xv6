#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

static char buf[1024];

static int
wfile(char *name, int kb)
{
  int fd = open(name, O_CREATE | O_WRONLY | O_TRUNC), i, r, t = 0;
  if (fd < 0)
    return 0;
  for (i = 0; i < kb; i++) {
    r = write(fd, buf, 1024);
    if (r <= 0)
      break;
    t += r;
    if (r < 1024)
      break;
  }
  close(fd);
  return t;
}

static int
fsize(char *name) // -1 if missing
{
  int fd = open(name, O_RDONLY), n, t = 0;
  if (fd < 0)
    return -1;
  while ((n = read(fd, buf, sizeof buf)) > 0)
    t += n;
  close(fd);
  return t;
}

int
main(void)
{
  int sizes[] = {64, 66, 68, 70, 72, 74, 76, 78, 80, 82, 84, 86, 88};
  int i, acc[13], rc[13], sz[13];

  memset(buf, 'y', sizeof buf);
  for (i = 0; i < 13; i++) {
    unlink("cb_f");
    xbegin();
    acc[i] = wfile("cb_f", sizes[i]);
    rc[i] = xcommit();
    if (rc[i] < 0)
      xabort(); // make sure no speculation is left open
    sz[i] = fsize("cb_f");
    unlink("cb_f");
  }
  for (i = 0; i < 13; i++)
    printf("CB kb=%d accepted=%d xcommit=%d real_size=%d %s\n", sizes[i], acc[i],
           rc[i], sz[i],
           (rc[i] == 0 && sz[i] == acc[i]) || (rc[i] < 0 && sz[i] == -1) ? "ALL-OR-NOTHING" : "BAD");
  exit(0);
}
