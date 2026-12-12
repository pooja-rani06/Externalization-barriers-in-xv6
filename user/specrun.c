#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

static void
usage(void)
{
  fprintf(2, "usage: specrun <commit|abort> [-o outfile] cmd [args...]\n");
  exit(2);
}

int
main(int argc, char **argv)
{
  int commit, ci = 2, st;
  char *out = 0;

  if (argc < 3)
    usage();
  commit = strcmp(argv[1], "commit") == 0;
  if (!commit && strcmp(argv[1], "abort") != 0)
    usage();
  if (strcmp(argv[2], "-o") == 0) {
    if (argc < 5)
      usage();
    out = argv[3];
    ci = 4;
  }

  printf("SPEC begin: decision=%s cmd=%s\n", argv[1], argv[ci]);

  if (fork() == 0) { // worker: this process owns the speculation
    int code = 0, c;
    if (xbegin() < 0)
      exit(100);
    c = fork();
    if (c == 0) {
      if (out) {
        int fd = open(out, O_CREATE | O_WRONLY | O_TRUNC);
        if (fd < 0)
          exit(101);
        close(1);
        dup(fd);
        close(fd);
      }
      exec(argv[ci], &argv[ci]);
      exit(127);
    }
    wait(&st);
    if (st != 0)
      code |= 1;
    if (commit) {
      if (xcommit() < 0)
        code |= 2;
    } else {
      xabort();
    }
    exit(code);
  }
  wait(&st);
  printf("SPEC end: cmd_failed=%d commit_failed=%d decision=%s\n", st & 1,
         (st >> 1) & 1, argv[1]);
  exit(0);
}
