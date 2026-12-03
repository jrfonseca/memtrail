# memtrail

> [!IMPORTANT]
> This project is no longer maintained, and the repository is archived.  For
> memory profiling and leak detection on Linux, consider
> [heaptrack](https://github.com/KDE/heaptrack) instead, which is more capable
> for most uses: see the [comparison below](#comparison-with-heaptrack).

## About

**memtrail** is a `LD_PRELOAD` based memory profiler and leak detector for Linux.

There are already many other open-source memory debugging/profiling tools for
Linux, several of which are listed on the [Links section below](#links), and
the most powerful arguably being Valgrind.  However, I needed a tool that could
quantify leaks and identify memory hogs, for long-running and CPU intensive
workloads, which simply run too slow under Valgrind's dynamic binary
instrumentation, hence this project.

[![build](https://github.com/jrfonseca/memtrail/actions/workflows/build.yml/badge.svg)](https://github.com/jrfonseca/memtrail/actions/workflows/build.yml)

### Features

- Low runtime overhead
- Will immediately output maximum memory allocated and total leaked memory at
  the end of program execution.
- Text trees show callstacks for memory consumption or leaks
- Can produce graphs showing flow of memory consumption or leaks

## Requirements

- Linux
- A C/C++ compiler (GCC or Clang)
- Python 3
- gzip
- binutils' addr2line
- file
- [libunwind](http://www.nongnu.org/libunwind/) (bundled as a git submodule,
  which requires autoconf, automake and libtool to build)
- [gprof2dot](https://github.com/jrfonseca/gprof2dot) for graph output

## Build

libunwind is bundled as a git submodule, so either clone with

```sh
git clone --recursive https://github.com/jrfonseca/memtrail.git
```

or fetch it in an existing checkout with

```sh
git submodule update --init
```

and then build with

```sh
make
```

The build uses the bundled libunwind whenever the `libunwind` directory exists.
To build against the system's libunwind instead (e.g. the `libunwind-dev`
package, found through `pkg-config`), remove the empty `libunwind` directory
that a non-recursive clone leaves behind.

## Test

```sh
make test
```

records and reports the bundled `sample` program, which exercises all the
intercepted allocation functions, and fails if any of its checks do.  To also
measure code coverage of the library (written to `coverage.html`, which
requires [gcovr](https://gcovr.com/)), run

```sh
make COVERAGE=1 test
```

## Usage

Run the application you want to debug as

```sh
memtrail record /path/to/application [args...]
```

and it will generate a record `memtrail.data` in the current
directory.

Only that process is traced: neither the programs it executes nor the child
processes it forks are.

To keep the system from slowing to a halt by swapping, the program is stopped
(with exit status 1 and a `memtrail: warning: out of memory` message) once it
has allocated half of the physical memory.

View results with

```sh
memtrail report --show-maximum --output-graphs
```

It will produce something like

```text
maximum: 8,960B
  -> 45.71% (4,096B, 2x): calloc
  | -> 45.71% (4,096B, 2x): test_calloc() [sample.cpp:82]
  |   -> 45.71% (4,096B, 2x): main [sample.cpp:242]
  |     -> 45.71% (4,096B, 2x): __libc_start_call_main [sysdeps/nptl/libc_start_call_main.h:58]
  |       -> 45.71% (4,096B, 2x): call_init [csu/libc-start.c:128]
  |         -> 45.71% (4,096B, 2x): _start
  |
  -> 31.43% (2,816B, 4x): malloc
  | -> 11.43% (1,024B, 1x): test_malloc() [sample.cpp:57]
  | | -> 11.43% (1,024B, 1x): main [sample.cpp:241]
  | |   -> 11.43% (1,024B, 1x): __libc_start_call_main [sysdeps/nptl/libc_start_call_main.h:58]
  | |     -> 11.43% (1,024B, 1x): call_init [csu/libc-start.c:128]
  | |       -> 11.43% (1,024B, 1x): _start
  | |
  | -> 11.43% (1,024B, 1x): test_realloc() [sample.cpp:103]
  | | -> 11.43% (1,024B, 1x): main [sample.cpp:243]
  | |   -> 11.43% (1,024B, 1x): __libc_start_call_main [sysdeps/nptl/libc_start_call_main.h:58]
  | |     -> 11.43% (1,024B, 1x): call_init [csu/libc-start.c:128]
  | |       -> 11.43% (1,024B, 1x): _start
  | |
  | -> 8.57% (768B, 2x): TestGlobal::TestGlobal() [sample.cpp:212]
  |   -> 8.57% (768B, 2x): __static_initialization_and_destruction_0(int, int) [sample.cpp:225]
  |     -> 8.57% (768B, 2x): _GLOBAL__sub_I_leaked [sample.cpp:252]
  |       -> 8.57% (768B, 2x): call_init [csu/libc-start.c:144]
  |         -> 8.57% (768B, 2x): _start
  |
  -> 22.86% (2,048B, 1x): realloc
    -> 22.86% (2,048B, 1x): test_realloc() [sample.cpp:106]
      -> 22.86% (2,048B, 1x): main [sample.cpp:243]
        -> 22.86% (2,048B, 1x): __libc_start_call_main [sysdeps/nptl/libc_start_call_main.h:58]
          -> 22.86% (2,048B, 1x): call_init [csu/libc-start.c:128]
            -> 22.86% (2,048B, 1x): _start
memtrail.maximum.json written
```

With `--output-graphs` it also writes a JSON profile for each report, from
which you can then use `gprof2dot.py` to obtain graphs highlighting memory
leaks or consumption:

```sh
gprof2dot.py -f json memtrail.maximum.json | dot -Tpng -o memtrail.maximum.png
```

![Sample](sample.png)

It is also possible to trigger memtrail to take snapshots at specific points by
calling `memtrail_snapshot` from your code:

```c
#include "memtrail.h"

...

   memtrail_snapshot();
```

## Links

Memory debugging:

- [Valgrind's Memcheck](https://valgrind.org/docs/manual/mc-manual.html)
- [bcc memleak](https://github.com/iovisor/bcc)
- [Google Sanitizers](https://github.com/google/sanitizers)
- [duma](http://duma.sourceforge.net/)
- [LeakTracer](https://andreasen.org/LeakTracer/)
- [glibc mtrace](https://www.gnu.org/software/libc/manual/html_node/Allocation-Debugging.html)
- [Hans-Boehm garbage collector](https://www.hboehm.info/gc/leak.html)
- [failmalloc](http://www.nongnu.org/failmalloc/)
- [dmalloc](https://dmalloc.com/)

Memory profiling:

- [Valgrind's Massif](https://valgrind.org/docs/manual/ms-manual.html)
- [Memory Frame Graphs](https://www.brendangregg.com/FlameGraphs/memoryflamegraphs.html)
- [Heaptrack](https://github.com/KDE/heaptrack)
- [Google Performance Tools' HEAPPROFILE](https://github.com/gperftools/gperftools)
- [MemProf](http://www.secretlabs.de/projects/memprof/)

Further links:

- [cpp links](https://github.com/MattPD/cpplinks/blob/master/performance.tools.md#memory)

## Comparison with heaptrack

[Heaptrack](https://github.com/KDE/heaptrack) is the closest alternative, and
for most memory investigations the more capable tool.

memtrail's advantages:

- Snapshots placed in code: call `memtrail_snapshot()` at points of interest
  and get a report for each snapshot, and the difference between them.
- Small traces for long-running programs whose allocations come and go:
  allocations freed before the next peak are never written to the trace.
- Few dependencies, and plain text and JSON (gprof2dot) output that is easy to
  diff, grep, or check in CI.
- A built-in memory limit, so that a runaway leak doesn't make the system swap.

heaptrack's advantages:

- Can attach to an already running process.
- A GUI with flame graphs, top-down and bottom-up views, and memory
  consumption over time.
- Reports temporary allocations and allocation counts, which memtrail
  deliberately doesn't record.
- Lower overhead, and much faster analysis, in most cases.
- More widely used and actively maintained.

### memtrail-style call trees from heaptrack

`heaptrack_print` doesn't print call trees like `memtrail report` does, but
its flame graph output has the data to build one.  Save this script as
`heaptrack_tree.py`:

```python
import sys

tree = {}  # frame -> [bytes, children]
total = 0
for line in sys.stdin:
    stack, _, cost = line.rpartition(' ')
    cost = int(cost)
    total += cost
    children = tree
    for frame in reversed(stack.split(';')[:-1]):  # allocation site first
        node = children.setdefault(frame, [0, {}])
        node[0] += cost
        children = node[1]

def show(children, indent):
    for frame, (cost, grandchildren) in sorted(children.items(), key=lambda item: -item[1][0]):
        if cost * 100 >= total:  # skip branches below 1%
            print(f'{indent}-> {cost * 100 / total:.2f}% ({cost:,}B): {frame}')
            show(grandchildren, indent + '  ')

print(f'{total:,}B')
show(tree, '')
```

Then record the program, export the leaked bytes of each call stack, and
print the tree, allocation sites first:

```
heaptrack -o heaptrack.out ./program
heaptrack_print -f heaptrack.out.zst -p 0 -a 0 -T 0 \
    --flamegraph-cost-type leaked -F leaked.stacks
python3 heaptrack_tree.py < leaked.stacks
```

For the sample (built with `-DNDEBUG`, since some of its checks only hold
under memtrail, and without `test_long_module_name`, see below), that prints
something like

```
354,252B
-> 74.00% (262,144B): test_reallocarray (sample.cpp)
  -> 74.00% (262,144B): main (sample.cpp)
-> 18.54% (65,664B): operator new(unsigned long, std::align_val_t)
  -> 9.27% (32,832B): test_cxx_17 (sample.cpp)
    -> 9.27% (32,832B): main (sample.cpp)
  -> 9.25% (32,768B): operator new[](unsigned long, std::align_val_t, std::nothrow_t const&)
    -> 9.25% (32,768B): test_cxx_17_nothrow (sample.cpp)
      -> 9.25% (32,768B): main (sample.cpp)
-> 2.31% (8,192B): plugin_a_leak (plugin.c)
  -> 2.31% (8,192B): plugin_call (sample.cpp)
    -> 2.31% (8,192B): test_dlclose (sample.cpp)
      -> 2.31% (8,192B): main (sample.cpp)
...
```

Use `--flamegraph-cost-type peak` instead for the equivalent of
`--show-maximum`.  Some caveats, as of heaptrack 1.5:

- The stacks have file names, but no line numbers.  `heaptrack_print -l 1`
  has line numbers, but lists each stack separately instead of as a tree.
- The massif export (`heaptrack_print -M`), whose format memtrail's text trees
  follow, writes trees without branches and the header last, so `ms_print`
  rejects it.
- The `test_reallocarray` leak above is wrong: heaptrack misses the
  `reallocarray(p, 0, size)` that frees it.
- heaptrack aborts on `dlopen` of a library whose path is close to `PATH_MAX`
  long, as in the sample's `test_long_module_name`.
