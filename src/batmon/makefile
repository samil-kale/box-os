.PHONY: all
.PHONY: clean

TARGET=batmon

###########################################################

include ../common.mk

LIBS = -lSDL -lSDL_image -lpthread

CFLAGS += $(LIBS)

all:
	$(CC) $(TARGET).c -o $(TARGET) $(CFLAGS)

clean:
	rm -f $(TARGET)
