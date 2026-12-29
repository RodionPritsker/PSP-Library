/* GPL-3.0-or-later. Original PSP Library four-tile artwork.
   Build native, swizzled 8-bit GIM planes once in PRX-owned storage.
   The decoder can retain the data for the lifetime of the VSH. */
#ifndef PSPL_XMB_ICON_H
#define PSPL_XMB_ICON_H
#include <stdint.h>
enum { GRID, SHADE, HALO, PLANES };
typedef struct { uint32_t *data; unsigned bytes; } IconPlane;
static uint32_t grid[1204] __attribute__((aligned(64)));
static uint32_t shade[1204] __attribute__((aligned(64)));
static uint32_t halo[1748] __attribute__((aligned(64)));
static const IconPlane icons[] = {
    {grid,sizeof(grid)}, {shade,sizeof(shade)}, {halo,sizeof(halo)}
};

static int absolute(int n) { return n < 0 ? -n : n; }
static int clamp(int n, int hi) { return n < 0 ? 0 : (n < hi ? n : hi); }

/* Rounded squares in half-pixel units. Each ramp has 128 coverage levels. */
static unsigned tile_sample(int x, int y, int plane)
{
    int gold = x > 0 && y > 0;
    int a = absolute(absolute(x) - 24);
    int b = absolute(absolute(y) - 24);
    int dx = clamp(a-13,64), dy = clamp(b-13,64);
    int r2 = dx*dx + dy*dy;
    int alpha;
    if (plane == GRID)
        alpha = clamp((64-r2)*5,127) - (gold ? 0 : clamp((12-r2)*12,127));
    else if (plane == SHADE)
        alpha = clamp((121-r2)/3,35);
    else
        alpha = clamp((400-r2)/7,55);
    return (unsigned)alpha + (gold ? 128u : 0u);
}

static void build_icons(void)
{
    for (int k = 0; k < PLANES; ++k) {
        uint32_t *g = icons[k].data;
        unsigned len = icons[k].bytes, side = k == HALO ? 66 : 50;
        unsigned stride = (side+15) & ~15u;
        unsigned pixels = stride * ((side+7) & ~7u);
        uint32_t *pal = g + 32 + pixels/4;
        unsigned char *dst = (unsigned char *)(g+32);
        g[0]=0x2e47494d; g[1]=0x312e3030; g[2]=0x505350;
        g[4]=2; g[5]=len-16; g[6]=g[7]=16;
        g[8]=3; g[9]=len-32; g[10]=g[11]=16;
        g[12]=4; g[13]=g[14]=pixels+80; g[15]=16;
        g[16]=48; g[17]=0x10005; g[18]=(side<<16)|side;
        g[19]=0x100008; g[20]=0x20008;
        g[22]=48; g[23]=64; g[24]=64+pixels;
        g[26]=0x10001; g[27]=0x10003; g[28]=64;
        pal[0]=5; pal[1]=pal[2]=1104; pal[3]=16;
        pal[4]=48; pal[5]=3; pal[6]=0x10100;
        pal[7]=0x100020; pal[8]=0x20001;
        pal[10]=48; pal[11]=64; pal[12]=1088;
        pal[14]=0x10002; pal[15]=0x10003; pal[16]=64;
        for (unsigned i=0; i<256; ++i) {
            unsigned rgb = k==SHADE ? 0 : (i<128 ? 0xffffff : 0x47b8ff);
            pal[20+i] = rgb | (((i&127)*255/127)<<24);
        }
        for (unsigned y=0; y<side; ++y)
            for (unsigned x=0; x<side; ++x) {
                unsigned ix=(y/8)*stride*8 + (x/16)*128 + (y%8)*16 + x%16;
                dst[ix]=(unsigned char)tile_sample(2*(int)x+1-(int)side,2*(int)y+1-(int)side,k);
            }
    }
}
#endif
