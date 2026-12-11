CC      ?= gcc
PKGS    := gtk+-3.0 SDL2_mixer
CFLAGS  ?= -O2 -Wall -Wextra
CFLAGS  += $(shell pkg-config --cflags $(PKGS))
LDLIBS  := $(shell pkg-config --libs $(PKGS)) -lm

PREFIX  ?= /usr/local
BINDIR  ?= $(PREFIX)/bin

all: bateria

bateria: bateria.c
	$(CC) $(CFLAGS) -o $@ bateria.c $(LDFLAGS) $(LDLIBS)

run: bateria
	./bateria

install: bateria
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 bateria $(DESTDIR)$(BINDIR)/bateria

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/bateria

clean:
	rm -f bateria

.PHONY: all run install uninstall clean
