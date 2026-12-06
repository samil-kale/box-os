.PHONY: all
.PHONY: clean

TARGET=msettings

###########################################################

ifeq (,$(PLATFORM))
PLATFORM=$(UNION_PLATFORM)
endif
ifeq (,$(PLATFORM))
$(error please specify PLATFORM, eg. make PLATFORM=trimui)
endif
ifeq (,$(PREFIX))
$(error missing PREFIX for installation in toolchain)
endif

###########################################################

include ../common.mk

SYSROOT := $(shell $(CC) --print-sysroot)
INCLUDEDIR = $(SYSROOT)/usr/include
LIBS = -lcam_os_wrapper -lmi_sys -lmi_ao -lm -ldl -lrt

CFLAGS += -I$(INCLUDEDIR) -DPLATFORM_$(shell echo $(PLATFORM) | tr a-z A-Z)
CFLAGS += -Wl,--no-as-needed
LDFLAGS = $(CFLAGS) $(LIBS)

all:
	$(CC) -c -fpic $(TARGET).c $(CFLAGS)
	$(CC) -shared -o lib$(TARGET).so $(TARGET).o $(LDFLAGS)
	cp $(TARGET).h $(PREFIX)/include
	cp lib$(TARGET).so $(PREFIX)/lib

clean:
	rm -f $(TARGET).o
	rm -f lib$(TARGET).so
	rm -f $(PREFIX)/include/$(TARGET).h
	rm -f $(PREFIX)/lib/lib$(TARGET).so
