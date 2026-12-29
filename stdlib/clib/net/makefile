MODULE = net
EXTRA_LIBS = axionetd/libaxionetd.so

# libaxionetd.so is built here and shipped next to libarcnet.so, which looks for
# it in its own directory.
LIBS = -Laxionetd -laxionetd -lcurl -Wl,-rpath,'$$ORIGIN'

include ../common.mk

$(EXTRA_LIBS): FORCE
	$(MAKE) -C axionetd

.PHONY: install
install:
	$(MAKE) DESTDIR=$(DESTDIR) -C axionetd install
