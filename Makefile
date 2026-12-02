CC      = gcc
CFLAGS  = -O2 -Wall -Wextra -std=c11 -Iinclude
LDFLAGS = -lm

# Si copiaron stb_image.h y stb_image_write.h a third_party/, se activa PNG/JPG.
ifneq ($(wildcard third_party/stb_image.h),)
CFLAGS += -DUSE_STB -Ithird_party
endif

COMMON = src/image.c src/kernels.c

all: build/seq_demo build/test_small

build:
	mkdir -p build

build/seq_demo: src/main.c $(COMMON) | build
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

build/test_small: tests/test_small.c $(COMMON) | build
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test: build/test_small
	./build/test_small

clean:
	rm -rf build

.PHONY: all test clean
