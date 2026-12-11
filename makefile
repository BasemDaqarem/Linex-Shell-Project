# Build and install rules for myshell.
#
# Variables follow GNU conventions so packaging tools can override them:
#   make                                  build with the defaults below
#   make install DESTDIR=/tmp/stage PREFIX=/usr
#
# CFLAGS, CPPFLAGS and LDFLAGS are taken from the environment, which is how
# dpkg-buildpackage passes Debian's hardening flags.

PREFIX  ?= /usr/local
BINDIR  ?= $(PREFIX)/bin
DATADIR ?= $(PREFIX)/share
INSTALL ?= install

CFLAGS  += -Wall

SRCS = myshell.c utility.c
HDRS = myshell.h

myshell: $(SRCS) $(HDRS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $(SRCS) -o $@ $(LDLIBS)

# The manual is read at runtime by the help builtin, so it is program data
# (share/myshell), not documentation (share/doc).
install: myshell
	$(INSTALL) -d $(DESTDIR)$(BINDIR) $(DESTDIR)$(DATADIR)/myshell
	$(INSTALL) -m 0755 myshell $(DESTDIR)$(BINDIR)/myshell
	$(INSTALL) -m 0644 readme $(DESTDIR)$(DATADIR)/myshell/readme

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/myshell $(DESTDIR)$(DATADIR)/myshell/readme
	-rmdir $(DESTDIR)$(DATADIR)/myshell

clean:
	rm -f myshell

.PHONY: install uninstall clean
