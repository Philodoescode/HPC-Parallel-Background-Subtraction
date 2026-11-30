/*
 * Sequential background subtraction.
 * usage: seq <frame_pattern> <M> <target_index 1..M> <TH> <out_dir>
 *   e.g. seq datasets/highway/in%06d.jpg 300 150 40 output/seq
 */
#include <stdio.h>
#include <stdlib.h>
#include <omp.h>        /* only for omp_get_wtime(), the timer used in the labs */
#include <filesystem>   /* to create the output folder */

#include "bgsub_seq.h"
#include "image_io.h"

int main(int argc, char* argv[])
{
    if (argc != 6) {
        printf("usage: %s <frame_pattern> <M> <target_index 1..M> <TH> <out_dir>\n", argv[0]);
        printf("  e.g. %s datasets/highway/in%%06d.jpg 300 150 40 output/seq\n", argv[0]);
        return 1;
    }

    /* Read the arguments: input size (M frames) and threshold are dynamic */
    const char* pattern = argv[1];
    int M = atoi(argv[2]);
    int target = atoi(argv[3]);
    float TH = (float)atof(argv[4]);
    const char* out_dir = argv[5];
    if (M < 1 || target < 1 || target > M) {
        printf("need M >= 1 and 1 <= target_index <= M (got M=%d, target=%d)\n", M, target);
        return 1;
    }

    double start, end, read_time, algo_time, write_time;
    int w, h;

    /* 1) Read the M frames from disk (timed separately from the algorithm) */
    start = omp_get_wtime();
    unsigned char* frames = load_frames(pattern, M, &w, &h);
    end = omp_get_wtime();
    read_time = end - start;

    int N = w * h;
    unsigned char* bg = (unsigned char*)malloc(N);
    unsigned char* mask = (unsigned char*)malloc(N);
    if (bg == NULL || mask == NULL) {
        printf("out of memory\n");
        return 1;
    }

    /* 2) The algorithm: Step 1 (background) + Step 2 (foreground mask) */
    start = omp_get_wtime();
    bgsub_seq(frames, M, N, frames + (size_t)(target - 1) * N, TH, bg, mask);
    end = omp_get_wtime();
    algo_time = end - start;

    /* 3) Write the two output images */
    char path[1024];
    start = omp_get_wtime();
    std::filesystem::create_directories(out_dir);
    snprintf(path, sizeof path, "%s/Estimated_Background.png", out_dir);
    save_gray(path, bg, w, h);
    snprintf(path, sizeof path, "%s/Foreground_Mask.png", out_dir);
    save_gray(path, mask, w, h);
    end = omp_get_wtime();
    write_time = end - start;

    /* One line the run script can parse */
    printf("seq M=%d W=%d H=%d TH=%g algo=%.6f io=%.6f\n",
           M, w, h, TH, algo_time, read_time + write_time);

    free(frames);
    free(bg);
    free(mask);
    return 0;
}
