#ifndef PSPL_ROM_H
#define PSPL_ROM_H
#include "record.h"

enum { ROM_NONE, ROM_LAST, ROM_RETRO, ROM_FROG_LOG };
int rom_source_path(const char *boot, char out[256]);
int rom_path(const char *data, int mode, tracker_record *r);
void rom_identity(tracker_record *r, const unsigned char *sample, size_t count, uint32_t size);
int rom_valid(const tracker_record *r);

#endif
