TARGET = pspltracker
OBJS = main.o capture.o record.o rom.o metadata.o
VPATH = ../src/tracker
INCDIR = ../include ../src/tracker
CFLAGS = -Os -G0 -Wall -Wextra -Werror -std=gnu99 -fno-builtin
BUILD_PRX = 1
PRX_EXPORTS = exports.exp
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 660
LIBS = -lpsprtc -lgcc
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
