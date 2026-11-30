#pragma once
#include <math.h>
#include <stdlib.h>

/*
 * Sequential background subtraction (the reference version).
 * The OpenMP and MPI versions must give exactly the same images (see README).
 *
 *   frames : M grayscale frames of N pixels each, stored one after another
 *            (frame m starts at frames + m*N)
 *   target : the frame we build the foreground mask from (N pixels)
 *   TH     : threshold for the mask
 *   bg     : output, Estimated Background image (N pixels)
 *   mask   : output, Foreground Mask image (N pixels, 0 or 255)
 */
static void bgsub_seq(const unsigned char* frames, int M, int N,
                      const unsigned char* target, float TH,
                      unsigned char* bg, unsigned char* mask)
{
    int i, m;

    /* sum[i] = pixel i added over all M frames.
       int is enough: the largest sum is 255 * M. */
    int* sum = (int*)calloc(N, sizeof(int));

    /* Step 1a: add every frame into sum[].
       Frame loop outside, pixel loop inside, so memory is read in order
       (about 5-15x faster than the pixel-outer order on our data). */
    for (m = 0; m < M; m++) {
        const unsigned char* frame = frames + (size_t)m * N;
        for (i = 0; i < N; i++)
            sum[i] += frame[i];
    }

    for (i = 0; i < N; i++) {
        /* Step 1b: background = mean of the M frames */
        float B = (float)sum[i] / M;
        bg[i] = (unsigned char)(B + 0.5f);  /* round to nearest for saving */

        /* Step 2: foreground if |B - target| > TH */
        mask[i] = (fabsf(B - target[i]) > TH) ? 255 : 0;
    }

    free(sum);
}
