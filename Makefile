TARGET = psplibrary
OBJS = src/psp/main.o src/psp/inbox.o src/psp/ui.o src/psp/gfx.o src/psp/text.o src/psp/image.o src/core/navigation.o src/core/core.o src/core/statistics.o src/core/storage.o src/core/demo.o src/core/theme.o src/core/theme_config.o src/core/text_layout.o src/tracker/psp_tracker.o src/tracker/record.o src/tracker/rom.o src/tracker/psp_fs.o

PSPSDK := $(shell psp-config --pspsdk-path)
BUILD_PRX = 1
PSP_FW_VERSION = 660

INCDIR = include
CFLAGS = -O2 -G0 -Wall -Wextra -std=c99 -I$(INCDIR)
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LIBS = -lpsputility -lpspgu -lpng -lz

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = PSP Library
PSP_EBOOT_ICON = plugin/icon.png

include $(PSPSDK)/lib/build.mak
