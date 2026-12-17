# Mbed TLS 3.6.8, the include and library folders of its release with their default config and threading on,
# built as one static library for the https client of MiniUI, which the scraper and the update use at once
# library/Makefile would also need the release's scripts and tests folders

ifeq (,$(CROSS_COMPILE))
$(error missing CROSS_COMPILE for this toolchain)
endif

TARGET=mbedtls

.PHONY: build
.PHONY: clean

CC = $(CROSS_COMPILE)gcc
AR = $(CROSS_COMPILE)ar

CFLAGS  = -Os -Wall -marm -march=armv7ve+simd -mtune=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard
CFLAGS += -ffunction-sections -fdata-sections -D_FILE_OFFSET_BITS=64
CFLAGS += -Iinclude -Ilibrary

OBJS = $(patsubst %.c,%.o,$(wildcard library/*.c))

build: lib$(TARGET).a

lib$(TARGET).a: $(OBJS)
	$(AR) rcs $@ $(OBJS)

clean:
	rm -f library/*.o
	rm -f "lib$(TARGET).a"
