/* sx_hash on STM32H5: CubeMX handle hhash (Core/Src/hash.c), HAL polling. */
#include "sx_platform_config.h"

#if STM32H5_PLATFORM

#include "stm32h5xx_hal.h"

#ifdef HAL_HASH_MODULE_ENABLED

#include <string.h>
#include "hash.h"
#include "sx_hash.h"

#define HASH_TIMEOUT_MS 100U

bool sx_sha256(const uint8_t *msg, size_t msg_len, uint8_t digest[SX_SHA256_SIZE])
{
    HASH_ConfigTypeDef cfg;
    bool ok = false;

    if (digest == NULL) {
        return false;
    }
    if (msg != NULL && msg_len != 0U && HAL_HASH_GetConfig(&hhash, &cfg) == HAL_OK) {
        cfg.DataType  = HASH_BYTE_SWAP;
        cfg.Algorithm = HASH_ALGOSELECTION_SHA256;

        ok = HAL_HASH_SetConfig(&hhash, &cfg) == HAL_OK &&
             HAL_HASH_Start(&hhash, msg, (uint32_t)msg_len, digest, HASH_TIMEOUT_MS) == HAL_OK;
    }
    if (!ok) {
        memset(digest, 0, SX_SHA256_SIZE);
        /* Restart the peripheral so that a later call can succeed. */
        (void)HAL_HASH_DeInit(&hhash);
        (void)HAL_HASH_Init(&hhash);
    }
    return ok;
}

bool sx_hmac_sha256(const uint8_t *key, size_t key_len,
                    const uint8_t *msg, size_t msg_len,
                    uint8_t mac[SX_SHA256_SIZE])
{
    HASH_ConfigTypeDef cfg;
    bool ok = false;

    if (mac == NULL) {
        return false;
    }
    if (key != NULL && msg != NULL && key_len != 0U && msg_len != 0U &&
        HAL_HASH_GetConfig(&hhash, &cfg) == HAL_OK) {
        cfg.DataType  = HASH_BYTE_SWAP;
        cfg.Algorithm = HASH_ALGOSELECTION_SHA256;
        cfg.pKey      = (uint8_t *)key;   /* the HAL only reads it */
        cfg.KeySize   = (uint32_t)key_len;

        ok = HAL_HASH_SetConfig(&hhash, &cfg) == HAL_OK &&
             HAL_HASH_HMAC_Start(&hhash, msg, (uint32_t)msg_len, mac, HASH_TIMEOUT_MS) == HAL_OK;

        /* Do not keep a pointer to the caller's key. */
        cfg.pKey    = NULL;
        cfg.KeySize = 0U;
        (void)HAL_HASH_SetConfig(&hhash, &cfg);
    }
    if (!ok) {
        memset(mac, 0, SX_SHA256_SIZE);
        /* Restart the peripheral so that a later call can succeed. */
        (void)HAL_HASH_DeInit(&hhash);
        (void)HAL_HASH_Init(&hhash);
    }
    return ok;
}

#endif /* HAL_HASH_MODULE_ENABLED */
#endif /* STM32H5_PLATFORM */