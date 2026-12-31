/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/* TLSSpeed: how fast Mbed TLS's calculations are on this machine, without
   the network. About three seconds, single-tasking. The parts of a TLS 1.3
   handshake (one key made and one shared secret agreed on X25519, then two
   or three signatures checked) and the ciphers on 16 KB records.
   Built by build/build-pi-tests.sh; `TLSSpeed > file`. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <mbedtls/chachapoly.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecdsa.h>
#include <mbedtls/ecdh.h>
#include <mbedtls/entropy.h>
#include <mbedtls/gcm.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha256.h>

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context rnd;
static unsigned char in[16384], out[16384], tag[16], iv[12], key[32];

#define TIMES(ms, what) do { double t_ = now_ms(), e_; int n_ = 0; do { what; n_++; } while ((e_ = now_ms() - t_) < ms); each = e_ / n_; } while (0)

static void cipher(const char *name, double each)
{
    printf("%-24s %7.1f MB/s\n", name, 16384 / each * 1000 / 1048576);
}

static void curve(const char *name, mbedtls_ecp_group_id id, int sign)
{
    double each;
    mbedtls_ecp_group g; mbedtls_mpi d, z, r, s; mbedtls_ecp_point q;
    unsigned char hash[48] = { 1, 2, 3 };
    int bad = 0;
    mbedtls_ecp_group_init(&g); mbedtls_ecp_point_init(&q);
    mbedtls_mpi_init(&d); mbedtls_mpi_init(&z); mbedtls_mpi_init(&r); mbedtls_mpi_init(&s);
    bad |= mbedtls_ecp_group_load(&g, id);
    if (!sign) {
        TIMES(150, bad |= mbedtls_ecp_gen_keypair(&g, &d, &q, mbedtls_ctr_drbg_random, &rnd));
        printf("%-24s %7.2f ms\n", name, each);
        TIMES(150, bad |= mbedtls_ecdh_compute_shared(&g, &z, &q, &d, mbedtls_ctr_drbg_random, &rnd));
        printf("%-24s %7.2f ms\n", "  shared secret", each);
    } else {
        bad |= mbedtls_ecp_gen_keypair(&g, &d, &q, mbedtls_ctr_drbg_random, &rnd);
        bad |= mbedtls_ecdsa_sign(&g, &r, &s, &d, hash, sizeof hash, mbedtls_ctr_drbg_random, &rnd);
        TIMES(200, bad |= mbedtls_ecdsa_verify(&g, hash, sizeof hash, &q, &r, &s));
        printf("%-24s %7.2f ms\n", name, each);
    }
    if (bad)
        printf("  FAILED\n");
}

int main(void)
{
    double each;
    static mbedtls_gcm_context gcm;
    static mbedtls_chachapoly_context cc;
    static unsigned char hash[32];

    mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&rnd);
    if (mbedtls_ctr_drbg_seed(&rnd, mbedtls_entropy_func, &entropy, NULL, 0)) {
        printf("no random numbers\n");
        return 1;
    }
    for (int bits = 128; bits <= 256; bits += 128) {
        mbedtls_gcm_init(&gcm); mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, bits);
        TIMES(200, mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_DECRYPT, sizeof in, iv, 12, NULL, 0, in, out, 16, tag));
        cipher(bits == 128 ? "AES-128-GCM" : "AES-256-GCM", each);
        mbedtls_gcm_free(&gcm);
    }
    mbedtls_chachapoly_init(&cc); mbedtls_chachapoly_setkey(&cc, key);
    TIMES(200, mbedtls_chachapoly_encrypt_and_tag(&cc, sizeof in, iv, NULL, 0, in, out, tag));
    cipher("ChaCha20-Poly1305", each);
    TIMES(100, mbedtls_sha256(in, sizeof in, hash, 0));
    cipher("SHA-256", each);
    curve("X25519 key", MBEDTLS_ECP_DP_CURVE25519, 0);
    curve("P-256 key", MBEDTLS_ECP_DP_SECP256R1, 0);
    curve("P-256 signature checked", MBEDTLS_ECP_DP_SECP256R1, 1);
    curve("P-384 signature checked", MBEDTLS_ECP_DP_SECP384R1, 1);
    {   /* RSA with a 2048-bit modulus and e = 65537: the public operation */
        mbedtls_mpi n, e, x, y, rr;
        mbedtls_mpi_init(&n); mbedtls_mpi_init(&e); mbedtls_mpi_init(&x); mbedtls_mpi_init(&y); mbedtls_mpi_init(&rr);
        mbedtls_mpi_fill_random(&n, 256, mbedtls_ctr_drbg_random, &rnd);
        mbedtls_mpi_set_bit(&n, 0, 1); mbedtls_mpi_set_bit(&n, 2047, 1);
        mbedtls_mpi_lset(&e, 65537);
        mbedtls_mpi_fill_random(&x, 255, mbedtls_ctr_drbg_random, &rnd);
        TIMES(150, mbedtls_mpi_exp_mod(&y, &x, &e, &n, &rr));
        printf("%-24s %7.2f ms\n", "RSA-2048 checked", each);
    }
    return 0;
}
