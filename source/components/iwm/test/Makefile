#
#		The 3.5 inch disk : its tracks, and the IWM. "make" builds and runs it.
#
CFLAGS = -O2 -Wall -Werror -DRUNTIME -I../include -I../../../shared/systems/common/include

all:
	mkdir -p build
	$(CC) $(CFLAGS) gcrtest.c ../src/*.c -o build/gcrtest
	build/gcrtest

.PHONY: all
