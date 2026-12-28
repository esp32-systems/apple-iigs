#
#		The Ensoniq. "make" builds and runs it.
#
CFLAGS = -O2 -Wall -Werror -DRUNTIME -I../include -I../../common/include

all:
	mkdir -p build
	$(CC) $(CFLAGS) estest.c ../src/*.c -o build/estest
	build/estest

.PHONY: all
