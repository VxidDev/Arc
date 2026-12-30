# Included by the root makefile. Only the modules link their own dependencies.
EXT_SRC := stdlib/clib/extensions
EXT_NAMES := core platform
ifeq ($(EXTRAS),1)
  EXT_NAMES += codecs structured compression http process regex sqlite
endif

EXT_SUFFIX := so
EXT_LINK := -shared
ifeq ($(shell uname -s),Darwin)
  EXT_SUFFIX := dylib
  EXT_LINK := -dynamiclib -undefined dynamic_lookup
endif
ifneq (,$(findstring mingw,$(CC)))
  EXT_SUFFIX := dll
  EXT_LINK := -shared $(BUILD_DIR)/libarc.dll.a
  $(TARGET): LDFLAGS += -Wl,--out-implib,$(BUILD_DIR)/libarc.dll.a
  extensions: $(TARGET)
endif

EXT_MODULES := $(addprefix clib/libarcstd_,$(addsuffix .$(EXT_SUFFIX),$(EXT_NAMES)))
ifneq (,$(findstring mingw,$(CC)))
  $(EXT_MODULES): | $(TARGET)
endif
EXT_LIBS_http ?= -lcurl
EXT_LIBS_sqlite ?= -lsqlite3
EXT_LIBS_compression ?= -larchive -lz
EXT_LIBS_structured ?= -ljson-c -lm
EXT_LIBS_regex ?= -lpcre2-8
EXT_FLAGS ?= -O2

.PHONY: extensions install-extensions clean-extensions
extensions: $(EXT_MODULES)

clib/libarcstd_structured.$(EXT_SUFFIX): vendor/tomlc17/tomlc17.c vendor/tomlc17/tomlc17.h
clib/libarcstd_%.$(EXT_SUFFIX): $(EXT_SRC)/%.c $(EXT_SRC)/common.h $(wildcard include/*.h include/builtIns/*.h)
	$(Q)mkdir -p clib
	$(Q)$(CC) -Wall -Wextra -fPIC -Iinclude -Ivendor/tomlc17 $(EXT_FLAGS) $(EXTRA_CFLAGS) \
	  $(filter %.c,$^) $(EXT_LINK) $(EXT_LIBS_$*) $(EXTRA_LDFLAGS) -o $@

install-extensions: extensions
	$(Q)install -d $(INSTALL_LIB_DIR)/clib
	$(Q)install -m755 $(EXT_MODULES) $(INSTALL_LIB_DIR)/clib/

clean-extensions:
	$(Q)rm -f clib/libarcstd_*.so clib/libarcstd_*.dylib clib/libarcstd_*.dll
