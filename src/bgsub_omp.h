
#pragma once
#include <math.h>
#include <stdlib.h>
#include <omp.h>

static void bgsub_omp(const unsigned char* frames, int M, int N,
                      const unsigned char* target, float TH,
                      unsigned char* bg, unsigned char* mask)
{
    int* sum = (int*)calloc(N, sizeof(int));

    if (sum == NULL) {
    return;
}
    #pragma omp parallel for
    for (int i = 0; i < N; i++) {
        int s = 0;

        for (int m = 0; m < M; m++) {
            s += frames[(size_t)m * N + i];
        }

        sum[i] = s;
    }

    #pragma omp parallel for
    for (int i = 0; i < N; i++) {
        float B = (float)sum[i] / M;

        bg[i] = (unsigned char)(B + 0.5f);

        mask[i] = (fabsf(B - target[i]) > TH) ? 255 : 0;
    }

    free(sum);
}
