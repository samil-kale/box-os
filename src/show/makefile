.PHONY: all
.PHONY: clean

TARGET=show

###########################################################

include ../common.mk

LIBS = -lSDL -lSDL_image

CFLAGS += $(LIBS)

all:
	$(CC) $(TARGET).c -o $(TARGET) $(CFLAGS)

clean:
	rm -f $(TARGET)
