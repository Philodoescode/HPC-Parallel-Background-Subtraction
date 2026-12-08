/*
 * Background subtraction: one main for both versions.
 * The frame folder is given instead of a filename pattern: main looks inside
 * the folder and finds the frames by itself (see frame_pattern.h): numbered files
 * (in000001.jpg, frame_0.png, ...) sorted by number, or else every image of the
 * folder sorted by name. The first M frames are used;
 * <target_index> counts inside those M frames (1 = the first one).
 *
 * usage:
 *   main seq <frames_folder> <M> <target_index 1..M> <TH> <out_dir>
 *   main omp <frames_folder> <M> <target_index 1..M> <TH> <num_threads> <out_dir>
 *
 *   M = 0            -> use all the frames found in the folder
 *   target_index = 0 -> use the middle frame (M/2)
 *
 * e.g.
 *   main seq datasets/highway 300 150 40 output/seq
 *   main omp datasets/highway 0 0 40 4 output/omp      (all frames, middle frame)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <omp.h>        /* omp_get_wtime() timer + omp_set_num_threads() */

#include <string>
#include <vector>

#include "bgsub_seq.h"
#include "bgsub_omp.h"
#include "frame_pattern.h"
#include "image_io.h"

static void print_usage(const char* prog)
{
    printf("usage:\n");
    printf("  %s seq <frames_folder> <M> <target_index 1..M> <TH> <out_dir>\n", prog);
    printf("  %s omp <frames_folder> <M> <target_index 1..M> <TH> <num_threads> <out_dir>\n", prog);
    printf("  M = 0 uses all the frames of the folder, target_index = 0 uses the middle frame\n");
    printf("  e.g. %s seq datasets/highway 300 150 40 output/seq\n", prog);
    printf("  e.g. %s omp datasets/highway 0 0 40 4 output/omp\n", prog);
}

int main(int argc, char* argv[])
{
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    bool use_omp;
    if (strcmp(argv[1], "seq") == 0) {
        use_omp = false;
    } else if (strcmp(argv[1], "omp") == 0) {
        use_omp = true;
    } else {
        printf("unknown mode '%s' (use seq or omp)\n", argv[1]);
        print_usage(argv[0]);
        return 1;
    }

    /* seq: 6 args, omp: 7 args (extra num_threads) */
    if (argc != (use_omp ? 8 : 7)) {
        print_usage(argv[0]);
        return 1;
    }

    const char* folder = argv[2];
    int M = atoi(argv[3]);
    int target = atoi(argv[4]);
    float TH = (float)atof(argv[5]);
    int num_threads = 1;
    const char* out_dir;

    if (use_omp) {
        num_threads = atoi(argv[6]);
        out_dir = argv[7];
    } else {
        out_dir = argv[6];
    }

    if (M < 0 || target < 0 || num_threads < 1) {
        printf("invalid input values (need M >= 0, target_index >= 0, num_threads >= 1)\n");
        return 1;
    }

    /* find the frame files in the folder */
    std::vector<std::string> files;
    if (!find_frames(folder, M, files))
        return 1;
    std::vector<const char*> paths;
    for (const std::string& f : files)
        paths.push_back(f.c_str());

    /* M is final now (it was set from the folder if it was 0) */
    if (target == 0)
        target = (M / 2 >= 1) ? M / 2 : 1;               /* default: the middle frame */
    if (target > M) {
        printf("target_index must be between 1 and M (got target=%d, M=%d)\n", target, M);
        return 1;
    }
    /* stderr: keeps the result line on stdout clean */
    fprintf(stderr, "frames found: %d (%s ... %s)\n", M, paths[0], paths[M - 1]);

    if (use_omp)
        omp_set_num_threads(num_threads);

    double start, end, read_time, algo_time, write_time;
    int w, h;

    /* 1) Read the M frames from disk (timed separately from the algorithm) */
    start = omp_get_wtime();
    unsigned char* frames = load_frames(paths.data(), M, &w, &h);
    end = omp_get_wtime();
    read_time = end - start;

    int N = w * h;

    unsigned char* bg = (unsigned char*)malloc(N);
    unsigned char* mask = (unsigned char*)malloc(N);

    if (bg == NULL || mask == NULL) {
        printf("out of memory\n");
        free(frames);
        free(bg);
        free(mask);
        return 1;
    }

    /* 2) The algorithm: Step 1 (background) + Step 2 (foreground mask) */
    const unsigned char* target_frame = frames + (size_t)(target - 1) * N;

    start = omp_get_wtime();
    if (use_omp)
        bgsub_omp(frames, M, N, target_frame, TH, bg, mask);
    else
        bgsub_seq(frames, M, N, target_frame, TH, bg, mask);
    end = omp_get_wtime();
    algo_time = end - start;

    /* 3) Write the two output images */
    char path[1024];

    start = omp_get_wtime();

    fs::create_directories(out_dir);

    snprintf(path, sizeof path, "%s/Estimated_Background.png", out_dir);
    save_gray(path, bg, w, h);

    snprintf(path, sizeof path, "%s/Foreground_Mask.png", out_dir);
    save_gray(path, mask, w, h);

    end = omp_get_wtime();
    write_time = end - start;

    /* One line the run script can parse */
    if (use_omp)
        printf("omp threads=%d M=%d W=%d H=%d TH=%g algo=%.6f io=%.6f\n",
               num_threads, M, w, h, TH, algo_time, read_time + write_time);
    else
        printf("seq M=%d W=%d H=%d TH=%g algo=%.6f io=%.6f\n",
               M, w, h, TH, algo_time, read_time + write_time);

    free(frames);
    free(bg);
    free(mask);

    return 0;
}
