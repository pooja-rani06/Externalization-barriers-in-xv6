// Shadow blocks (Q5, Part 2).
// A speculative process sees a private copy of every block it touches.
// Slots act like a tiny buffer cache keyed by (spec, dev, blockno).
// A slot that has been written (dirty) stays until commit/abort;
// a slot only read is freed on brelse.
#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define SHADOW_RESERVE 16 // slots kept free for read-only/transient use

struct shadow {
  struct buf b; // MUST be first: a buf* from here casts to a shadow*
  int spec;     // owning speculation, 0 = free
  int dirty;    // written inside the speculation
  uchar base[BSIZE]; // real block as it was at first touch (conflict check)
};

static struct {
  struct spinlock lock;
  struct shadow s[NSHADOW];
  int ndirty;
  int failed[NSPEC + 1]; // speculation ran out of dirty slots
} sh;

void
shadowinit(void)
{
  initlock(&sh.lock, "shadow");
  for (int i = 0; i < NSHADOW; i++)
    initsleeplock(&sh.s[i].b.lock, "shadowbuf");
}

int
shadow_owns(struct buf *b)
{
  uint64 x = (uint64)b;
  return x >= (uint64)&sh.s[0] && x < (uint64)&sh.s[NSHADOW];
}

// Return a locked private copy of the block for speculation `spec`.
struct buf *
shadow_bread(int spec, uint dev, uint blockno)
{
  struct shadow *s = 0;

  acquire(&sh.lock);
  for (;;) {
    struct shadow *fr = 0;
    for (struct shadow *t = sh.s; t < sh.s + NSHADOW; t++) {
      if (t->spec == spec && t->b.dev == dev && t->b.blockno == blockno) {
        t->b.refcnt++;
        release(&sh.lock);
        acquiresleep(&t->b.lock);
        s = t;
        goto fill;
      }
      if (t->spec == 0 && fr == 0)
        fr = t;
    }
    if (fr) {
      fr->spec = spec;
      fr->dirty = 0;
      fr->b.dev = dev;
      fr->b.blockno = blockno;
      fr->b.refcnt = 1;
      fr->b.valid = 0;
      release(&sh.lock);
      acquiresleep(&fr->b.lock);
      s = fr;
      goto fill;
    }
    // no free slot: wait for one (transient slots are freed on brelse)
    sleep_prepare(&sh);
    release(&sh.lock);
    sleep();
    acquire(&sh.lock);
  }

fill:
  if (!s->b.valid) { // first touch: copy the real block
    struct buf *r = bread_real(dev, blockno);
    memmove(s->b.data, r->data, BSIZE);
    memmove(s->base, r->data, BSIZE);
    brelse(r);
    s->b.valid = 1;
  }
  return &s->b;
}

void
shadow_brelse(struct buf *b)
{
  struct shadow *s = (struct shadow *)b;
  if (!holdingsleep(&b->lock))
    panic("shadow_brelse");
  releasesleep(&b->lock);
  acquire(&sh.lock);
  b->refcnt--;
  if (b->refcnt == 0 && !s->dirty) { // read-only use: drop the copy
    s->spec = 0;
    wakeup(&sh);
  }
  release(&sh.lock);
}

// Caller modified the shadow: keep it. If too many are dirty, the write is
// dropped and the speculation is flagged failed (never touches real disk).
void
shadow_log_write(struct buf *b)
{
  struct shadow *s = (struct shadow *)b;
  acquire(&sh.lock);
  if (!s->dirty) {
    if (sh.ndirty >= NSHADOW - SHADOW_RESERVE) {
      sh.failed[s->spec] = 1;
    } else {
      s->dirty = 1;
      sh.ndirty++;
    }
  }
  release(&sh.lock);
}

int
shadow_failed(int spec)
{
  acquire(&sh.lock);
  int f = sh.failed[spec];
  release(&sh.lock);
  return f;
}

// Drop every shadow of a speculation (abort, or after commit).
void
shadow_free_all(int spec)
{
  acquire(&sh.lock);
  for (struct shadow *t = sh.s; t < sh.s + NSHADOW; t++) {
    if (t->spec == spec) {
      if (t->dirty)
        sh.ndirty--;
      t->dirty = 0;
      t->spec = 0;
      t->b.refcnt = 0;
    }
  }
  sh.failed[spec] = 0;
  wakeup(&sh);
  release(&sh.lock);
}

int
shadow_ndirty(int spec)
{
  int n = 0;
  acquire(&sh.lock);
  for (struct shadow *t = sh.s; t < sh.s + NSHADOW; t++)
    if (t->spec == spec && t->dirty)
      n++;
  release(&sh.lock);
  return n;
}

// 1 if any dirty block was changed on the real disk since first touch.
int
shadow_conflict(int spec)
{
  for (struct shadow *t = sh.s; t < sh.s + NSHADOW; t++) {
    acquire(&sh.lock);
    int mine = (t->spec == spec && t->dirty);
    uint dev = t->b.dev, bn = t->b.blockno;
    release(&sh.lock);
    if (!mine)
      continue;
    struct buf *r = bread_real(dev, bn);
    int diff = memcmp(r->data, t->base, BSIZE) != 0;
    brelse(r);
    if (diff)
      return 1;
  }
  return 0;
}

// Copy every dirty shadow into the real log. Caller is inside begin_op_big.
void
shadow_apply(int spec)
{
  for (struct shadow *t = sh.s; t < sh.s + NSHADOW; t++) {
    acquire(&sh.lock);
    int mine = (t->spec == spec && t->dirty);
    uint dev = t->b.dev, bn = t->b.blockno;
    release(&sh.lock);
    if (!mine)
      continue;
    struct buf *r = bread_real(dev, bn);
    memmove(r->data, t->b.data, BSIZE);
    log_write(r);
    brelse(r);
  }
}
