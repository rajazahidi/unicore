CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11 $(shell pkg-config --cflags gtk+-3.0 gtk-layer-shell-0)
LDFLAGS ?= $(shell pkg-config --libs gtk+-3.0 gtk-layer-shell-0) -lm

.PHONY: all clean check

all: unicore-desktop-icons

unicore-desktop-icons: unicore-desktop-icons.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

check: unicore-desktop-icons
	./unicore-desktop-icons --check

clean:
	rm -f unicore-desktop-icons
