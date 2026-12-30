#ifndef RA_WATCH_H
#define RA_WATCH_H

/* xeRAbora wire protocol: the watch list and snapshot layout.
 * Copied from hacan359/xerabora/protocol/ra_watch.h (xeRAbora 3.0.0).
 */

#define RA_WATCH_MAGIC   0x4C574152 /* "RAWL" little-endian */
#define RA_WATCH_VERSION 1

/* Entry ceiling. The list lives behind the IOP modules in module storage,
 * sized to the set; this number costs nothing until a set uses it. */
#define RA_WATCH_MAX 4096

/* One packet carries 1472 bytes: 1500 MTU minus 20 IP minus 8 UDP,
 * the limit without fragmentation. */
#define RA_SNAP_HEAD_BYTES 191

/* Bytes of values in one packet. */
#define RA_SNAP_CHUNK_BYTES (1472 - RA_SNAP_HEAD_BYTES)

/* Packets per snapshot. The wire carries at most RA_SNAP_PARTS_PER_FRAME
 * parts a frame; a longer snapshot goes every second or third frame. */
#define RA_SNAP_PARTS           9
#define RA_SNAP_PARTS_PER_FRAME 3

#define RA_SNAP_MAX_BYTES (RA_SNAP_CHUNK_BYTES * RA_SNAP_PARTS)

/* Changes only: a snapshot of more than RA_SNAP_PARTS_PER_FRAME parts
 * goes as its changed blocks, tag "RA1D". */
#define RA_CHG_BLOCK       32
#define RA_CHG_HEAD        8
#define RA_CHG_PER_PART    ((RA_SNAP_CHUNK_BYTES - RA_CHG_HEAD) / (RA_CHG_BLOCK + 2))
#define RA_CHG_PARTS       RA_SNAP_PARTS_PER_FRAME
#define RA_CHG_WHOLE_EVERY 60
#define RA_CHG_BLOCKS_MAX  ((RA_SNAP_MAX_BYTES + RA_CHG_BLOCK - 1) / RA_CHG_BLOCK)

/* A watch list entry packs into one word: the address in the low 28 bits
 * (the PS2 memory map ends at 0x02003FFF, which fits with room to spare)
 * and the read size in the high four. */
#define RA_WATCH_ADDR(e)          ((e)&0x0FFFFFFF)
#define RA_WATCH_SIZE(e)          ((e) >> 28)
#define RA_WATCH_PACK(addr, size) (((unsigned int)(size) << 28) | ((addr)&0x0FFFFFFF))

/* Watch list file header. count words follow. */
struct ra_watch_file
{
    unsigned int magic;   /* RA_WATCH_MAGIC */
    unsigned int version; /* RA_WATCH_VERSION */
    unsigned int count;   /* entries that follow */
    unsigned int bytes;   /* snapshot size in bytes: sum of the entry sizes */
};

/* Pointer chains: an optional tail after the direct entries.
 * struct ra_watch_file
 *   unsigned int entries[count]   direct addresses
 *   struct ra_node_file (only if more bytes follow)
 *   struct ra_node nodes[count]
 *   struct ra_hash_file (image hash, 32 hex)
 *   struct ra_patch_file + struct ra_patch patches[count] (optional)
 */
#define RA_NODE_MAGIC 0x324E4152 /* "RAN2" little-endian */
#define RA_NODE_MAX   1440
#define RA_NODE_PAIR_BYTES 8

struct ra_node_file
{
    unsigned int magic; /* RA_NODE_MAGIC */
    unsigned int count; /* nodes that follow */
};

struct ra_node
{
    unsigned int w;      /* parent index, from_node flag, read size, shift, width */
    unsigned int offset; /* added after scaling */
    unsigned int scale;  /* multiplies the bits taken from the parent */
};

#define RA_NODE_PARENT(w)    ((w)&0x0FFF)
#define RA_NODE_FROM_NODE(w) (((w) >> 12) & 1)
#define RA_NODE_SIZE(w)      (((w) >> 13) & 7)
#define RA_NODE_SHIFT(w)     (((w) >> 16) & 31)
#define RA_NODE_WIDTH(w)     (((w) >> 21) & 63)

/* Image hash closing the file: 32 hex digits without a terminator. */
#define RA_HASH_MAGIC 0x31484152 /* "RAH1" little-endian */
#define RA_HASH_LEN   32

struct ra_hash_file
{
    unsigned int magic; /* RA_HASH_MAGIC */
    char hash[RA_HASH_LEN];
};

/* Memory patches: an optional tail after the hash. */
#define RA_PATCH_MAGIC 0x31584152 /* "RAX1" little-endian */
#define RA_PATCH_MAX   1024

struct ra_patch_file
{
    unsigned int magic; /* RA_PATCH_MAGIC */
    unsigned int count; /* low 16: entries that follow; high 16: bit per kind */
};

struct ra_patch
{
    unsigned int w;     /* operation, flags, address */
    unsigned int value; /* what to write, or the condition */
};

#define RA_PATCH_W8   0
#define RA_PATCH_W16  1
#define RA_PATCH_W32  2
#define RA_PATCH_COND 3

#define RA_PATCH_ONCE 0x08000000
#define RA_PATCH_EXT  0x04000000

#define RA_PATCH_OP(w)                 ((w) >> 28)
#define RA_PATCH_ADDR(w)               ((w) & 0x01FFFFFF)
#define RA_PATCH_PACK(op, flags, addr) (((unsigned int)(op) << 28) | (flags) | ((addr) & 0x01FFFFFF))

#endif /* RA_WATCH_H */
