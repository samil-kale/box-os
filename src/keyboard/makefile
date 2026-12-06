.PHONY: all
.PHONY: clean

TARGET=keyboard

###########################################################

include ../common.mk

LIBS = -lSDL -lSDL_image -lSDL_ttf

CFLAGS += $(LIBS)

all:
	$(CC) $(TARGET).c -o $(TARGET) $(CFLAGS)

clean:
	rm -f $(TARGET)
