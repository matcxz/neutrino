#ifndef RA_SNAP_H
#define RA_SNAP_H

/* xeRAbora wire protocol: memory-snapshot layout.
 * Copied from hacan359/xerabora/protocol/ra_snap.h (xeRAbora 3.0.0).
 */

#define RA_SNAP_MAGIC 0x52415331 /* "RAS1" */

#include "ra_watch.h"

/* Snapshot header, 72 bytes; a transfer is rounded up to 16 (quadword
 * moves). The values follow, packed back to back in watch-list order.
 * Addresses are not sent: the PC client generated the watch list and
 * knows the order.
 *
 * Tear protection: the sequence number seq is repeated in a trailer word
 * placed AFTER the values (RA_SNAP_TRAILER_OFF). A reader that assembles
 * the snapshot from a shared buffer reads seq from the header, copies the
 * values, then checks the trailer against the header; a mismatch means the
 * snapshot was overwritten mid-copy and should be skipped. */
struct ra_snap
{
    unsigned int magic;    /* RA_SNAP_MAGIC */
    unsigned int seq;      /* increments every frame; written first */
    unsigned int frames;   /* EE frame counter since launch */
    unsigned int dma_skip; /* frames skipped: previous DMA still in flight */
    unsigned int dma_fail; /* sceSifSetDma failures */
    unsigned int count;    /* entries in the watch list */
    unsigned int bytes;    /* bytes of values that follow */
    unsigned int seq_end;  /* copy of seq (header only; see the trailer) */
    /* Serial of the running game, e.g. "SLUS_210.65". */
    char game_id[16];
    /* COP0 Count ticks spent reading the values, and ticks between the
     * last two VBLANKs. */
    unsigned int read_cycles;
    unsigned int frame_cycles;
    /* The agent's buffer is `slots` equal slots, `stride` bytes apart.
     * 0 or 1: one buffer. */
    unsigned int slots;
    unsigned int stride;
    unsigned int pad[1];
    /* Whole snapshots go out this many frames apart at least. */
    unsigned int whole_every;
    /* followed by `bytes` bytes of values, then the trailer word */
};

#define RA_SNAP_HDR ((int)sizeof(struct ra_snap))

/* Offset of the trailer word (a copy of seq) after the values, 4-aligned. */
#define RA_SNAP_TRAILER_OFF(bytes) (RA_SNAP_HDR + (((bytes) + 3) & ~3))

/* Transfer size, trailer included, rounded up to 16. */
#define RA_SNAP_DMA_SIZE(bytes) ((RA_SNAP_TRAILER_OFF(bytes) + 4 + 15) & ~15)

/* Buffer size on both sides: the largest transfer, rounded up to a
 * 64-byte cache line. */
#define RA_SNAP_TOTAL_FOR(bytes) ((RA_SNAP_DMA_SIZE(bytes) + 63) & ~63)
#define RA_SNAP_TOTAL            RA_SNAP_TOTAL_FOR(RA_SNAP_MAX_BYTES)

#endif /* RA_SNAP_H */
