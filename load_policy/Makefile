# Makefile for load_policy
#
# Usage:
#   make                  # build ./load_policy
#   make CC=clang         # build with clang
#   make CFLAGS="-O2 -g"  # custom flags
#   make clean            # remove build artifacts
#   make install          # install to $(PREFIX)/bin (default /usr/local)
#   make PREFIX=/data/local/tmp/develop install

CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra
LDFLAGS ?=

PREFIX  ?= /data/local/tmp/sysroot/usr
BINDIR  ?= $(PREFIX)/bin

TARGET  := load_policy
SRC     := load_policy.c
OBJ     := $(SRC:.c=.o)

.PHONY: all clean install uninstall

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(TARGET) $(OBJ)

install: $(TARGET)
	install -d $(DESTDIR)$(BINDIR)
	install -m 0755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(TARGET)

