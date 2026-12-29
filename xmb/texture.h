/* GPL-3.0-or-later. Optional 6.60 PAF artwork, no theme or flash writes. */
#include "icon.h"

static void *(*get_texture)(void **, void *, const char *);
static int (*open_gim)(void *, void *, unsigned);
static volatile int texture_thread, texture_layer = -1;
static int use_grid;

static int layer_key(const char *key)
{
#ifdef __psp__
    if ((uintptr_t)key < 0x08000000u || (uintptr_t)key > 0x0bfffffdu) return -1;
#endif
    if (!key || !key[0] || !key[1] || key[2]) return -1;
    if (key[0]=='E' && key[1]=='T') return GRID;
    if (key[0]=='F' && key[1]=='C') return SHADE;
    if (key[0]=='F' && key[1]=='L') return HALO;
    return -1;
}

/* On Street the LocationFree slot is unused. Scope nested decoding to
   the calling thread. Unrelated requests, including nested ones, pass
   through without inheriting the caller's icon layer. */
static void *texture(void **out, void *view, const char *key)
{
    int id, layer, saved, owner;
    void *result;
    if (!use_grid || !added) return get_texture(out,view,key);
    layer = layer_key(key);
    if (layer < 0 && !texture_thread) return get_texture(out,view,key);
    id = sceKernelGetThreadId();
    if (id <= 0 || (texture_thread && texture_thread != id))
        return get_texture(out,view,key);
    owner = texture_thread;
    saved = texture_layer;
    texture_thread = id;
    texture_layer = layer;
    result = get_texture(out,view,key);
    texture_layer = saved;
    texture_thread = owner;
    return result;
}

/* A theme may decode its atlas before a named texture is requested.
   For this path match only the three known PS5.CTF planes by size+CRC.
   No third-party artwork is stored in this PRX. */
static int known_plane(const unsigned char *data,unsigned len)
{
    static const unsigned sizes[] = {4816,2332,6992};
    static const uint32_t checks[] = {0x9959bf35,0x98cb3f1c,0x4365efd5};
    for (int k=0; k<PLANES; ++k) {
        uint32_t crc = UINT32_MAX;
        if (len != sizes[k]) continue;
        for (unsigned i=0; i<len; ++i) {
            crc ^= data[i];
            for (int j=0; j<8; ++j) crc = (crc>>1) ^ ((crc&1) ? 0xedb88320u : 0u);
        }
        if (~crc == checks[k]) return k;
    }
    return -1;
}

static int decode(void *image, void *buf, unsigned len)
{
    const unsigned char *data = (const unsigned char *)buf;
    if (use_grid && data && len>=128 && len<=65536 &&
        data[0]=='M' && data[1]=='I' && data[2]=='G' && data[3]=='.') {
        int layer = texture_thread && texture_thread == sceKernelGetThreadId()
                  ? texture_layer : known_plane(data,len);
        if (layer >= 0 && layer < PLANES)
            return open_gim(image,icons[layer].data,icons[layer].bytes);
    }
    return open_gim(image,buf,len);
}
