# Shared rules for the C modules. A module sets MODULE and, if needed, LIBS.
#
# Each configuration builds in build/<config>. The last one built is copied to
# build/, where the main makefile and the tests look for it.
CC = gcc

CONFIG ?= dev
NATIVE ?= 0
BUILD_ROOT = build
BUILD_DIR = $(BUILD_ROOT)/$(CONFIG)
LIB_NAME = libarc$(MODULE).so
TARGET_LIB = $(BUILD_DIR)/$(LIB_NAME)

BASE_FLAGS = -Wall -Wextra -I../../../include -MMD -MP -fPIC

CFLAGS_dev = $(BASE_FLAGS) -O0 -g
LDFLAGS_dev = -rdynamic

CFLAGS_debug = $(BASE_FLAGS) -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer
LDFLAGS_debug = -fsanitize=address,undefined -rdynamic

CFLAGS_release = \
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
LDFLAGS_release = -flto=auto -Wl,--gc-sections -Wl,-O2 -rdynamic

# NATIVE=1 tunes for this machine. The result may not run on older CPUs.
ifeq ($(NATIVE),1)
  CFLAGS_release += -march=native -mtune=native
endif

CFLAGS_profile = $(BASE_FLAGS) -O2 -g -pg
LDFLAGS_profile = -pg

.PHONY: all dev debug release profile select clean FORCE

all: dev

dev debug release profile:
	@$(MAKE) --no-print-directory CONFIG=$@ select

select: $(TARGET_LIB)
	cp $(TARGET_LIB) $(EXTRA_LIBS) $(BUILD_ROOT)/

$(TARGET_LIB): $(MODULE).c $(BUILD_DIR)/flags $(EXTRA_LIBS)
	$(CC) $(CFLAGS_$(CONFIG)) -shared $< -o $@ $(LDFLAGS_$(CONFIG)) $(LIBS)

$(BUILD_DIR)/flags: FORCE
	@mkdir -p $(BUILD_DIR)
	@printf '%s\n' '$(CC) $(CFLAGS_$(CONFIG)) $(LDFLAGS_$(CONFIG)) $(LIBS)' > $@.new
	@if cmp -s $@.new $@; then rm -f $@.new; else mv $@.new $@; fi

clean:
	rm -rf $(BUILD_ROOT)

-include $(TARGET_LIB:.so=.d)
