/* sx_trng on STM32H5: CubeMX handle hrng (Core/Src/rng.c), HAL polling. */
#include "sx_platform_config.h"

#if STM32H5_PLATFORM

#include "stm32h5xx_hal.h"

#ifdef HAL_RNG_MODULE_ENABLED

#include <string.h>
#include "rng.h"
#include "sx_trng.h"

static void wipe(void *p, size_t n)
{
    volatile uint8_t *v = (volatile uint8_t *)p;
    while (n--) {
        *v++ = 0U;
    }
}

bool sx_trng_read(uint8_t *out, size_t len)
{
    size_t done = 0U;
    uint32_t word = 0U;

    if (out == NULL) {
        return false;
    }
    while (done < len) {
        /* The HAL rejects a word when SEIS is set; SECS (current seed error) is checked here too. */
        if (HAL_RNG_GenerateRandomNumber(&hrng, &word) != HAL_OK ||
            __HAL_RNG_GET_FLAG(&hrng, RNG_FLAG_SECS) != RESET) {
            wipe(&word, sizeof word);
            wipe(out, len);
            /* Restart the peripheral so that a later call can succeed. */
            (void)HAL_RNG_DeInit(&hrng);
            __HAL_UNLOCK(&hrng);
            (void)HAL_RNG_Init(&hrng);
            return false;
        }
        size_t n = len - done;
        if (n > sizeof word) {
            n = sizeof word;
        }
        memcpy(out + done, &word, n);
        done += n;
    }
    wipe(&word, sizeof word);
    return true;
}

#endif /* HAL_RNG_MODULE_ENABLED */
#endif /* STM32H5_PLATFORM */