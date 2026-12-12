// Q5 Part 3: commit, abort, conflict rule = ABORT ON CONFLICT.
#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "riscv.h"
#include "proc.h"
#include "defs.h"

#define SPEC_MAXBLOCKS 90 // max dirty blocks one speculation may commit

// Returns 0 on success, -1 if the speculation cannot commit
// (shadow slots were exhausted, too many blocks, or a conflict).
// On -1 the caller aborts, so nothing is ever half-applied.
int
spec_commit(int id)
{
  if (shadow_failed(id))
    return -1;
  if (shadow_ndirty(id) > SPEC_MAXBLOCKS)
    return -1;

  begin_op_big(); // exclusive: no other FS op can run until end_op()
  if (shadow_conflict(id)) {
    end_op(); // nothing logged, commits an empty transaction
    return -1;
  }
  shadow_apply(id);
  end_op(); // <-- the commit point (write_head inside); durable here

  shadow_free_all(id);
  iinvalidate_all();
  return 0;
}

void
spec_abort(int id)
{
  spec_discard_output(id); // Part 4
  shadow_free_all(id);
  iinvalidate_all(); // drop cached inodes modified inside the speculation
}
