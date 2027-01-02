CC = gcc

SRC_DIR = src
BUILD_ROOT = build
TARGET = arc

# Every configuration (dev, debug, release, profile) has its own directory, so
# switching between them never mixes objects. ./arc is a copy of the last one built.
CONFIG ?= dev
BUILD_DIR = $(BUILD_ROOT)/$(CONFIG)
BIN = $(BUILD_DIR)/$(TARGET)

# NATIVE=1 tunes for this machine. The result may not run on older CPUs.
NATIVE ?= 0

PREFIX ?= /usr
BINDIR = $(DESTDIR)$(PREFIX)/bin

ifneq (,$(findstring mingw, $(CC)))
	ARC_LIB_DIR = "C:/ProgramData/arc/lib"
else
	ARC_LIB_DIR = $(PREFIX)/share/arc/lib
endif 

CLIB_SRC_DIR = stdlib/clib

C_SRC = $(shell find $(SRC_DIR) -name '*.c')
OBJ = $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(C_SRC))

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

ifeq ($(NATIVE),1)
  CFLAGS_RELEASE += -march=native -mtune=native
endif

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

CFLAGS_dev = $(CFLAGS_DEV)
CFLAGS_debug = $(CFLAGS_DEBUG)
CFLAGS_release = $(CFLAGS_RELEASE)
CFLAGS_profile = $(CFLAGS_PROFILE)
LDFLAGS_dev = $(LDFLAGS_DEV)
LDFLAGS_debug = $(LDFLAGS_DEBUG)
LDFLAGS_release = $(LDFLAGS_RELEASE)
LDFLAGS_profile = $(LDFLAGS_PROFILE)

CFLAGS = $(CFLAGS_$(CONFIG)) $(EXTRA_CFLAGS)
LDFLAGS = $(LDFLAGS_$(CONFIG)) $(EXTRA_LDFLAGS)

# The library tests run against, laid out like an installed one but pointing at
# this checkout.
TEST_LIB_DIR = $(CURDIR)/$(BUILD_ROOT)/test-lib
TEST_ENV = ARC=./$(BIN) ARC_LIB_DIR="$(TEST_LIB_DIR)"

V ?= 0

ifeq ($(V),1)
  Q =
else
  Q = @
endif

ECHO = @echo
INSTALL_LIB_DIR = $(DESTDIR)$(ARC_LIB_DIR)

.PHONY: all dev debug release profile select install dev-install debug-install release-install \
	uninstall clean test test-clib test-leaks test-lib dev-libs debug-libs release-libs install-libs FORCE

EXTRA_CFLAGS ?=
EXTRA_LDFLAGS ?=

all: dev

dev debug release profile:
	$(Q)$(MAKE) --no-print-directory CONFIG=$@ select

select: $(BIN) extensions
	$(Q)cmp -s $(BIN) $(TARGET) || { cp $(BIN) $(TARGET).new && mv -f $(TARGET).new $(TARGET); }

dev-libs debug-libs release-libs: extensions
	$(Q)for mod in $(CLIB_MODULES); do \
		$(MAKE) -C $(CLIB_SRC_DIR)/$$mod $(@:-libs=) NATIVE=$(NATIVE) || exit 1; \
	done

install-libs: install-extensions
	$(ECHO) "Installing Arc standard library..."
	$(Q)install -d $(INSTALL_LIB_DIR)/clib
	
	$(MAKE) release-libs
	
	$(Q)cp stdlib/clib/net/build/*.so $(INSTALL_LIB_DIR)/clib/
	$(Q)cp stdlib/clib/ui/build/*.so $(INSTALL_LIB_DIR)/clib/ 2>/dev/null || true
	$(Q)cp stdlib/clib/mixer/build/*.so $(INSTALL_LIB_DIR)/clib/ 2>/dev/null || true
	$(Q)cp stdlib/clib/json/build/*.so $(INSTALL_LIB_DIR)/clib/
	$(Q)cp stdlib/clib/image/build/*.so $(INSTALL_LIB_DIR)/clib/ 2>/dev/null || true
	
	$(Q)install -d $(INSTALL_LIB_DIR)/include/axionetd
	$(Q)cp -r stdlib/clib/net/axionetd/include/* $(INSTALL_LIB_DIR)/include/axionetd/
	
	$(Q)find stdlib -name "*.arc" -exec install -Dm644 {} $(INSTALL_LIB_DIR)/{} \;

$(BIN): $(OBJ)
	$(Q)$(CC) $(OBJ) -o $@ $(LDFLAGS) $(LDLIBS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c $(BUILD_DIR)/flags
	$(Q)mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

# Rewritten only when the compiler or its flags change, which rebuilds everything.
$(BUILD_DIR)/flags: FORCE
	$(Q)mkdir -p $(BUILD_DIR)
	$(Q)printf '%s\n' '$(CC) $(CFLAGS) $(LDFLAGS)' > $@.new
	$(Q)if cmp -s $@.new $@; then rm -f $@.new; else mv $@.new $@; fi

dev-install debug-install: %-install: %
	$(ECHO) "Installing $* -> $(BINDIR)"
	$(Q)install -Dm755 $(BUILD_ROOT)/$*/$(TARGET) $(BINDIR)/$(TARGET)

release-install: release
	$(ECHO) "Installing release -> $(BINDIR)"
	$(Q)install -Dm755 $(BUILD_ROOT)/release/$(TARGET) $(BINDIR)/$(TARGET)
	$(Q)$(MAKE) install-libs

test-lib:
	$(Q)mkdir -p $(TEST_LIB_DIR)/clib
	$(Q)ln -sfn $(CURDIR)/stdlib $(TEST_LIB_DIR)/stdlib

# Loaded by tests/test_c_tools.arc and tests/test_pointer.arc.
lib.so: tests/lib.c
	$(Q)$(CC) -shared -fPIC -I. -Iinclude -o $@ $<

test: dev test-lib lib.so
	$(Q)status=0; \
	$(TEST_ENV) bash tests/run_tests.sh || status=1; \
	$(TEST_ENV) bash tests/test_warnings.sh || status=1; \
	$(TEST_ENV) bash tests/test_cli.sh || status=1; \
	exit $$status

# Needs libcurl and yyjson.
test-clib: dev test-lib dev-libs
	$(Q)cp $(CLIB_SRC_DIR)/json/build/*.so $(CLIB_SRC_DIR)/net/build/*.so $(TEST_LIB_DIR)/clib/
	$(Q)$(TEST_ENV) CC="$(CC)" bash tests/test_clib.sh

test-leaks: test-lib
	$(Q)$(MAKE) --no-print-directory CONFIG=debug $(BUILD_ROOT)/debug/$(TARGET)
	$(Q)ARC=./$(BUILD_ROOT)/debug/$(TARGET) ARC_LIB_DIR="$(TEST_LIB_DIR)" bash tests/test_leaks.sh

install: release-install

uninstall:
	$(Q)rm -f $(BINDIR)/$(TARGET)

clean: clean-extensions
	$(Q)rm -rf $(BUILD_ROOT) $(TARGET)

-include $(OBJ:.o=.d)

include stdlib/clib/extensions/modules.mk
