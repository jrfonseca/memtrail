VERBOSITY ?= 0
COVERAGE ?= 0

CXX ?= g++
CXXFLAGS = -Wall -fno-omit-frame-pointer -fvisibility=hidden -std=gnu++17 $(UNWIND_INCLUDES) -DVERBOSITY=$(VERBOSITY)
ifeq ($(COVERAGE),1)
	CXXFLAGS += --coverage
endif

PYTHON ?= python3

all: libmemtrail.so sample benchmark

libmemtrail.so: memtrail.cpp memtrail.version

ifeq ($(shell test -d libunwind && echo true),true)

$(info info: using local libunwind)

libunwind/configure: libunwind/configure.ac
	autoreconf -i libunwind

libunwind/Makefile: libunwind/configure
	cd libunwind && ./configure --disable-cxx-exceptions --disable-debug-frame --disable-block-signals --disable-shared --enable-static --with-pic --prefix=$(abspath local)

local/lib/pkgconfig/libunwind.pc: libunwind/Makefile
	$(MAKE) -C libunwind install

libmemtrail.so: local/lib/pkgconfig/libunwind.pc

export PKG_CONFIG_PATH := $(abspath local)/lib/pkgconfig:$(PKG_CONFIG_PATH)

else

$(info info: using system's libunwind)

endif

libmemtrail.so: Makefile
	pkg-config --cflags --libs --static libunwind
	$(CXX) -O2 -g2 $(CXXFLAGS) -shared -fPIC -Wl,--version-script,memtrail.version -o $@ memtrail.cpp $$(pkg-config --cflags --libs --static libunwind) -ldl

%: %.cpp
	$(CXX) -O0 -g2 -Wno-unused-result -o $@ $< -ldl

gprof2dot.py:
	wget --quiet --timestamping https://raw.githubusercontent.com/jrfonseca/gprof2dot/main/gprof2dot.py
	chmod +x gprof2dot.py

sample: sample.cpp memtrail.h libplugin_a.so libplugin_b.so

libplugin_a.so libplugin_b.so: libplugin_%.so: plugin.c
	$(CC) -O0 -g2 -Wall -shared -fPIC -DPREFIX=plugin_$*_ -o $@ $<

readlink_fail.so: readlink_fail.c
	$(CC) -O2 -Wall -shared -fPIC -o $@ $< -ldl

exit_alloc.so: exit_alloc.c
	$(CC) -O0 -g2 -Wall -shared -fPIC -o $@ $<

# Run a command under memtrail record, keeping its output in memtrail.record.out.
define record
	$(PYTHON) memtrail record $(1) > memtrail.record.out 2>&1; status=$$?; cat memtrail.record.out; exit $$status
endef

# Check the report's maximum matches the one the library printed at exit.
define check_maximum
	test "$$(sed -n 's/^memtrail: maximum \([0-9]*\) bytes$$/\1/p' memtrail.record.out)" = \
	     "$$($(PYTHON) memtrail report --show-maximum | sed -n 's/^maximum: \([0-9,]*\)B$$/\1/p' | tr -d ,)"
endef

test: libmemtrail.so sample peak_at_end gprof2dot.py readlink_fail.so exit_alloc.so
	$(PYTHON) -m unittest test_memtrail
	$(CXX) $(CXXFLAGS) -DNDEBUG -fsyntax-only memtrail.cpp $$(pkg-config --cflags libunwind)
	# check every symbol the version script exports is defined (_init and
	# _fini are reached through the dynamic section rather than exported)
	for SYMBOL in $$(sed -n 's/^ *\([A-Za-z_][A-Za-z0-9_]*\);$$/\1/p' memtrail.version | grep -vx '_init\|_fini'); do \
		nm -D --defined-only libmemtrail.so | awk '{print $$3}' | grep -qx $$SYMBOL || { echo "$$SYMBOL: not defined"; exit 1; }; \
	done
	# check a maximum reached after the last free is reported
	$(call record,./peak_at_end)
	$(call check_maximum)
	# check the main program is still symbolized when /proc/self/exe is unreadable
	$(RM) memtrail.data
	LD_PRELOAD="$(abspath libmemtrail.so) $(abspath readlink_fail.so)" ./sample > /dev/null
	$(PYTHON) memtrail dump | grep -cw test_malloc
	# check allocations made after memtrail's destructor are still recorded
	$(RM) memtrail.data
	LD_PRELOAD="$(abspath libmemtrail.so) $(abspath exit_alloc.so)" ./sample > /dev/null
	$(PYTHON) memtrail report --show-leaks | grep -cw exit_leak
	$(RM) memtrail.data $(wildcard memtrail.*.json) $(wildcard memtrail.*.dot)
ifeq ($(COVERAGE),1)
	$(RM) *.gcda
endif
	$(call record,./sample)
ifeq ($(COVERAGE),1)
	$(PYTHON) -m gcovr --exclude-unreachable-branches --exclude-throw-branches --object-directory . --html-details coverage.html
endif
	$(PYTHON) memtrail dump
	$(PYTHON) memtrail report --show-snapshots --show-snapshot-deltas --show-cumulative-snapshot-delta --show-maximum --show-leaks --output-graphs
	# check leaks from unloaded libraries are attributed to the right functions
	$(PYTHON) memtrail report --show-leaks > memtrail.leaked.out
	$(foreach FUNCTION, plugin_a_leak plugin_b_leak plugin_a_leak_again, grep -qw $(FUNCTION) memtrail.leaked.out &&) true
	# check forked children are not traced
	! grep -qw fork_child_leak memtrail.leaked.out
	# check libraries loaded through relative paths are found from elsewhere
	$(RM) -r test-cwd && mkdir test-cwd && cp memtrail.data test-cwd/
	cd test-cwd && $(PYTHON) ../memtrail report --show-leaks | grep -cw plugin_a_leak
	$(RM) -r test-cwd
	$(call check_maximum)
	$(foreach LABEL, snapshot-0 snapshot-1 snapshot-1-delta maximum leaked, ./gprof2dot.py -f json memtrail.$(LABEL).json > memtrail.$(LABEL).dot ;)

test-debug: libmemtrail.so sample
	$(RM) memtrail.data $(wildcard memtrail.*.json) $(wildcard memtrail.*.dot)
	$(PYTHON) memtrail record --debug ./sample

bench: libmemtrail.so benchmark
	$(RM) memtrail.data
	$(PYTHON) memtrail record ./benchmark
	time -p $(PYTHON) memtrail report --show-maximum

profile: benchmark gprof2dot.py
	$(PYTHON) memtrail record ./benchmark
	$(PYTHON) -m cProfile -o memtrail.pstats -- memtrail report --show-maximum
	./gprof2dot.py -f pstats memtrail.pstats > memtrail.dot

clean:
	$(RM) libmemtrail.so readlink_fail.so exit_alloc.so libplugin_a.so libplugin_b.so gprof2dot.py sample peak_at_end benchmark


.PHONY: all test test-debug bench profile clean
