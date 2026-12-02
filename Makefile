CC      = gcc
CFLAGS  = -O2 -Wall -Wextra -std=c11 -Iinclude -fopenmp -pthread
LDFLAGS = -lm

# Si copiaron stb_image.h y stb_image_write.h a third_party/, se activa PNG/JPG.
ifneq ($(wildcard third_party/stb_image.h),)
CFLAGS += -DUSE_STB -Ithird_party
endif

COMMON = src/image.c src/kernels.c

# Parallel versions linked into the benchmark. The Pthreads file is picked up
# automatically once src/pthread_kernels.c exists.
PAR = src/omp_kernels.c
ifneq ($(wildcard src/pthread_kernels.c),)
PAR    += src/pthread_kernels.c
CFLAGS += -DHAVE_PTHREADS
endif

all: build/seq_demo build/test_small build/bench

build:
	mkdir -p build

build/seq_demo: src/main.c $(COMMON) | build
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

build/test_small: tests/test_small.c $(COMMON) | build
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

build/bench: src/bench.c $(COMMON) $(PAR) | build
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test: build/test_small
	./build/test_small

bench: build/bench
	./build/bench

clean:
	rm -rf build

.PHONY: all test bench clean
