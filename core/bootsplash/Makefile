CC ?= gcc
CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror
LDFLAGS ?= -lm

all: unicore-bootsplash

unicore-bootsplash: unicore-bootsplash.c
	$(CC) $(CFLAGS) -o $@ unicore-bootsplash.c $(LDFLAGS)

static: unicore-bootsplash.c
	$(CC) $(CFLAGS) -static -o unicore-bootsplash unicore-bootsplash.c $(LDFLAGS)

test: unicore-bootsplash
	./unicore-bootsplash --render-ppm /tmp/unicore_bootsplash_test.ppm --frame 18 --width 1280 --height 800
	test -s /tmp/unicore_bootsplash_test.ppm
	rm -f /tmp/unicore_bootsplash_test.ppm

clean:
	rm -f unicore-bootsplash
