.PHONY: all
.PHONY: clean

TARGET=lumon

###########################################################

include ../common.mk

LIBS = -lmi_sys -lmi_disp

CFLAGS += $(LIBS)

all:
	$(CC) $(TARGET).c -o $(TARGET) $(CFLAGS)

clean:
	rm -f $(TARGET)
