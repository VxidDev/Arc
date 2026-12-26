CC = gcc

SRC_DIR = src
BUILD_DIR = build$(if $(filter 1,$(EXTRAS)),-extras)
ifneq (,$(filter debug debug-install,$(MAKECMDGOALS)))
  BUILD_DIR := $(BUILD_DIR)-debug
else ifneq (,$(filter release release-install install,$(MAKECMDGOALS)))
  BUILD_DIR := $(BUILD_DIR)-release
else ifneq (,$(filter profile,$(MAKECMDGOALS)))
  BUILD_DIR := $(BUILD_DIR)-profile
endif
TARGET = arc

PREFIX ?= /usr
BINDIR = $(DESTDIR)$(PREFIX)/bin

ifneq (,$(findstring mingw, $(CC)))
	ARC_LIB_DIR = "C:/ProgramData/arc/lib"
else
	ARC_LIB_DIR = $(PREFIX)/share/arc/lib
endif 

CLIB_SRC_DIR = stdlib/clib

C_SRC = $(shell find $(SRC_DIR) -name '*.c')
ifeq ($(EXTRAS),1)
  C_SRC += vendor/tomlc17/tomlc17.c
else
  C_SRC := $(filter-out src/extras/%,$(C_SRC))
endif
OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SRC))

LDLIBS = -lm -lffi

BASE_FLAGS = -Wall -Wextra -Iinclude -DARC_LIB_DIR=\"$(ARC_LIB_DIR)\" -MMD -MP

CFLAGS_DEV = $(BASE_FLAGS) -O0 -g

CFLAGS_DEBUG = $(BASE_FLAGS) -O0 -g \
	-fsanitize=address,undefined \
	-fno-omit-frame-pointer

LDFLAGS_DEBUG = -fsanitize=address,undefined
CFLAGS_RELEASE = \
  $(BASE_FLAGS) \
  -O3 \
  -flto=auto \
  -march=native \
  -mtune=native \
  -ffunction-sections \
  -fdata-sections \
  -fno-semantic-interposition \
  -pipe \
  -fomit-frame-pointer \
  -fno-math-errno \
  -fno-stack-protector \
  -fno-unwind-tables \
  -fno-asynchronous-unwind-tables \
	-falign-functions=16 \
  -falign-loops=16

LDFLAGS_RELEASE = \
  -flto=auto \
  -Wl,--gc-sections \
  -Wl,-O2

CFLAGS_PROFILE = $(BASE_FLAGS) -O2 -g -pg
LDFLAGS_PROFILE = -pg 

ifneq (,$(findstring mingw,$(CC)))
	LDFLAGS_DEV += -Wl,--export-all-symbols
  LDFLAGS_DEBUG += -Wl,--export-all-symbols
	LDFLAGS_PROFILE += -Wl,--export-all-symbols
	LDFLAGS_RELEASE += -Wl,--export-all-symbols
else
	LDFLAGS_DEV += -rdynamic
  LDFLAGS_DEBUG += -rdynamic
	LDFLAGS_PROFILE += -rdynamic
	LDFLAGS_RELEASE += -rdynamic
endif

CLIB_MODULES = json net
CLIB_TARGETS = $(foreach mod,$(CLIB_MODULES),$(CLIB_SRC_DIR)/$(mod)/build/libarc$(mod).so)

TEST_FILES := $(wildcard tests/*.arc)

V ?= 0

ifeq ($(V),1)
  Q =
else
  Q = @
endif

ECHO = @echo
INSTALL_LIB_DIR = $(DESTDIR)$(ARC_LIB_DIR)

.PHONY: all dev debug release install dev-install debug-install release-install uninstall clean test profile

EXTRA_CFLAGS ?=
EXTRA_LDFLAGS ?=

all: dev

dev: CFLAGS = $(CFLAGS_DEV) $(EXTRA_CFLAGS)
dev: LDFLAGS = $(LDFLAGS_DEV) $(EXTRA_LDFLAGS)
dev: $(TARGET)

profile: CFLAGS = $(CFLAGS_PROFILE) $(EXTRA_CFLAGS)
profile: LDFLAGS = $(LDFLAGS_PROFILE) $(EXTRA_LDFLAGS)
profile: $(TARGET)

debug: CFLAGS = $(CFLAGS_DEBUG) $(EXTRA_CFLAGS)
debug: LDFLAGS = $(LDFLAGS_DEBUG) $(EXTRA_LDFLAGS)
debug: $(TARGET)

release: CFLAGS = $(CFLAGS_RELEASE) $(EXTRA_CFLAGS)
release: LDFLAGS = $(LDFLAGS_RELEASE) $(EXTRA_LDFLAGS)
release: $(TARGET)

$(CLIB_SRC_DIR)/%/build/libarc%.so:
	$(Q)$(MAKE) -C $(CLIB_SRC_DIR)/$*

release-libs: CFLAGS = $(CFLAGS_RELEASE)
release-libs: $(CLIB_TARGETS)

debug-libs: CFLAGS = $(CFLAGS_DEBUG)
debug-libs: $(CLIB_TARGETS)

dev-libs: CFLAGS = $(CFLAGS_DEV)
dev-libs: $(CLIB_TARGETS)

install-libs:
	$(ECHO) "Installing Arc standard library..."
	$(Q)install -d $(INSTALL_LIB_DIR)/clib
	
	$(MAKE) release-libs
	
	$(Q)cp stdlib/clib/net/axionetd/*.so $(INSTALL_LIB_DIR)/clib/ 2>/dev/null || true
	$(Q)cp stdlib/clib/ui/build/*.so $(INSTALL_LIB_DIR)/clib/ 2>/dev/null || true
	$(Q)cp stdlib/clib/mixer/build/*.so $(INSTALL_LIB_DIR)/clib/ 2>/dev/null || true
	$(Q)cp stdlib/clib/json/build/*.so $(INSTALL_LIB_DIR)/clib/ 2>/dev/null || true
	$(Q)cp stdlib/clib/image/build/*.so $(INSTALL_LIB_DIR)/clib/ 2>/dev/null || true
	
	$(Q)install -d $(INSTALL_LIB_DIR)/include/axionetd
	$(Q)cp -r stdlib/clib/net/axionetd/include/* $(INSTALL_LIB_DIR)/include/axionetd/
	
	$(Q)find stdlib -name "*.arc" -exec install -Dm644 {} $(INSTALL_LIB_DIR)/{} \;

.PHONY: force-link
$(TARGET): $(OBJ) force-link
	$(Q)$(CC) $(OBJ) -o $@ $(LDFLAGS) $(LDLIBS)

$(BUILD_DIR)/%.o: %.c
	$(Q)mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

dev-install: dev
	$(ECHO) "Installing DEV -> $(BINDIR)"
	$(Q)install -Dm755 $(TARGET) $(BINDIR)/$(TARGET)

debug-install: debug
	$(ECHO) "Installing DEBUG -> $(BINDIR)"
	$(Q)install -Dm755 $(TARGET) $(BINDIR)/$(TARGET)

release-install: release
	$(ECHO) "Installing RELEASE -> $(BINDIR)"
	$(Q)install -Dm755 $(TARGET) $(BINDIR)/$(TARGET)
	$(Q)$(MAKE) install-libs

test: dev
	$(Q)passed=0; failed=0; skipped=0; warn_failed=0; \
	for f in $(TEST_FILES); do \
		name=$$(basename "$$f"); \
		output=$$(timeout 3 ./$(TARGET) "$$f" 2>&1); \
		rc=$$?; \
		if [ $$rc -eq 124 ]; then \
			printf "  \033[33mSKIP\033[0m  %s (timeout)\n" "$$name"; \
			skipped=$$((skipped+1)); \
			continue; \
		fi; \
		if [ $$rc -eq 0 ] && echo "$$output" | grep -q "passed" && ! echo "$$output" | grep -q "Runtime Error\|FAIL"; then \
			printf "  \033[32mPASS\033[0m  %s\n" "$$name"; \
			passed=$$((passed+1)); \
		elif [ $$rc -ne 0 ] || echo "$$output" | grep -q "Runtime Error\|FAIL"; then \
			printf "  \033[31mFAIL\033[0m  %s\n" "$$name"; \
			echo "$$output" | sed 's/^/        /'; \
			failed=$$((failed+1)); \
		else \
			printf "  \033[33mSKIP\033[0m  %s\n" "$$name"; \
			skipped=$$((skipped+1)); \
		fi; \
	done; \
	echo ""; \
	printf "  %d passed, %d failed, %d skipped\n" "$$passed" "$$failed" "$$skipped"; \
	echo ""; \
	bash tests/test_warnings.sh || warn_failed=1; \
	if [ $$failed -ne 0 ] || [ $$warn_failed -ne 0 ]; then \
		exit 1; \
	fi

install: release-install

uninstall:
	$(Q)rm -f $(BINDIR)/$(TARGET)

clean:
	$(Q)rm -rf $(BUILD_DIR) build build-extras $(foreach variant,debug release profile,build-$(variant) build-extras-$(variant)) $(TARGET)

-include $(OBJ:.o=.d)

# Native services are opt-in to keep the core build dependency-free beyond libffi.
ifeq ($(EXTRAS),1)
  BASE_FLAGS += -DARC_EXTRAS -Ivendor/tomlc17
  EXTRA_LIBS ?= -lcurl -lsqlite3 -larchive -ljson-c -lpcre2-8 -lz
  override LDLIBS += $(EXTRA_LIBS)
endif

.PHONY: test-extras
test-extras:
	$(MAKE) dev EXTRAS=1
	$(CC) -std=c17 -Wall -Wextra tests/extras/run.c -o build-extras/services-test
	./build-extras/services-test
