/*
  RetroAchievements (xeRAbora): PS2 image hash, EE side (loader).

  RAQ1 identification needs the image hash: MD5 of (boot name from
  SYSTEM.CNF) || (contents of the boot ELF). The loader already parses
  SYSTEM.CNF to find the boot file; here we read the boot ELF and hash it.

  This is ISO-image only (the common Neutrino case: -dvd=<file.iso>).
  A real disc would need cdrom0: reads, left for a later revision.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>

#include "rahash.h"
#include "eecore_config.h"

/* ---- MD5 ---- */

#define MD5_S 1
#define MD5_S2 2
#define MD5_S3 3
#define MD5_S4 4

static const uint32_t md5_k[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee,
    0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
    0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa,
    0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed,
    0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
    0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
    0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039,
    0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
    0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};

static uint32_t md5_leftrot(uint32_t x, uint32_t c)
{
    return (x << c) | (x >> (32 - c));
}

static void md5_transform(uint32_t state[4], const uint8_t block[64])
{
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t m[16];
    int i;

    for (i = 0; i < 16; i++)
        m[i] = (uint32_t)block[i * 4] | ((uint32_t)block[i * 4 + 1] << 8) |
               ((uint32_t)block[i * 4 + 2] << 16) | ((uint32_t)block[i * 4 + 3] << 24);

    for (i = 0; i < 64; i++) {
        uint32_t f, g;
        if (i < 16) {
            f = (b & c) | ((~b) & d);
            g = i;
        } else if (i < 32) {
            f = (d & b) | ((~d) & c);
            g = (5 * i + 1) % 16;
        } else if (i < 48) {
            f = b ^ c ^ d;
            g = (3 * i + 5) % 16;
        } else {
            f = c ^ (b | (~d));
            g = (7 * i) % 16;
        }
        {
            uint32_t temp = d;
            d = c;
            c = b;
            b = b + md5_leftrot(a + f + md5_k[i] + m[g],
                                (uint32_t[]){7, 12, 17, 22, 5, 9, 14, 20,
                                             4, 11, 16, 23, 6, 10, 15, 21,
                                             3, 7, 11, 19, 4, 9, 14, 20,
                                             2, 7, 11, 16, 4, 9, 14, 20}[i]);
            a = temp;
        }
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}

static void md5_final(uint8_t digest[16], uint32_t state[4], uint64_t bits)
{
    uint8_t pad[64];
    uint32_t msglen[2];
    int i;

    msglen[0] = (uint32_t)bits;
    msglen[1] = (uint32_t)(bits >> 32);

    pad[0] = 0x80;
    memset(pad + 1, 0, 63);
    md5_transform(state, pad);

    if (bits % 512 > 448) {
        memset(pad, 0, 64);
        md5_transform(state, pad);
    }

    memcpy(pad, msglen, 8);
    md5_transform(state, pad);

    for (i = 0; i < 4; i++) {
        digest[i * 4]     = state[i] & 0xFF;
        digest[i * 4 + 1] = (state[i] >> 8) & 0xFF;
        digest[i * 4 + 2] = (state[i] >> 16) & 0xFF;
        digest[i * 4 + 3] = (state[i] >> 24) & 0xFF;
    }
}

static void md5(const uint8_t *data, uint64_t len, uint8_t digest[16])
{
    uint32_t state[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    uint64_t bits = 0;
    uint64_t off = 0;

    while (off + 64 <= len) {
        md5_transform(state, data + off);
        bits += 512;
        off += 64;
    }

    /* tail */
    {
        uint8_t block[64];
        uint64_t rem = len - off;
        memcpy(block, data + off, rem);
        block[rem] = 0x80;
        if (rem + 1 > 56) {
            memset(block + rem + 1, 0, 64 - rem - 1);
            md5_transform(state, block);
            memset(block, 0, 64);
        } else {
            memset(block + rem + 1, 0, 56 - rem - 1);
        }
        {
            uint64_t b = bits + rem * 8;
            memcpy(block + 56, &b, 8);
        }
        md5_transform(state, block);
    }

    md5_final(digest, state, bits + len * 8);
}

/* ---- ISO9660: find SYSTEM.CNF and the boot ELF ---- */

static int iso_read(int fd, uint64_t lba, uint8_t *buf, unsigned int len)
{
    if (lseek64(fd, (off_t)lba * 2048, SEEK_SET) < 0)
        return -1;
    return read(fd, buf, len) == (ssize_t)len ? 0 : -1;
}

/* Volume descriptor at sector 16; root directory record starts at offset 156
 * within the PVD (primary volume descriptor). */
static int iso_find_file(int fd, uint32_t root_lba, const char *name,
                         uint32_t *out_lba, uint32_t *out_size)
{
    uint8_t sec[2048];
    uint32_t dir_lba = root_lba;

    while (1) {
        if (iso_read(fd, dir_lba, sec, 2048) < 0)
            return -1;
        uint32_t off = 0;
        while (off < 2048) {
            uint8_t rlen = sec[off];
            if (rlen == 0) break;
            uint8_t rxa = sec[off + 1];
            uint32_t lba = *(uint32_t *)&sec[off + 2];
            uint32_t size = *(uint32_t *)&sec[off + 10];
            uint8_t fl = sec[off + 25];
            uint8_t fnlen = sec[off + 32];
            const char *fn = (const char *)&sec[off + 33];
            /* skip padding to even */
            uint32_t rec_next = off + rlen;

            if (fnlen > 0 && fn[0] != 0 && fn[0] != 1) {
                char tmp[64];
                uint32_t copy = fnlen < sizeof(tmp) - 1 ? fnlen : sizeof(tmp) - 1;
                memcpy(tmp, fn, copy);
                tmp[copy] = '\0';
                /* strip ";1" */
                char *sc = strchr(tmp, ';');
                if (sc) *sc = '\0';
                if (strcasecmp(tmp, name) == 0) {
                    if (out_lba) *out_lba = lba;
                    if (out_size) *out_size = size;
                    return 0;
                }
                if (fl & 2) {
                    /* subdirectory: recurse (one level, root's children only) */
                }
            }
            off = rec_next;
        }
        break; /* only root directory supported here */
    }
    return -1;
}

/* root directory LBA from PVD: at offset 156, bytes 2-5 (LE) + extent size */
static uint32_t iso_root_lba(int fd)
{
    uint8_t pvd[2048];
    if (iso_read(fd, 16, pvd, 2048) < 0) return 0;
    /* root dir record starts at offset 156 in PVD */
    return *(uint32_t *)&pvd[156 + 2];
}

int ra_hash_iso(const char *iso_path, char out33[33])
{
    int fd = open(iso_path, O_RDONLY);
    if (fd < 0)
        return -1;

    uint8_t syscnf[2048];
    uint32_t syscnf_lba = 0, syscnf_size = 0;
    uint32_t root = iso_root_lba(fd);

    if (root != 0 && iso_find_file(fd, root, "SYSTEM.CNF;1", &syscnf_lba, &syscnf_size) == 0) {
        if (syscnf_size > sizeof(syscnf) - 1)
            syscnf_size = sizeof(syscnf) - 1;
        if (iso_read(fd, syscnf_lba, syscnf, syscnf_size) < 0) {
            close(fd);
            return -1;
        }
        syscnf[syscnf_size] = '\0';
    } else {
        close(fd);
        return -1;
    }

    /* Parse BOOT2=cdrom0:\NAME.EXT;1 -> boot name */
    char *boot2 = strstr((char *)syscnf, "BOOT2");
    if (!boot2) boot2 = strstr((char *)syscnf, "boot2");
    char bootname[64] = {0};
    if (boot2) {
        char *eq = strchr(boot2, '=');
        if (eq) {
            eq++;
            while (*eq == ' ' || *eq == '\\' || *eq == '/') eq++;
            char *end = eq;
            while (*end && *end != ';' && *end != '\r' && *end != '\n' &&
                   *end != ' ' && *end != 0x1a) end++;
            uint32_t n = end - eq;
            if (n > sizeof(bootname) - 1) n = sizeof(bootname) - 1;
            memcpy(bootname, eq, n);
            bootname[n] = '\0';
        }
    }

    uint32_t boot_lba = 0, boot_size = 0;
    if (bootname[0] != '\0') {
        iso_find_file(fd, root, bootname, &boot_lba, &boot_size);
    }
    if (boot_lba == 0 || boot_size == 0) {
        close(fd);
        return -1;
    }

    uint8_t *boot = malloc(boot_size);
    if (!boot) {
        close(fd);
        return -1;
    }
    if (iso_read(fd, boot_lba, boot, boot_size) < 0) {
        free(boot);
        close(fd);
        return -1;
    }
    close(fd);

    /* hash = MD5(bootname || boot contents) */
    uint64_t len = strlen(bootname);
    uint8_t digest[16];
    {
        uint8_t *buf = malloc(len + boot_size);
        if (!buf) { free(boot); return -1; }
        memcpy(buf, bootname, len);
        memcpy(buf + len, boot, boot_size);
        md5(buf, len + boot_size, digest);
        free(buf);
    }
    free(boot);

    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out33[i * 2]     = hex[(digest[i] >> 4) & 0xF];
        out33[i * 2 + 1] = hex[digest[i] & 0xF];
    }
    out33[32] = '\0';
    return 0;
}
