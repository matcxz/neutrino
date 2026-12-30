#ifndef RAHASH_H
#define RAHASH_H

#include <stdint.h>

/* Hash a PS2 ISO image the xeRAbora way: MD5(bootname || boot ELF).
 * Returns 0 and writes 32 hex digits + NUL into out33, or -1. */
int ra_hash_iso(const char *iso_path, char out33[33]);

#endif /* RAHASH_H */
