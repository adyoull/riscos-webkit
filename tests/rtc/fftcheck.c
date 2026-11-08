/* riscos-webkit: FFmpeg's av_tx real FFTs as Web Audio uses them
 * (FFTFrameRISCOS.cpp: the packed layout, the inverse scaled by 1/N), on
 * RISC OS with riscos-ffmpeg's libavutil. Prints a round trip, forward
 * values and an FFT convolution of two deltas, and PASS or FAIL.
 *
 * Copyright (c) 2026 Andrew Youll. BSD-2-Clause. */
#include <libavutil/tx.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define N 256
static AVTXContext *fwd, *inv;
static av_tx_fn ffwd, finv;
static float cplx[(N / 2 + 1) * 2];

static void fft(const float *in, float *re, float *im)
{
    ffwd(fwd, cplx, (void *) in, sizeof(float));
    for (int i = 0; i < N / 2; i++) { re[i] = cplx[2 * i]; im[i] = cplx[2 * i + 1]; }
    im[0] = cplx[N];
}

static void ifft(const float *re, const float *im, float *out)
{
    cplx[0] = re[0]; cplx[1] = 0;
    for (int i = 1; i < N / 2; i++) { cplx[2 * i] = re[i]; cplx[2 * i + 1] = im[i]; }
    cplx[N] = im[0]; cplx[N + 1] = 0;
    finv(inv, out, cplx, sizeof(AVComplexFloat));
}

int main(void)
{
    float s1 = 1.0f, s2 = 1.0f / N;
    int fails = 0;
    printf("av_tx_init forward %d, inverse %d\n",
        av_tx_init(&fwd, &ffwd, AV_TX_FLOAT_RDFT, 0, N, &s1, AV_TX_UNALIGNED),
        av_tx_init(&inv, &finv, AV_TX_FLOAT_RDFT, 1, N, &s2, AV_TX_UNALIGNED));

    float x[N], y[N], re[N / 2], im[N / 2];
    for (int i = 0; i < N; i++) x[i] = sinf(i * 0.37f) + (i % 7) * 0.1f;
    fft(x, re, im); ifft(re, im, y);
    float err = 0; for (int i = 0; i < N; i++) err = fmaxf(err, fabsf(y[i] - x[i]));
    printf("round trip: largest error %g (x[5] %f, back %f)\n", err, x[5], y[5]);
    if (err > 1e-4) fails++;

    /* A delta of 1 at 0: every bin 1 */
    memset(x, 0, sizeof x); x[0] = 1;
    fft(x, re, im);
    printf("delta at 0: re[0] %f (DC), im[0] %f (Nyquist), re[1] %f im[1] %f re[64] %f\n", re[0], im[0], re[1], im[1], re[64]);
    if (fabsf(re[0] - 1) > 1e-5 || fabsf(im[0] - 1) > 1e-5 || fabsf(re[1] - 1) > 1e-5) fails++;

    /* Convolution, as FFTConvolver: 0.5 at 100 (kernel) times 1 at 10,
       padded to N: 0.5 at 110 */
    float kre[N / 2], kim[N / 2], k[N];
    memset(k, 0, sizeof k); k[100] = 0.5f;
    fft(k, kre, kim);
    memset(x, 0, sizeof x); x[10] = 1;
    fft(x, re, im);
    float r0 = re[0] * kre[0], i0 = im[0] * kim[0];
    for (int i = 0; i < N / 2; i++) {
        float a = re[i] * kre[i] - im[i] * kim[i], b = re[i] * kim[i] + im[i] * kre[i];
        re[i] = a; im[i] = b;
    }
    re[0] = r0; im[0] = i0;
    ifft(re, im, y);
    int peak = 0; for (int i = 0; i < N; i++) if (fabsf(y[i]) > fabsf(y[peak])) peak = i;
    printf("convolution: %f at %d (0.5 at 110 expected)\n", y[peak], peak);
    if (peak != 110 || fabsf(y[peak] - 0.5f) > 1e-4) fails++;

    printf(fails ? "FAIL (%d)\n" : "PASS\n", fails);
    return fails != 0;
}
