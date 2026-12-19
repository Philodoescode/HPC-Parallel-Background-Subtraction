#pragma once
#include <math.h>
#include <stdlib.h>
#include <omp.h>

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
