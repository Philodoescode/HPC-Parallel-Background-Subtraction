
#include <stdio.h>
#include <stdlib.h>
#include <omp.h>
#include <filesystem>

#include "bgsub_omp.h"
#include "image_io.h"

int main(int argc, char* argv[])
{
    if (argc != 7) {
        printf("usage: %s <frame_pattern> <M> <target_index 1..M> <TH> <num_threads> <out_dir>\n", argv[0]);
        printf("  e.g. %s datasets/highway/in%%06d.jpg 300 150 40 4 output/omp\n", argv[0]);
        return 1;
    }

    const char* pattern = argv[1];
    int M = atoi(argv[2]);
    int target = atoi(argv[3]);
    float TH = (float)atof(argv[4]);
    int num_threads = atoi(argv[5]);
    const char* out_dir = argv[6];

    if (M < 1 || target < 1 || target > M || num_threads < 1) {
        printf("invalid input values\n");
        return 1;
    }

    omp_set_num_threads(num_threads);

    double start, end, read_time, algo_time, write_time;
    int w, h;

    start = omp_get_wtime();
    unsigned char* frames = load_frames(pattern, M, &w, &h);
    end = omp_get_wtime();
    read_time = end - start;

    int N = w * h;

    unsigned char* bg = (unsigned char*)malloc(N);
    unsigned char* mask = (unsigned char*)malloc(N);

    if (bg == NULL || mask == NULL) {
        printf("out of memory\n");
        free(frames);
        return 1;
    }

    start = omp_get_wtime();

    bgsub_omp(frames, M, N,
              frames + (size_t)(target - 1) * N,
              TH, bg, mask);

    end = omp_get_wtime();
    algo_time = end - start;

    char path[1024];

    start = omp_get_wtime();

    std::filesystem::create_directories(out_dir);

    snprintf(path, sizeof path, "%s/Estimated_Background.png", out_dir);
    save_gray(path, bg, w, h);

    snprintf(path, sizeof path, "%s/Foreground_Mask.png", out_dir);
    save_gray(path, mask, w, h);

    end = omp_get_wtime();
    write_time = end - start;

    printf("omp threads=%d M=%d W=%d H=%d TH=%g algo=%.6f io=%.6f\n",
           num_threads, M, w, h, TH, algo_time, read_time + write_time);

    free(frames);
    free(bg);
    free(mask);

    return 0;
}
