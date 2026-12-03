/*
 * Preload shim used by `make test` to check that allocations made after
 * memtrail's destructor ran are still recorded.  Preloaded after memtrail,
 * its destructor runs after memtrail's.
 */

#include <stdlib.h>


void *exit_leaked;


__attribute__ ((noinline)) void
exit_leak(void)
{
   exit_leaked = malloc(8192);
}


__attribute__ ((destructor))
static void
on_unload(void)
{
   exit_leak();
}


// vim:set sw=3 ts=3 et:
