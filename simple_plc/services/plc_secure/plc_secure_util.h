/* Small helpers shared by the plc_secure modules. */
#ifndef PLC_SECURE_UTIL_H
#define PLC_SECURE_UTIL_H

#include <stddef.h>
#include <stdint.h>

/* Zeroes secrets; volatile so the compiler cannot drop the writes. */
static inline void plc_secure_wipe(void *p, size_t len)
{
    volatile uint8_t *v = (volatile uint8_t *)p;
    while (len--) *v++ = 0U;
}

/* 1 if equal. Run time does not depend on where the buffers differ. */
static inline int plc_secure_equal(const uint8_t *a, const uint8_t *b, size_t len)
{
    uint8_t diff = 0U;
    for (size_t i = 0; i < len; i++) diff |= (uint8_t)(a[i] ^ b[i]);
    return diff == 0U;
}

#endif
