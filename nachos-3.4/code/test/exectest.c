/* exectest.c
 *	Exec halt. If it works, halt's code runs and shuts Nachos down.
 *	    ./nachos -x ../test/exectest
 */

#include "syscall.h"

int main()
{
    Exec("../test/halt");
    Exit(-1);    /* only get here if Exec failed */
}
