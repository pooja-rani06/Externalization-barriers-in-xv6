#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

#define REPS_OUT 5
#define REPS_IN 50
#define NSIZES 19

static char buf[1024];

// Write kb KB to a (re)created file; returns bytes accepted (0 if open failed).
static int
wfile(char *name, int kb)
{
  int fd = open(name, O_CREATE | O_WRONLY | O_TRUNC);
  int i, r, total = 0;
  if (fd < 0)
    return 0;
  for (i = 0; i < kb; i++) {
    r = write(fd, buf, 1024);
    if (r <= 0)
      break;
    total += r;
    if (r < 1024)
      break;
  }
  close(fd);
  return total;
}

int
main(void)
{
  int sizes[NSIZES] = {1, 2, 4, 8, 16, 24, 32, 40, 48, 56, 64,
                       80, 96, 112, 128, 160, 192, 224, 256};
  int outt[NSIZES], int_[NSIZES], inb[NSIZES], leak[NSIZES], xbfail[NSIZES];
  int s, r, t0, fd, b;

  memset(buf, 'x', sizeof buf);

  for (s = 0; s < NSIZES; s++) {
    int kb = sizes[s];

    unlink("ct_f");
    t0 = uptime();
    for (r = 0; r < REPS_OUT; r++)
      wfile("ct_f", kb);
    outt[s] = uptime() - t0;
    unlink("ct_f");

    inb[s] = 1 << 30; // minimum bytes accepted over all reps
    xbfail[s] = 0;
    t0 = uptime();
    for (r = 0; r < REPS_IN; r++) {
      if (xbegin() < 0) {
        xbfail[s]++;
        continue;
      }
      b = wfile("ct_f", kb);
      if (b < inb[s])
        inb[s] = b;
      xabort();
    }
    int_[s] = uptime() - t0;
    if (inb[s] == (1 << 30))
      inb[s] = 0;

    fd = open("ct_f", O_RDONLY); // must not exist after aborts
    leak[s] = fd >= 0;
    if (fd >= 0)
      close(fd);
    unlink("ct_f");
  }

  for (s = 0; s < NSIZES; s++)
    printf("COST kb=%d out_ticks=%d out_reps=%d in_ticks=%d in_reps=%d in_bytes=%d want=%d leak=%d xbfail=%d\n",
           sizes[s], outt[s], REPS_OUT, int_[s], REPS_IN, inb[s], sizes[s] * 1024, leak[s], xbfail[s]);
  exit(0);
}
