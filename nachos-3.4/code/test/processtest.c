/* Exercise Yield, Exit, Join, and Kill. */

#include "syscall.h"

static void exitChild()
{
    Yield();
    Exit(42);
}

static void yieldForever()
{
    for (;;)
	Yield();
}

int
main()
{
    SpaceId child = Fork(exitChild);
    if (child < 0)
	Exit(90);

    Yield();
    Yield();
    if (Join(child) != 42)
	Exit(91);
    if (Join(child) != -1)
	Exit(92);
    if (Join(31) != -1)
	Exit(93);

    child = Fork(yieldForever);
    if (child < 0)
	Exit(94);
    Yield();
    if (Kill(child) != 0)
	Exit(95);
    if (Join(child) != -1)
	Exit(96);
    if (Kill(31) != -1)
	Exit(97);

    Exit(0);
    return 0;
}
