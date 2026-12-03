/*
 * Preload shim used by `make test` to check that memtrail copes with
 * /proc/self/exe being unreadable, as happens when /proc is not mounted.
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>


ssize_t
readlink(const char *path, char *buf, size_t bufsiz)
{
   static ssize_t (*real_readlink)(const char *, char *, size_t);

   if (strcmp(path, "/proc/self/exe") == 0) {
      errno = ENOENT;
      return -1;
   }

   if (!real_readlink) {
      real_readlink = (ssize_t (*)(const char *, char *, size_t))dlsym(RTLD_NEXT, "readlink");
   }
   return real_readlink(path, buf, bufsiz);
}


// vim:set sw=3 ts=3 et:
