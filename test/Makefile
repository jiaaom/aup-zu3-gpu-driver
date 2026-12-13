# Build and run the GLES2 self-test on the board: make -C test run
# Links directly against the EGL and GBM runtime libraries of the stock image,
# so no -dev packages are needed.
LIBDIR ?= /usr/lib/aarch64-linux-gnu
CFLAGS ?= -O2 -Wall -Wextra

gles2_selftest: gles2_selftest.c
	$(CC) $(CFLAGS) -o $@ $< $(LIBDIR)/libEGL.so.1 $(LIBDIR)/libgbm.so.1

run: gles2_selftest
	./gles2_selftest

clean:
	rm -f gles2_selftest

.PHONY: run clean
