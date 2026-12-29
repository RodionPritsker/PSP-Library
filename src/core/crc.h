#ifndef PSPL_CRC_H
#define PSPL_CRC_H
#include <stddef.h>
#include <stdint.h>

static uint32_t crc32_update(uint32_t crc, const unsigned char *data, size_t length)
{
    size_t i;
    int bit;
    for (i = 0; i < length; ++i) {
        crc ^= data[i];
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320U & (uint32_t)-(int)(crc & 1U));
    }
    return crc;
}
#endif
