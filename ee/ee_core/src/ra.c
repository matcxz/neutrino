/*
  RetroAchievements (xeRAbora): EE side.

  RA_Init installs a VBlank handler that builds one snapshot per frame
  into eec.raSnapBuf, from the watch list the loader placed in eec.raWatch.
  The IOP raagent module ships that snapshot to the PC client over UDP.

  Direct values only in this revision: pointer chains (RAN2), patches
  (RAX1) and changes-only (RA1D) are not implemented. The snapshot still
  reports its byte count, so a client that knows the set accepts it.
*/

#include <string.h>

#include <intrman.h>
#include <tamtypes.h>

#include "ra.h"
#include "ra_snap.h"

static unsigned int ra_seq;
static unsigned int ra_frames;

static unsigned int ra_read_count(void)
{
    unsigned int count;
    __asm__ volatile ("mfc0 %0, $9, 0" : "=r"(count));
    return count;
}

#define RA_UNCACHED(addr) \
    ((volatile void *)(((uintptr_t)(addr) & 0x1FFFFFFF) | 0x20000000))

void RA_OnVblank(void)
{
    struct ra_snap *s = (struct ra_snap *)eec.raSnapBuf;
    const struct ra_watch_file *wl = (const struct ra_watch_file *)eec.raWatch;
    const unsigned int *ent;
    unsigned char *val;
    unsigned int count, i, bytes;
    unsigned int start;

    ra_frames++;
    start = ra_read_count();

    s->magic = RA_SNAP_MAGIC;
    s->seq = ++ra_seq;
    s->frames = ra_frames;
    s->seq_end = ra_seq;

    count = eec.raWatchCount;
    if (count > RA_WATCH_MAX)
        count = RA_WATCH_MAX;

    ent = (const unsigned int *)(wl + 1);
    val = (unsigned char *)(s + 1);
    bytes = 0;

    for (i = 0; i < count; i++) {
        unsigned int e = ent[i];
        unsigned int size = RA_WATCH_SIZE(e);
        unsigned int addr = RA_WATCH_ADDR(e);
        const volatile void *p = RA_UNCACHED(addr);
        unsigned int v;

        if (size == 1)
            v = *(const volatile unsigned char *)p;
        else if (size == 2)
            v = *(const volatile unsigned short *)p;
        else
            v = *(const volatile unsigned int *)p;

        memcpy(val, &v, size);
        val += size;
        bytes += size;
    }

    s->count = count;
    s->bytes = bytes;
    s->read_cycles = ra_read_count() - start;

    /* trailer: a copy of seq after the values, 4-aligned */
    *(unsigned int *)((unsigned int)(val + 3) & ~3) = ra_seq;

    s->dma_skip = 0;
    s->dma_fail = 0;
    s->slots = 0;
    s->stride = 0;
    s->pad[0] = 0;
    s->whole_every = 1;

    if (eec.GameID[0] != '\0')
        memcpy(s->game_id, eec.GameID, sizeof(s->game_id));
    else
        memset(s->game_id, 0, sizeof(s->game_id));
}

void RA_Init(void)
{
    if (eec.raWatch == NULL || eec.raSnapBuf == NULL)
        return;

    AddIntcHandler(INTC_VBLANK_E, RA_OnVblank, NULL);
    EnableIntc(INTC_VBLANK);
}
