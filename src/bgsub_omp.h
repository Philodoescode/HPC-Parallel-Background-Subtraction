#pragma once
#include <math.h>
#include <stdlib.h>
#include <omp.h>

/*
 * OpenMP background subtraction.
 * Same algorithm and same loop order as bgsub_seq: the only difference is
 * the "#pragma omp parallel for" lines, which split the pixel loops among threads.
 * The output images are exactly the same as the sequential version.
 *
 *   frames : M grayscale frames of N pixels each, stored one after another
 *            (frame m starts at frames + m*N)
 *   target : the frame we build the foreground mask from (N pixels)
 *   TH     : threshold for the mask
 *   bg     : output, Estimated Background image (N pixels)
 *   mask   : output, Foreground Mask image (N pixels, 0 or 255)
 */
static void bgsub_omp(const unsigned char* frames, int M, int N,
                      const unsigned char* target, float TH,
                      unsigned char* bg, unsigned char* mask)
{
    /* sum[i] = pixel i added over all M frames.
       int is enough: the largest sum is 255 * M. */
    int* sum = (int*)calloc(N, sizeof(int));

    if (sum == NULL) {
        return;
    }

    /* Step 1a: add every frame into sum[].
       Frame loop outside (same as seq), pixel loop inside is split among threads.
       Each thread reads its own part of the frame in order, and no two threads
       write the same sum[i], so there is no race.
       "simd" also lets each thread use SIMD instructions on its part: without it,
       gcc -O2 vectorizes the sequential loop but not this one (it cannot prove
       that sum[] and the frame do not overlap), and each thread runs ~2x slower. */
    for (int m = 0; m < M; m++) {
        const unsigned char* frame = frames + (size_t)m * N;

        #pragma omp parallel for simd
        for (int i = 0; i < N; i++) {
            sum[i] += frame[i];
        }
    }

    #pragma omp parallel for
    for (int i = 0; i < N; i++) {
        /* Step 1b: background = mean of the M frames */
        float B = (float)sum[i] / M;
        bg[i] = (unsigned char)(B + 0.5f);  /* round to nearest for saving */

        /* Step 2: foreground if |B - target| > TH */
        mask[i] = (fabsf(B - target[i]) > TH) ? 255 : 0;
    }

    free(sum);
}
