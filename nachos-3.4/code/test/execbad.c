/* execbad.c
 *	Every Exec here should fail with -1 and leave us running.
 *	Exits with the last return value.
 *	    ./nachos -x ../test/execbad
 */

#include "syscall.h"

int main()
{
    int r;

    r = Exec("../test/nosuchfile");
    if (r == -1)
        r = Exec("../test/halt.c");          /* exists but isn't NOFF */
    if (r == -1)
        r = Exec((char *) 0x7ffffff0);       /* pointer outside our memory */
    if (r == -1)
        r = Exec("../test/matmult");         /* needs more than 32 pages */
    Exit(r);
}
