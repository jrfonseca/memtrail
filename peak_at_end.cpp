/*
 * Test program whose maximum is reached at the very end, with no free after
 * it, used by `make test`.
 */

#include <stdlib.h>
#include <string.h>


int
main(int argc, char *argv[])
{
   free(malloc(1024));

   // never freed
   void *volatile p = malloc(1024 * 1024);
   memset(p, 0, 1024 * 1024);

   return 0;
}


// vim:set sw=3 ts=3 et:
