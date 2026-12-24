/* natfont_host.c -- PC simulator, G80 build: the camera font's outlines from a table instead of the firmware's DigiType
 * engine. Included by src/natfont.c under CUBE_HOST. The table (out/sim/camfont.bin, or $CAMFONT) is made by
 * tools/fontprobe/simfont.py from the G80 firmware image; without it host_has() says no and gfx.c draws Barlow.
 * host_t2p() feeds natfont.c's own outline hook (nf_append_c) as the engine does: one call per letter, coordinates as
 * float bits, pen moved by each letter's advance. Pointers pass as u32: the simulator is linked non-PIE, below 4 GB. */
#include <stdio.h>
#include <stdlib.h>
static u8 host_db[8 << 20]; static u32 host_off[4096], host_cp[4096]; static int host_n = -1;
static u32 host_co[4096];
static void host_load(void)
{
    if (host_n >= 0) return;
    host_n = 0; const char *p = getenv("CAMFONT"); FILE *f = fopen(p ? p : "out/sim/camfont.bin", "rb"); if (!f) return;
    size_t len = fread(host_db, 1, sizeof host_db, f); fclose(f);
    if (len < 8 || host_db[0] != 'N' || host_db[1] != 'F' || host_db[2] != 'S' || host_db[3] != '1') return;
    u32 n = *(u32 *)(host_db + 4), o = 8;
    for (u32 i = 0; i < n && i < 4096 && o + 16 <= len; i++) {
        u32 *h = (u32 *)(host_db + o); host_cp[i] = h[0]; host_off[i] = o;
        o += 16 + ((h[1] + 3) & ~3u) + 4 * h[2]; host_n = (int)i + 1;
    }
}
static const u32 *host_find(u32 cp)
{
    host_load(); int lo = 0, hi = host_n;
    while (lo < hi) { int k = (lo + hi) >> 1; if (cp < host_cp[k]) hi = k; else if (cp > host_cp[k]) lo = k + 1; else return (const u32 *)(host_db + host_off[k]); }
    return 0;
}
static int host_has(u32 cp) { return host_find(cp) != 0; }
static u32 host_t2p(const u16 *codes, int n)
{
    float pen = 0;
    for (int i = 0; i < n; i++) {
        const u32 *h = host_find(codes[i]); if (!h) return 1;
        u32 nseg = h[1], nco = h[2]; float adv; memcpy(&adv, &h[3], 4);
        const u8 *seg = (const u8 *)(h + 4); const float *co = (const float *)(seg + ((nseg + 3) & ~3u));
        if (nseg > 1 && nco <= 4096) {
            for (u32 k = 0, c = 0; k < nseg; k++) {               /* x coordinates move with the pen */
                int m = seg[k] == 2 || seg[k] == 4 ? 1 : seg[k] == 10 ? 2 : 0;
                for (int j = 0; j < m; j++, c += 2) { float x = co[c] + pen, y = co[c + 1]; memcpy(&host_co[c], &x, 4); memcpy(&host_co[c + 1], &y, 4); }
            }
            u32 r[6] = { 0, nseg, (u32)(unsigned long)seg, (u32)(unsigned long)host_co, 0, NF_ENG_LO };
            nf_append_c(r);
        }
        pen += adv;
    }
    return 0;
}
