/*
 * MPI driver for parallel background subtraction.
 * Rank 0 finds the frame files in the folder, loads the frames, and saves the two
 * output PNGs. All ranks collaborate in bgsub_mpi() to compute the background
 * mean and foreground mask.
 *
 * usage:
 *   mpiexec -n <num_procs> ./bin/mpi <frames_folder> <M> <target_index 1..M> <TH> <out_dir>
 *
 *   M = 0            -> use all the frames found in the folder
 *   target_index = 0 -> use the middle frame (M/2)
 *
 * e.g.
 *   mpiexec -n 4 ./bin/mpi datasets/highway 300 150 40 output/highway/mpi
 *   mpiexec -n 4 ./bin/mpi datasets/highway 0 0 40 output/highway/mpi
 */
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include <string>
#include <vector>

#include "bgsub_mpi.h"
#include "frame_pattern.h"
#include "image_io.h"

static void print_usage(const char* prog)
{
    printf("usage:\n");
    printf("  mpiexec -n <num_procs> %s <frames_folder> <M> <target_index 1..M> <TH> <out_dir>\n", prog);
    printf("  M = 0 uses all the frames of the folder, target_index = 0 uses the middle frame\n");
    printf("  e.g. mpiexec -n 4 %s datasets/highway 300 150 40 output/mpi\n", prog);
}

int main(int argc, char* argv[])
{
    MPI_Init(&argc, &argv);

    int rank = 0, size = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    int ok = 1;
    int M = 0, target = 0, w = 0, h = 0, N = 0;
    float TH = 0.0f;
    const char* out_dir = nullptr;
    std::vector<std::string> files;
    std::vector<const char*> paths;

    unsigned char* frames = nullptr;
    unsigned char* bg = nullptr;
    unsigned char* mask = nullptr;
    const unsigned char* target_frame = nullptr;
    double read_time = 0.0, write_time = 0.0;

    if (rank == 0) {
        if (argc != 6) {
            print_usage(argv[0]);
            ok = 0;
        } else {
            const char* folder = argv[1];
            M = atoi(argv[2]);
            target = atoi(argv[3]);
            TH = (float)atof(argv[4]);
            out_dir = argv[5];

            if (M < 0 || target < 0) {
                printf("invalid input values (need M >= 0, target_index >= 0)\n");
                ok = 0;
            } else if (!find_frames(folder, M, files)) {
                ok = 0;
            } else {
                if (target == 0)
                    target = (M / 2 >= 1) ? M / 2 : 1;
                if (target > M) {
                    printf("target_index must be between 1 and M (got target=%d, M=%d)\n", target, M);
                    ok = 0;
                }
            }
        }

        if (ok) {
            for (const std::string& f : files)
                paths.push_back(f.c_str());
            fprintf(stderr, "frames found: %d (%s ... %s)\n", M, paths[0], paths[M - 1]);

            /* 1) Read the M frames from disk on rank 0 (timed separately from algo) */
            double t0 = MPI_Wtime();
            frames = load_frames(paths.data(), M, &w, &h);
            read_time = MPI_Wtime() - t0;

            N = w * h;
            bg = (unsigned char*)malloc((size_t)N);
            mask = (unsigned char*)malloc((size_t)N);

            if (bg == nullptr || mask == nullptr) {
                printf("out of memory\n");
                free(frames);
                free(bg);
                free(mask);
                frames = bg = mask = nullptr;
                ok = 0;
            } else {
                target_frame = frames + (size_t)(target - 1) * N;
            }
        }
    }

    MPI_Bcast(&ok, 1, MPI_INT, 0, MPI_COMM_WORLD);
    if (!ok) {
        MPI_Finalize();
        return 1;
    }

    /* 2) Distributed algorithm: Step 1 (background) + Step 2 (foreground mask) */
    MPI_Barrier(MPI_COMM_WORLD);
    double algo_start = MPI_Wtime();

    bgsub_mpi(frames, M, N, target_frame, TH, bg, mask, MPI_COMM_WORLD);

    MPI_Barrier(MPI_COMM_WORLD);
    double algo_time = MPI_Wtime() - algo_start;

    /* 3) Write the two output images on rank 0 */
    if (rank == 0) {
        char path[1024];
        double t0 = MPI_Wtime();

        fs::create_directories(out_dir);

        snprintf(path, sizeof path, "%s/Estimated_Background.png", out_dir);
        save_gray(path, bg, w, h);

        snprintf(path, sizeof path, "%s/Foreground_Mask.png", out_dir);
        save_gray(path, mask, w, h);

        write_time = MPI_Wtime() - t0;

        printf("mpi procs=%d M=%d W=%d H=%d TH=%g algo=%.6f io=%.6f\n",
               size, M, w, h, TH, algo_time, read_time + write_time);

        free(frames);
        free(bg);
        free(mask);
    }

    MPI_Finalize();
    return 0;
}
