CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11 $(shell pkg-config --cflags gtk+-3.0 gtk-layer-shell-0)
LDFLAGS ?= $(shell pkg-config --libs gtk+-3.0 gtk-layer-shell-0)

.PHONY: all clean check

all: fragaria-desktop-icons

fragaria-desktop-icons: fragaria-desktop-icons.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

check: fragaria-desktop-icons
	./fragaria-desktop-icons --check

clean:
	rm -f fragaria-desktop-icons
