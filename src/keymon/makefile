.PHONY: all
.PHONY: clean

TARGET=keymon

###########################################################

include ../common.mk

LIBS = -lmsettings -lpthread -lrt -ldl

CFLAGS += $(LIBS)

all:
	$(CC) $(TARGET).c -o $(TARGET) $(CFLAGS)

clean:
	rm -f $(TARGET)
