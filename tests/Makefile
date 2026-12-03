# Tests and benchmarks, run from this directory, so that the traces and
# reports they write stay here.  Normally run through `make test` in the parent directory.

COVERAGE ?= 0

CXX ?= g++
PYTHON ?= python3

MEMTRAIL = $(PYTHON) $(abspath ../memtrail)
LIBMEMTRAIL = $(abspath ../libmemtrail.so)
GPROF2DOT = $(abspath ../gprof2dot.py)

all: sample peak_at_end readlink_fail.so exit_alloc.so benchmark

# Built by the parent directory's Makefile
../libmemtrail.so ../gprof2dot.py:
	$(MAKE) -C .. $(notdir $@)

%: %.cpp
	$(CXX) -O0 -g2 -Wno-unused-result -I.. -o $@ $< -ldl

sample: sample.cpp ../memtrail.h libplugin_a.so libplugin_b.so

libplugin_a.so libplugin_b.so: libplugin_%.so: plugin.c
	$(CC) -O0 -g2 -Wall -shared -fPIC -DPREFIX=plugin_$*_ -o $@ $<

readlink_fail.so: readlink_fail.c
	$(CC) -O2 -Wall -shared -fPIC -o $@ $< -ldl

exit_alloc.so: exit_alloc.c
	$(CC) -O0 -g2 -Wall -shared -fPIC -o $@ $<

# Run a command under memtrail record, keeping its output in memtrail.record.out.
define record
	$(MEMTRAIL) record $(1) > memtrail.record.out 2>&1; status=$$?; cat memtrail.record.out; exit $$status
endef

# Check the report's maximum matches the one the library printed at exit.
# Skipped with coverage, as the gcov runtime allocates while writing its data
# at exit, after the library printed it, and those allocations are recorded.
ifeq ($(COVERAGE),1)
define check_maximum
	@echo "skipping the maximum check with coverage"
endef
else
define check_maximum
	test "$$(sed -n 's/^memtrail: maximum \([0-9]*\) bytes$$/\1/p' memtrail.record.out)" = \
	     "$$($(MEMTRAIL) report --show-maximum | sed -n 's/^maximum: \([0-9,]*\)B$$/\1/p' | tr -d ,)"
endef
endif

test: ../libmemtrail.so ../gprof2dot.py all
	$(PYTHON) -m unittest test_memtrail
	# check a maximum reached after the last free is reported
	$(call record,./peak_at_end)
	$(call check_maximum)
	# check the main program is still symbolized when /proc/self/exe is unreadable
	$(RM) memtrail.data
	LD_PRELOAD="$(LIBMEMTRAIL) $(abspath readlink_fail.so)" ./sample > /dev/null
	$(MEMTRAIL) dump | grep -cw test_malloc
	# check allocations made after memtrail's destructor are still recorded
	$(RM) memtrail.data
	LD_PRELOAD="$(LIBMEMTRAIL) $(abspath exit_alloc.so)" ./sample > /dev/null
	$(MEMTRAIL) report --show-leaks | grep -cw exit_leak
	$(RM) memtrail.data $(wildcard memtrail.*.json) $(wildcard memtrail.*.dot)
	$(call record,./sample)
	$(MEMTRAIL) dump
	$(MEMTRAIL) report --show-snapshots --show-snapshot-deltas --show-cumulative-snapshot-delta --show-maximum --show-leaks --output-graphs
	# check leaks from unloaded libraries are attributed to the right functions
	$(MEMTRAIL) report --show-leaks > memtrail.leaked.out
	$(foreach FUNCTION, plugin_a_leak plugin_b_leak plugin_a_leak_again, grep -qw $(FUNCTION) memtrail.leaked.out &&) true
	# check forked children are not traced
	! grep -qw fork_child_leak memtrail.leaked.out
	# check libraries loaded through relative paths are found from elsewhere
	$(RM) -r test-cwd && mkdir test-cwd && cp memtrail.data test-cwd/
	cd test-cwd && $(MEMTRAIL) report --show-leaks | grep -cw plugin_a_leak
	$(RM) -r test-cwd
	$(call check_maximum)
	$(foreach LABEL, snapshot-0 snapshot-1 snapshot-1-delta maximum leaked, $(GPROF2DOT) -f json memtrail.$(LABEL).json > memtrail.$(LABEL).dot ;)

test-debug: ../libmemtrail.so sample
	$(RM) memtrail.data $(wildcard memtrail.*.json) $(wildcard memtrail.*.dot)
	$(MEMTRAIL) record --debug ./sample

bench: ../libmemtrail.so benchmark
	$(RM) memtrail.data
	$(MEMTRAIL) record ./benchmark
	time -p $(MEMTRAIL) report --show-maximum

profile: ../libmemtrail.so ../gprof2dot.py benchmark
	$(MEMTRAIL) record ./benchmark
	$(PYTHON) -m cProfile -o memtrail.pstats -- $(abspath ../memtrail) report --show-maximum
	$(GPROF2DOT) -f pstats memtrail.pstats > memtrail.dot

clean:
	$(RM) sample peak_at_end benchmark libplugin_a.so libplugin_b.so readlink_fail.so exit_alloc.so
	$(RM) -r test-cwd __pycache__
	$(RM) memtrail.data memtrail.*.json memtrail.*.dot memtrail.*.out memtrail.dot memtrail.pstats

.PHONY: all test test-debug bench profile clean
