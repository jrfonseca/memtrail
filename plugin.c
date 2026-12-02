/*
 * Library loaded and unloaded by sample.cpp, built twice under different
 * names (libplugin_a.so and libplugin_b.so) with an identical layout.
 */

#include <stdlib.h>


#define CONCAT_(a, b) a##b
#define CONCAT(a, b) CONCAT_(a, b)
#define FUNCTION(name) CONCAT(PREFIX, name)


void *
FUNCTION(leak)(void)
{
   return malloc(4096);
}


void *
FUNCTION(leak_again)(void)
{
   return malloc(4096);
}


// vim:set sw=3 ts=3 et:
