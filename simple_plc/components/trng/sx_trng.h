/* True random numbers. Chip-independent contract; the chip driver lives in platforms/. */
#ifndef SX_TRNG_H
#define SX_TRNG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Fills out[0..len-1] with hardware random bytes.
 * false = hardware error: out is wiped to zero and MUST NOT be used.
 * Call from one task only. */
bool sx_trng_read(uint8_t *out, size_t len);

#endif /* SX_TRNG_H */