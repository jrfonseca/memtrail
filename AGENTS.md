# AGENTS.md

This file provides guidance to coding agents working with code in this repository.

## Build

```bash
make
```

This builds `libmemtrail.so` (the preload library). The build automatically uses the bundled `libunwind` git submodule (in `libunwind/`) if present, otherwise falls back to the system's libunwind via `pkg-config`.

To rebuild with code coverage instrumentation and run the tests, producing `coverage.html`:

```bash
make coverage
```

## Run tests

```bash
make test
```

This checks the library's exports, then runs `tests/Makefile` from `tests/`: the `test_memtrail.py` unit tests, several regression recordings, and a recording of `./sample` that runs the `memtrail dump` and `memtrail report` commands with all report modes, and generates `.json` and `.dot` output files.

For debugging the library itself (runs sample under gdb):

```bash
make test-debug
```

For benchmarking and profiling:

```bash
make bench
make profile
```

## Architecture

The project has two main components:

**`memtrail.cpp` → `libmemtrail.so`** — A C++ shared library loaded via `LD_PRELOAD`. It intercepts all allocation functions (`malloc`, `free`, `calloc`, `realloc`, `reallocarray`, `memalign`, `posix_memalign`, `aligned_alloc`, `valloc`, `pvalloc`, `strdup`, `strndup`, `vasprintf`, `asprintf`, `malloc_usable_size`, and all C++ `new`/`delete` operators, including sized and aligned ones), plus `dlclose`, to flush pending events and forget the unloaded library's addresses. Each allocation is tracked by prepending a `header_t` struct to the real allocation. Callstacks are captured with libunwind (not glibc `backtrace`, which calls malloc) and written in binary to `memtrail.data` (gzip-compressed via a forked `gzip` process). A custom `_dladdr()` replaces `dladdr()` to avoid a deadlock when `dlopen` is running concurrently.

Key data structures in `memtrail.cpp`:
- `header_t` — prepended to every allocation, holds size, callstack frames, and list linkage
- `hdr_list` — doubly-linked list of pending (not-yet-flushed) allocations, using `list.h` macros
- `symbols[]` / `modules[]` — fixed-size hash table mapping addresses to their module, to avoid repeated `_dladdr` calls
- `PipeBuf` — buffers writes up to `PIPE_BUF` bytes before writing atomically to the pipe fd

The library's `on_start` constructor unsets `LD_PRELOAD` immediately so executed programs are not traced, and `pthread_atfork` handlers stop recording in forked children. The `on_exit` destructor prints final maximum and leaked byte counts to stderr.

**`memtrail` (Python script)** — Driver for recording and reporting. Subcommands:
- `record` — sets `LD_PRELOAD` and runs the target program, producing `memtrail.data`
- `dump` — reads and prints the raw binary log
- `report` — parses `memtrail.data`, resolves symbols via persistent `addr2line` subprocesses, and outputs text trees and/or JSON profiles (compatible with `gprof2dot`)

The binary format in `memtrail.data`: one byte pointer-size header, then records of `(ptr, ssize)`. A positive `ssize` means allocation (followed by a frame count and per-frame `(addr, offset, moduleNo)` data, where a module's first appearance is followed by its path's length and the path); negative means free; `ssize == 0` is a snapshot marker.

**`memtrail.h`** — Header for instrumented applications wanting to call `memtrail_snapshot()`. It uses `dlsym` to lazily resolve the function at first call, so including it is safe even when not running under memtrail.

**`list.h`** — Linux kernel-style intrusive doubly-linked list macros.

**`tests/`** — `sample.cpp` (test/demo program exercising all intercepted allocation paths, with regression checks), `benchmark.cpp` (for `make bench`/`make profile`), helper programs and preload/plugin libraries, the `test_memtrail.py` unit tests for the script, and `tests/Makefile`, which runs them from there, so traces and reports are written there.

## Verbosity

Compile with `-DVERBOSITY=1` or `-DVERBOSITY=2` (via `make clean && make VERBOSITY=1`, as changing it alone doesn't rebuild the library) to enable per-allocation stderr logging from the library.
