VERBOSITY ?= 0
COVERAGE ?= 0

CXX ?= g++
CXXFLAGS = -Wall -fno-omit-frame-pointer -fvisibility=hidden -std=gnu++17 $(UNWIND_INCLUDES) -DVERBOSITY=$(VERBOSITY)
ifeq ($(COVERAGE),1)
	CXXFLAGS += --coverage
endif

PYTHON ?= python3

all: libmemtrail.so

libmemtrail.so: memtrail.cpp memtrail.version

ifeq ($(shell test -d libunwind && echo true),true)

$(info info: using local libunwind)

libunwind/configure: libunwind/configure.ac
	autoreconf -i libunwind

libunwind/Makefile: libunwind/configure
	cd libunwind && ./configure --disable-cxx-exceptions --disable-debug-frame --disable-block-signals --disable-shared --enable-static --with-pic --disable-tests --disable-documentation --prefix=$(abspath local)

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

gprof2dot.py:
	wget --quiet --timestamping https://raw.githubusercontent.com/jrfonseca/gprof2dot/main/gprof2dot.py
	chmod +x gprof2dot.py

test: libmemtrail.so gprof2dot.py
	$(CXX) $(CXXFLAGS) -DNDEBUG -fsyntax-only memtrail.cpp $$(pkg-config --cflags libunwind)
	# check every symbol the version script exports is defined (_init and
	# _fini are reached through the dynamic section rather than exported)
	for SYMBOL in $$(sed -n 's/^ *\([A-Za-z_][A-Za-z0-9_]*\);$$/\1/p' memtrail.version | grep -vx '_init\|_fini'); do \
		nm -D --defined-only libmemtrail.so | awk '{print $$3}' | grep -qx $$SYMBOL || { echo "$$SYMBOL: not defined"; exit 1; }; \
	done
ifeq ($(COVERAGE),1)
	$(RM) *.gcda
endif
	$(MAKE) -C tests test
ifeq ($(COVERAGE),1)
	$(PYTHON) -m gcovr --exclude-unreachable-branches --exclude-throw-branches --object-directory . --html-details coverage.html
endif

# Rebuild everything with coverage instrumentation, and test.  The
# instrumented library is removed afterwards (even if the tests fail), so
# that later builds don't pick it up, as it isn't rebuilt when only COVERAGE
# changes.
coverage:
	$(MAKE) clean
	$(MAKE) COVERAGE=1 test; status=$$?; $(RM) libmemtrail.so *.gcda *.gcno; exit $$status

test-debug: libmemtrail.so
	$(MAKE) -C tests test-debug

bench: libmemtrail.so
	$(MAKE) -C tests bench

profile: libmemtrail.so gprof2dot.py
	$(MAKE) -C tests profile

clean:
	$(RM) libmemtrail.so gprof2dot.py
	$(RM) *.gcda *.gcno coverage*.html coverage.css
	$(MAKE) -C tests clean


.PHONY: all test coverage test-debug bench profile clean
