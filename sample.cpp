/**************************************************************************
 *
 * Copyright 2011 Jose Fonseca
 * All Rights Reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 **************************************************************************/


#include <assert.h>
#include <limits.h>
#include <errno.h>
#include <stdint.h>
#include <malloc.h>
#include <new>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <stdarg.h>

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "memtrail.h"


static size_t leaked = 0;


// Sizes too large to allocate.  Kept in globals so the compiler cannot see
// the values and warn about or fold the allocations.
size_t huge = SIZE_MAX - 64;
size_t large = PTRDIFF_MAX;


static void
test_dlsym(void)
{
   dlsym(RTLD_NEXT, "printf");
}


static void
test_malloc(void)
{
   void *p;

   // allocate some
   p = malloc(1024);

   // leak some
   malloc(1024);
   leaked += 1024;

   // free some
   free(p);

   // allocate 0 bytes
   p = malloc(0);
   assert(p);
   free(p);

   // free nothing
   free(NULL);

   // size overflow
   errno = 0;
   p = malloc(huge);
   assert(!p);
   assert(errno == ENOMEM);
   p = malloc(large);
   assert(!p);
   p = memalign(4096, huge);
   assert(!p);
}


static void
test_malloc_usable_size(void)
{
   char *p = (char *)malloc(100);
   size_t usable = malloc_usable_size(p);
   assert(usable >= 100);
   // all usable bytes must really be usable
   memset(p, 0xa5, usable);
   free(p);

   assert(malloc_usable_size(NULL) == 0);
}


static void
test_calloc(void)
{
   void *p;

   // allocate some
   p = calloc(2, 1024);

   // leak some
   calloc(2, 1024);
   leaked += 2 * 1024;

   // free some
   free(p);

   // allocate 0 bytes
   p = calloc(0, 1);
   assert(p);
   free(p);
   p = calloc(1, 0);
   assert(p);
   free(p);

   // integer overflow
   errno = 0;
   p = calloc(large, large);
   assert(!p);
   assert(errno == ENOMEM);
   p = calloc(huge, 2);
   assert(!p);
}


static void
test_realloc(void)
{
   void *p;

   // allocate some
   p = realloc(NULL, 1024);

   // grow some
   p = realloc(p, 2048);

   // free some
   p = realloc(p, 0);
   assert(!p);

   // allocate 0 bytes
   p = realloc(NULL, 0);
   assert(p);
   p = realloc(p, 0);
   assert(!p);
}


static void
test_reallocarray(void)
{
   size_t s = 128;
   void *p;

   // allocate some
   p = reallocarray(NULL, 1024, s);

   // grow some
   p = reallocarray(p, 2048, s);

   // free some
   p = reallocarray(p, 0, s);
   assert(!p);

   // allocate 0 bytes
   p = reallocarray(NULL, 0, s);
   assert(p);
   p = reallocarray(p, 0, s);
   assert(!p);

   // integer overflow
   p = reallocarray(p, large, large);
   assert(!p);

   // integer overflow whose truncated product exceeds either factor
   size_t factor = ((size_t)1 << (sizeof (size_t) * 4)) + 1;
   p = reallocarray(NULL, 16, 1);
   assert(p);
   errno = 0;
   void *q = reallocarray(p, factor, factor);
   assert(!q);
   assert(errno == ENOMEM);
   free(p);   // the original must survive the failure
}


static void
test_posix_memalign(void)
{
   void *p;
   void *q;

   // allocate some
   posix_memalign(&p, 16, 1024);
   assert(((size_t)p & 15) == 0);

   // leak some
   posix_memalign(&q, 4096, 1024);
   assert(((size_t)q & 4095) == 0);
   leaked += 1024;

   // free some
   free(p);

   // allocate 0 bytes
   posix_memalign(&p, sizeof (void*), 0);
   assert(p);
   free(p);

   // errors are positive, and leave the pointer untouched
   void *sentinel = &sentinel;
   p = sentinel;
   assert(posix_memalign(&p, 64, huge) == ENOMEM);
   assert(p == sentinel);
   assert(posix_memalign(&p, 0, 16) == EINVAL);
   assert(posix_memalign(&p, 3 * sizeof (void*), 16) == EINVAL);
   assert(posix_memalign(&p, sizeof (void*) / 2, 16) == EINVAL);
   assert(p == sentinel);
}


static void
test_memalign(void)
{
   void *p;
   void *q;

   // allocate some
   p = memalign(16, 1024);
   assert(((size_t)p & 15) == 0);

   // leak some
   q = memalign(4096, 1024);
   assert(((size_t)q & 4095) == 0);
   leaked += 1024;

   // free some
   free(p);

   // allocate 0 bytes
   p = memalign(sizeof (void*), 0);
   assert(p);
   free(p);

   // alignments below malloc's, or zero, behave like malloc
   static const size_t small[] = {0, 1, 2, 4};
   for (size_t alignment : small) {
      p = memalign(alignment, 10);
      assert(p);
      assert(((size_t)p & (sizeof (void*) - 1)) == 0);
      free(p);
   }

   // alignments that are not a power of two are rounded up
   p = memalign(24, 10);
   assert(p);
   assert(((size_t)p & 31) == 0);
   free(p);

   // alignments that cannot be rounded up fail
   errno = 0;
   p = memalign(SIZE_MAX, 10);
   assert(!p);
   assert(errno == EINVAL);
}


static void
test_aligned_alloc(void)
{
   void *p;
   void *q;

   // allocate some
   p = aligned_alloc(16, 1024);
   assert(((size_t)p & 15) == 0);

   // leak some
   q = aligned_alloc(4096, 1024);
   assert(((size_t)q & 4095) == 0);
   leaked += 1024;

   // free some
   free(p);

   // allocate 0 bytes
   p = aligned_alloc(sizeof (void*), 0);
   assert(p);
   free(p);

   // alignments below malloc's behave like malloc
   p = aligned_alloc(2, 10);
   assert(p);
   assert(((size_t)p & (sizeof (void*) - 1)) == 0);
   free(p);

   // zero or non power of two alignments are invalid
   errno = 0;
   p = aligned_alloc(0, 10);
   assert(!p);
   assert(errno == EINVAL);
   errno = 0;
   p = aligned_alloc(24, 10);
   assert(!p);
   assert(errno == EINVAL);
}


static void
test_valloc(void)
{
   void *p = valloc(1);
   assert(((size_t)p & 4095) == 0);
   free(p);

   void *q = pvalloc(1);
   assert(((size_t)q & 4095) == 0);
   free(q);

   // pvalloc allocates whole pages, one for zero
   size_t pagesize = sysconf(_SC_PAGESIZE);
   q = pvalloc(0);
   assert(q);
   assert(malloc_usable_size(q) >= pagesize);
   free(q);

   // rounding up to a page must not overflow
   errno = 0;
   q = pvalloc(huge);
   assert(!q);
   assert(errno == ENOMEM);
}


static void
test_cxx(void)
{
   char *p;
   char *q;

   // allocate some
   p = new char;
   q = new char[512];

   // leak some
   new char;
   new char[512];
   leaked += 1 + 512;

   // free some
   delete p;
   delete [] q;

   // sized delete
   p = new char[16];
   operator delete[](p, 16);
   p = new char;
   operator delete(p, 1);
}


static void
test_cxx_nothrow(void) noexcept
{
   char *p;
   char *q;

   // allocate some
   p = new(std::nothrow) char;
   q = new(std::nothrow) char[512];

   // leak some
   new(std::nothrow) char;
   new(std::nothrow) char[512];
   leaked += 1 + 512;

   // free some with nothrow delete
   operator delete(p, std::nothrow);
   operator delete[](q, std::nothrow);
}


static void
expect_bad_alloc(void *(*allocate)(void))
{
   bool thrown = false;
   try {
      allocate();
   } catch (const std::bad_alloc &) {
      thrown = true;
   }
   assert(thrown);
}


static unsigned new_handler_calls = 0;

static void
test_new_handler(void)
{
   // give up on the second call
   if (++new_handler_calls >= 2) {
      std::set_new_handler(nullptr);
   }
}


static void
test_cxx_bad_alloc(void)
{
   // throwing new must throw rather than return NULL
   expect_bad_alloc([]() { return operator new(huge); });
   expect_bad_alloc([]() { return operator new[](huge); });
   expect_bad_alloc([]() { return operator new(huge, std::align_val_t{64}); });
   expect_bad_alloc([]() { return operator new[](huge, std::align_val_t{64}); });

   // the new handler is called until it is removed
   std::set_new_handler(test_new_handler);
   expect_bad_alloc([]() { return operator new(huge); });
   assert(new_handler_calls == 2);
   assert(std::get_new_handler() == nullptr);

   // nothrow new still returns NULL
   assert(operator new(huge, std::nothrow) == nullptr);
   assert(operator new[](huge, std::align_val_t{64}, std::nothrow) == nullptr);

   // nothrow new calls the new handler too, before returning NULL
   new_handler_calls = 0;
   std::set_new_handler(test_new_handler);
   assert(operator new(huge, std::nothrow) == nullptr);
   assert(new_handler_calls == 2);
   new_handler_calls = 0;
   std::set_new_handler(test_new_handler);
   assert(operator new[](huge, std::align_val_t{64}, std::nothrow) == nullptr);
   assert(new_handler_calls == 2);
}


struct Aligned
{
   int dummy;
}  __attribute__((aligned(64)));


static void
test_cxx_17(void)
{
   // allocate some
   auto p = new Aligned;
   auto q = new Aligned[512];

   // leak some
   new Aligned;
   new Aligned[512];
   leaked += 1 + 512;

   // free some
   delete p;
   delete [] q;

   // sized aligned delete
   p = new Aligned;
   operator delete(p, sizeof *p, std::align_val_t{alignof(Aligned)});
   q = new Aligned[4];
   operator delete[](q, 4 * sizeof *q, std::align_val_t{alignof(Aligned)});
}


static void
test_cxx_17_nothrow(void) noexcept
{
   // allocate some
   auto p = new(std::nothrow) Aligned;
   auto q = new(std::nothrow) Aligned[512];

   // leak some
   new(std::nothrow) Aligned;
   new(std::nothrow) Aligned[512];
   leaked += 1 + 512;

   // free some with nothrow aligned delete
   operator delete(p, std::align_val_t{alignof(Aligned)}, std::nothrow);
   operator delete[](q, std::align_val_t{alignof(Aligned)}, std::nothrow);
}


static void
test_string(void)
{
   char *p;
   int n;

   p = strdup("foo");
   free(p);

   p = NULL;
   n = asprintf(&p, "%u", 12345);
   assert(n == 5);
   assert(strcmp(p, "12345") == 0);
   free(p);

   // empty string must still be NUL terminated
   p = NULL;
   n = asprintf(&p, "%s", "");
   assert(n == 0);
   assert(p && p[0] == 0);
   free(p);
}


static void
test_strndup(void)
{
   // copy a prefix shorter than the string
   char *p = strndup("hello world", 5);
   assert(strcmp(p, "hello") == 0);
   free(p);

   // n exceeds string length — copies whole string
   char s[100] = "hi";
   p = strndup(s, 100);
   assert(strcmp(p, "hi") == 0);
   free(p);

   // leak some
   strndup("leak", 4);
   leaked += 5;   // len(4) + NUL(1)
}


static int
do_vasprintf(char **strp, const char *fmt, ...)
{
   va_list ap;
   va_start(ap, fmt);
   int n = vasprintf(strp, fmt, ap);
   va_end(ap);
   return n;
}

static void
test_vasprintf(void)
{
   char *p = NULL;
   int n;

   n = do_vasprintf(&p, "%s", "hello");
   assert(n == 5);
   assert(strcmp(p, "hello") == 0);
   free(p);

   // leak some
   p = NULL;
   do_vasprintf(&p, "%s", "x");
   leaked += 2;   // len(1) + NUL(1)
}


typedef void *(*plugin_function)(void);

static void
plugin_call(void *handle, const char *name)
{
   plugin_function function = (plugin_function)dlsym(handle, name);
   assert(function);
   function();
}


static void
test_dlclose(void)
{
   // leak from plugin a, then unload it
   void *a = dlopen("./libplugin_a.so", RTLD_NOW);
   assert(a);
   plugin_call(a, "plugin_a_leak");
   leaked += 4096;
   dlclose(a);

   // plugin b, with the same layout, is likely loaded where plugin a was
   void *b = dlopen("./libplugin_b.so", RTLD_NOW);
   assert(b);
   plugin_call(b, "plugin_b_leak");
   leaked += 4096;

   // with plugin b in its place, plugin a is likely reloaded elsewhere
   a = dlopen("./libplugin_a.so", RTLD_NOW);
   assert(a);
   plugin_call(a, "plugin_a_leak_again");
   leaked += 4096;

   dlclose(a);
   dlclose(b);
}


static void
test_long_module_name(void)
{
   // A module name near PATH_MAX makes the record introducing it larger
   // than PIPE_BUF.
   char path[PATH_MAX];
   const char *name = "libplugin_a.so";
   size_t padding = (sizeof path - strlen(name) - 1) / 2;
   for (size_t i = 0; i < padding; ++i) {
      memcpy(path + 2 * i, "./", 2);
   }
   strcpy(path + 2 * padding, name);

   void *a = dlopen(path, RTLD_NOW);
   assert(a);
   plugin_call(a, "plugin_a_leak");
   leaked += 4096;
   dlclose(a);
}


static void *fork_child_leaked;

static void
fork_child_leak(void)
{
   fork_child_leaked = malloc(4096);
}


static void
test_fork(void)
{
   // a pending allocation of the parent, which the child must not write again
   malloc(1024);
   leaked += 1024;

   pid_t pid = fork();
   assert(pid >= 0);
   if (pid == 0) {
      // only the parent is traced, so this must not be reported
      fork_child_leak();
      memtrail_snapshot();
      _exit(0);
   }

   int status;
   pid_t ret = waitpid(pid, &status, 0);
   assert(ret == pid);
   assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}


// Whether our parent process has the same file open, i.e., we inherited it,
// as happens with pipes leaked to us by make or a CI runner.
static bool
open_in_parent(const struct stat *st)
{
   char dirname[64];
   snprintf(dirname, sizeof dirname, "/proc/%d/fd", (int)getppid());
   DIR *dir = opendir(dirname);
   if (!dir) {
      return false;
   }
   bool found = false;
   while (struct dirent *entry = readdir(dir)) {
      char path[PATH_MAX];
      struct stat parent_st;
      snprintf(path, sizeof path, "%s/%s", dirname, entry->d_name);
      if (stat(path, &parent_st) == 0 &&
          parent_st.st_dev == st->st_dev &&
          parent_st.st_ino == st->st_ino) {
         found = true;
         break;
      }
   }
   closedir(dir);
   return found;
}


static void
test_subprocess(void)
{
   const char *ld_preload = getenv("LD_PRELOAD");
   assert(ld_preload == NULL || strstr(ld_preload, "memtrail.so") == NULL);

   // memtrail's pipe to gzip must not be inherited by child processes,
   // otherwise gzip only sees EOF once they all exit.  Pipes we inherited
   // ourselves are none of memtrail's business.
   if (dlsym(RTLD_DEFAULT, "memtrail_snapshot")) {
      for (int fd = STDERR_FILENO + 1; fd < 1024; ++fd) {
         int flags = fcntl(fd, F_GETFD);
         struct stat st;
         if (flags >= 0 && fstat(fd, &st) == 0 && S_ISFIFO(st.st_mode) &&
             !open_in_parent(&st)) {
            assert(flags & FD_CLOEXEC);
         }
      }
   }

   system("env | grep LD_PRELOAD");
}


static void
test_snapshot(void)
{
   memtrail_snapshot();
   malloc(64);
   leaked += 64;
   memtrail_snapshot();
}


class TestGlobal
{
public:
   void *p;

   TestGlobal() {
      malloc(512);
      leaked += 512;

      p = malloc(256);
   }

   ~TestGlobal() {
      free(p);

      malloc(64);
      leaked += 64;

      printf("Should leak %zu bytes...\n", leaked);
   }
};

static TestGlobal test_global;


static void
test_atexit(void)
{
   malloc(32);
   leaked += 32;
}


int
main(int argc, char *argv[])
{
   test_dlsym();
   test_malloc();
   test_malloc_usable_size();
   test_calloc();
   test_realloc();
   test_reallocarray();
   test_posix_memalign();
   test_memalign();
   test_aligned_alloc();
   test_valloc();
   test_cxx();
   test_cxx_nothrow();
   test_cxx_bad_alloc();
   test_cxx_17();
   test_cxx_17_nothrow();
   test_string();
   test_strndup();
   test_vasprintf();
   test_dlclose();
   test_long_module_name();
   test_fork();
   test_subprocess();
   test_snapshot();

   atexit(test_atexit);

   return 0;
}


// vim:set sw=3 ts=3 et:
