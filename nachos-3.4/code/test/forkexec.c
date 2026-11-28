/* forkexec.c
 *	Child execs halt while the parent keeps yielding.
 *	    ./nachos -x ../test/forkexec
 */

#include "syscall.h"

void child()
{
    Exec("../test/halt");
}

int main()
{
    Fork(child);
    while (1)
        Yield();
}
