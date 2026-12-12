// Speculation table (Q5, Part 1)
#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "riscv.h"
#include "proc.h"
#include "defs.h"

extern struct proc proc[NPROC];

struct {
  struct spinlock lock;
  int active;
  int nproc; // live processes in this speculation
} specs[NSPEC];

void
specinit(void)
{
  for (int i = 0; i < NSPEC; i++)
    initlock(&specs[i].lock, "spec");
}

// Allocate a speculation id (1..NSPEC), or -1 if none free.
int
spec_new(void)
{
  for (int i = 0; i < NSPEC; i++) {
    acquire(&specs[i].lock);
    if (!specs[i].active) {
      specs[i].active = 1;
      specs[i].nproc = 1;
      release(&specs[i].lock);
      return i + 1;
    }
    release(&specs[i].lock);
  }
  return -1;
}

// A forked child joins its parent's speculation.
void
spec_join(int id)
{
  acquire(&specs[id - 1].lock);
  specs[id - 1].nproc++;
  release(&specs[id - 1].lock);
}

// Called from kexit(). If this was the last live process of an
// active speculation and it never committed, abort it.
void
spec_leave(struct proc *p)
{
  int id = p->spec, last = 0;
  if (!id)
    return;
  acquire(&specs[id - 1].lock);
  if (specs[id - 1].active && --specs[id - 1].nproc == 0)
    last = 1;
  release(&specs[id - 1].lock);
  if (last) {
    spec_abort(id);
    spec_end(id);
  }
}

// Clear spec on every process and free the slot.
void
spec_end(int id)
{
  iinvalidate_spec(id);
  for (struct proc *q = proc; q < &proc[NPROC]; q++) {
    acquire(&q->lock);
    if (q->spec == id)
      q->spec = 0;
    release(&q->lock);
  }
  acquire(&specs[id - 1].lock);
  specs[id - 1].active = 0;
  specs[id - 1].nproc = 0;
  release(&specs[id - 1].lock);
}
