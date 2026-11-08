/*
 * mbedTLS on RISC OS: its entropy source, the CryptRandom module, through
 * UnixLib's /dev/urandom (which loads the module if it isn't running).
 * mbedTLS has no platform entropy for RISC OS (MBEDTLS_NO_PLATFORM_ENTROPY),
 * so it asks this (MBEDTLS_ENTROPY_HARDWARE_ALT).
 *
 * Copyright (c) 2026 Andrew Youll. Apache-2.0, as mbedTLS.
 */
#include <stddef.h>
#include <stdio.h>

int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    FILE *f = fopen("/dev/urandom", "rb");
    size_t n = 0;
    (void) data;
    if (f) {
        setbuf(f, NULL);
        n = fread(output, 1, len, f);
        fclose(f);
    }
    *olen = n;
    return n == len ? 0 : -0x003D; /* MBEDTLS_ERR_ENTROPY_SOURCE_FAILED */
}

/* Milliseconds for TLS 1.3's ticket ages (MBEDTLS_PLATFORM_MS_TIME_ALT):
   mbedTLS knows no clock on RISC OS. */
#include <stdint.h>
#include <time.h>

int64_t mbedtls_ms_time(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t) ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
