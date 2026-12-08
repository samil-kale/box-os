.PHONY: all
.PHONY: clean

TARGET=MiniUI

###########################################################

ifeq (,$(PLATFORM))
PLATFORM=$(UNION_PLATFORM)
endif
ifeq (,$(PLATFORM))
$(error please specify PLATFORM, eg. make PLATFORM=trimui)
endif

###########################################################

include ../common.mk

SYSROOT := $(shell $(CC) --print-sysroot)
INCLUDEDIR = $(SYSROOT)/usr/include
MBEDTLS = ../../third-party/mbedtls
LIBS = -lSDL -lSDL_image -lSDL_ttf -lmsettings $(MBEDTLS)/libmbedtls.a -lpthread -lz -lm -ldl -lrt

CFLAGS += -I$(INCLUDEDIR) -I. -I../common -I$(MBEDTLS)/include -DPLATFORM_$(shell echo $(PLATFORM) | tr a-z A-Z)
CFLAGS += $(LIBS) -rdynamic

all:
	$(CC) -o $(TARGET) main.c ../common/common.c ../common/input.c ../common/gfx.c ../common/power.c $(CFLAGS)

clean:
	rm -f $(TARGET)
