CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Werror -I../src

.PHONY: all test clean

all: test_ghs test_vdsl2

test_ghs: test_ghs.c ../src/econet_dmt_ghs.c ../src/econet_dmt_ghs.h
	$(CC) $(CFLAGS) -o $@ test_ghs.c ../src/econet_dmt_ghs.c

test_vdsl2: test_vdsl2.c ../src/econet_dmt_vdsl2.c ../src/econet_dmt_vdsl2.h
	$(CC) $(CFLAGS) -o $@ test_vdsl2.c ../src/econet_dmt_vdsl2.c

test: all
	./test_ghs
	./test_vdsl2

clean:
	rm -f test_ghs test_vdsl2
