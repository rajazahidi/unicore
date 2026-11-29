CC ?= gcc
CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror $(shell pkg-config --cflags gtk+-3.0 gtk-layer-shell-0)
LDFLAGS ?= $(shell pkg-config --libs gtk+-3.0 gtk-layer-shell-0) -lm

.PHONY: all clean check

all: unicore-screensaver

unicore-screensaver: unicore-screensaver.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

check: unicore-screensaver
	./unicore-screensaver --check
	./unicore-screensaver --list | wc -l | grep -qx 15
	./unicore-screensaver --render-ppm /tmp/uc_ss_check.ppm --id solar-eclipse --frame 30 --width 640 --height 400 --clock
	test -s /tmp/uc_ss_check.ppm
	rm -f /tmp/uc_ss_check.ppm

clean:
	rm -f unicore-screensaver
