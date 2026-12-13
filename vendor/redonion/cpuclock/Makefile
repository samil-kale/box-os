TARGET = cpuclock

CC 	= $(CROSS_COMPILE)gcc

CFLAGS = -Os -marm -mtune=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -march=armv7ve+simd
CFLAGS += -Wall -I.
LDFLAGS	= -s

$(TARGET): $(TARGET).c
	$(CC) $(CFLAGS) $(LDFLAGS) $(TARGET).c -o $@

clean:
	rm -f $(TARGET)
