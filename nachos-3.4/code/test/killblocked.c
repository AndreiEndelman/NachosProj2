/* Kill a process blocked in Join, then clean up its child. */

#include "syscall.h"

static void
killBlockedParent()
{
    if (Kill(1) != 0)
	Exit(11);
    Exit(42);
}

int
main()
{
    SpaceId child = Fork(killBlockedParent);
    if (child < 0)
	Exit(20);
    Join(child);
    Exit(23);
    return 0;
}
