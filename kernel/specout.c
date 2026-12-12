// Q5 Part 4: externalization barrier for console and pipe writes.
#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "file.h"
#include "proc.h"

#define HOLDBYTES 2048
#define HOLDRECS  16

struct hrec {
  struct file *f; // 0 = console, else a pipe's write-end file (we hold a ref)
  int len;
};

static struct hold {
  struct spinlock lock;
  int nrec, nbytes;
  struct hrec rec[HOLDRECS];
  char data[HOLDBYTES];
} hold[NSPEC];

void
holdinit(void)
{
  for (int i = 0; i < NSPEC; i++)
    initlock(&hold[i].lock, "hold");
}

// Called from filewrite() for a speculative writer whose output would be
// visible outside. Returns bytes held, or -1 if nothing could be held.
// It NEVER falls back to writing for real.
int
spec_hold_output(int id, struct file *f, uint64 addr, int n)
{
  struct hold *h = &hold[id - 1];
  struct file *key = (f->type == FD_PIPE) ? f : 0;
  int done = 0;

  while (done < n) {
    char tmp[64];
    int m = n - done;
    if (m > (int)sizeof(tmp))
      m = sizeof(tmp);
    if (either_copyin(tmp, 1, addr + done, m) < 0)
      break;
    acquire(&h->lock);
    if (h->nbytes + m > HOLDBYTES) {
      release(&h->lock);
      break;
    }
    struct hrec *r = h->nrec ? &h->rec[h->nrec - 1] : 0;
    if (!(r && r->f == key)) { // start a new record
      if (h->nrec == HOLDRECS) {
        release(&h->lock);
        break;
      }
      r = &h->rec[h->nrec++];
      r->f = key;
      r->len = 0;
      if (key)
        filedup(key); // keeps the pipe alive until release/discard
    }
    memmove(h->data + h->nbytes, tmp, m);
    h->nbytes += m;
    r->len += m;
    release(&h->lock);
    done += m;
  }
  return done > 0 ? done : (n == 0 ? 0 : -1);
}

// Release held output, in order. Called AFTER end_op() has returned.
// Assumes the speculation's processes are quiescent (same as commit).
void
spec_flush_output(int id)
{
  struct hold *h = &hold[id - 1];
  struct hrec recs[HOLDRECS];
  int nrec;

  acquire(&h->lock);
  nrec = h->nrec;
  memmove(recs, h->rec, sizeof(recs));
  release(&h->lock);

  int off = 0;
  for (int i = 0; i < nrec; i++) {
    if (recs[i].f == 0) {
      devsw[CONSOLE].write(0, (uint64)(h->data + off), recs[i].len);
    } else {
      pipewrite_k(recs[i].f->pipe, h->data + off, recs[i].len);
      fileclose(recs[i].f);
    }
    off += recs[i].len;
  }

  acquire(&h->lock);
  h->nrec = 0;
  h->nbytes = 0;
  release(&h->lock);
}

// Throw held output away (abort / failed commit / auto-abort).
void
spec_discard_output(int id)
{
  struct hold *h = &hold[id - 1];
  struct file *fs[HOLDRECS];
  int nrec;

  acquire(&h->lock);
  nrec = h->nrec;
  for (int i = 0; i < nrec; i++)
    fs[i] = h->rec[i].f;
  h->nrec = 0;
  h->nbytes = 0;
  release(&h->lock);

  for (int i = 0; i < nrec; i++)
    if (fs[i])
      fileclose(fs[i]);
}
