# MonPeek build
#
# Native (MSYS2 MinGW64 on Windows):
#     make               release build -> monpeek.exe
#     make debug         unoptimised build with symbols
#     make test          compile tests for Windows and run host tests
#     make clean
#
# Cross build (Linux/macOS with a mingw-w64 toolchain):
#     make CROSS=x86_64-w64-mingw32- OUT=build-mingw

CROSS   ?=
CC      := $(CROSS)gcc
WINDRES := $(CROSS)windres

OUT ?= .
EXE := $(OUT)/monpeek.exe

VERSION_STRING := $(strip $(shell cat VER.txt))
VER_CORE  := $(subst v,,$(VERSION_STRING))
VER_MAJOR := $(word 1,$(subst ., ,$(VER_CORE)))
VER_MINOR := $(word 2,$(subst ., ,$(VER_CORE)))
VER_PATCH := $(word 3,$(subst ., ,$(VER_CORE)))

WARNING_FLAGS := -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wdouble-promotion \
                 -Wconversion -Wlogical-op -Wstrict-prototypes -Wno-unused-parameter

# EXTRA=-DMP_BENCH exposes frame counts to ops/scripts/win/bench.ps1; never set for a release.
EXTRA ?=

RELEASE_FLAGS := -O3 -flto=auto -s -DNDEBUG
DEBUG_FLAGS   := -g -O0 -DDEBUG

WIN_FLAGS := -mwindows -municode -static -Wl,--nxcompat -Wl,--dynamicbase -Wl,--high-entropy-va
LIBS := -lgdi32 -luser32

SRC := src/monpeek.c src/monpeek_calc.c src/monpeek_util.c src/monpeek_render.c src/monpeek_help.c src/monpeek_notice.c
RES := $(OUT)/monpeek_res.o

RC_VER_FLAGS := -DMP_RC_VER_MAJOR=$(VER_MAJOR) -DMP_RC_VER_MINOR=$(VER_MINOR) -DMP_RC_VER_PATCH=$(VER_PATCH) \
                -DMP_RC_VER_MINOR_STR=$(VER_MINOR) -DMP_RC_VER_PATCH_STR=$(VER_PATCH)

TESTS := $(wildcard tests/*.c)
HOST_TESTS := test_monpeek

.PHONY: all release debug test test-compile test-host test-san clean help

all: release

release: MODE_FLAGS := $(RELEASE_FLAGS)
release: $(EXE)

debug: MODE_FLAGS := $(DEBUG_FLAGS)
debug: $(EXE)

$(RES): src/monpeek.rc src/monpeek_help.h src/monpeek.manifest src/monpeek.ico VER.txt | $(OUT)
	$(WINDRES) src/monpeek.rc -O coff -o $@ $(RC_VER_FLAGS)

$(EXE): $(SRC) src/monpeek_calc.h src/monpeek_util.h src/monpeek_render.h src/monpeek_help.h src/monpeek_notice.h $(RES) | $(OUT)
	$(CC) -o $@ $(SRC) $(RES) $(WARNING_FLAGS) $(MODE_FLAGS) $(EXTRA) $(WIN_FLAGS) $(LIBS)
	@echo "build: OK ($@ $(VERSION_STRING))"

$(OUT):
	@mkdir -p $(OUT)

test: test-compile test-host test-san

test-compile: | $(OUT)
	@for t in $(TESTS); do \
		n=$$(basename $$t .c); \
		$(CC) -I. -o $(OUT)/$$n.exe $$t $(WARNING_FLAGS) || exit 1; \
		echo "test compile: OK $$n"; \
	done

test-host: | $(OUT)
	@for n in $(HOST_TESTS); do \
		gcc -I. -o $(OUT)/$${n}_host tests/$$n.c $(WARNING_FLAGS) || exit 1; \
		$(OUT)/$${n}_host || exit 1; \
		echo "test run (host): OK $$n"; \
	done

test-san: | $(OUT)
	@for n in $(HOST_TESTS); do \
		gcc -I. -fsanitize=address,undefined -fno-omit-frame-pointer -o $(OUT)/$${n}_san tests/$$n.c $(WARNING_FLAGS) || exit 1; \
		$(OUT)/$${n}_san || exit 1; \
		echo "test run (san): OK $$n"; \
	done

clean:
	rm -f $(EXE) $(RES) $(OUT)/*.exe $(OUT)/*_host $(OUT)/*_san

help:
	@echo "make [release|debug|test|clean]   CROSS=x86_64-w64-mingw32-   OUT=build"
