TARGET = psplxmb
OBJS = main.o stubs.o clearcache.o imports.o
CFLAGS = -Os -G0 -Wall -Wextra -Werror -std=gnu99 -fno-builtin -fshort-wchar
ASFLAGS = -G0
LDFLAGS = -nostartfiles
LIBS = -lpspuser -lpspsdk -lc -lgcc
BUILD_PRX = 1
PRX_EXPORTS = exports.exp
USE_USER_LIBS = 1
PSP_FW_VERSION = 660
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

main.o: launcher.h menu.h icon.h texture.h pspdefs.h
