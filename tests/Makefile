CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -pedantic -O2 -I../include

all: test_core test_xmb

test_core: ../src/core/core.c ../src/core/statistics.c ../src/core/storage.c ../src/core/navigation.c ../src/core/demo.c ../src/core/theme.c ../src/core/theme_config.c ../src/core/text_layout.c ../src/tracker/psp_tracker.c ../src/tracker/record.c ../src/tracker/rom.c ../src/tracker/metadata.c test_tracker.c ../src/tracker/psp_fs.c test_core.c
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@

test_core: ../src/core/preferences.h ../xmb/menu.h ../src/tracker/record.h ../src/tracker/rom.h

test_xmb: test_xmb.c ../xmb/menu.h ../xmb/launcher.h ../xmb/icon.h ../xmb/texture.h
	$(CC) $(CFLAGS) $< -o $@

run: test_core test_xmb
	./test_core
	./test_xmb

clean:
	$(RM) test_core test_xmb test_storage.db test_storage.db.bak test_storage.db.tmp test_theme_config.ini test_theme_config.ini.bak test_theme_config.ini.tmp
