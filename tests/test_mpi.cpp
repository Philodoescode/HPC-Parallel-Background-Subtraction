// Self-check for the MPI kernel:
//   1) Exact 2x2 hand-worked case matching test_seq.cpp and test_omp.cpp
//   2) Uneven frame and pixel counts (M=5, N=7) compared against bgsub_seq
//   3) Larger synthetic stream (M=17, N=123) compared against bgsub_seq
#include <mpi.h>
#include <cstdio>
#include <vector>

#include "../src/bgsub_mpi.h"
#include "../src/bgsub_seq.h"

static int check_against_seq(const std::vector<unsigned char>& frames, int M, int N,
                             const std::vector<unsigned char>& target, float TH,
                             int rank, const char* label)
{
    std::vector<unsigned char> mpi_bg(rank == 0 ? N : 1, 0);
    std::vector<unsigned char> mpi_mask(rank == 0 ? N : 1, 0);

    bgsub_mpi(rank == 0 ? frames.data() : nullptr, M, N,
              rank == 0 ? target.data() : nullptr, TH,
              rank == 0 ? mpi_bg.data() : nullptr,
              rank == 0 ? mpi_mask.data() : nullptr,
              MPI_COMM_WORLD);

    int fails = 0;
    if (rank == 0) {
        std::vector<unsigned char> seq_bg(N, 0), seq_mask(N, 0);
        bgsub_seq(frames.data(), M, N, target.data(), TH, seq_bg.data(), seq_mask.data());
        for (int i = 0; i < N; ++i) {
            if (mpi_bg[i] != seq_bg[i] || mpi_mask[i] != seq_mask[i]) {
                printf("[%s] pixel %d: bg=%d (want %d) mask=%d (want %d)\n",
                       label, i, mpi_bg[i], seq_bg[i], mpi_mask[i], seq_mask[i]);
                ++fails;
            }
        }
    }
    return fails;
}

int main(int argc, char* argv[])
{
    MPI_Init(&argc, &argv);

    int rank = 0, size = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    int fails = 0;

    /* Test 1: Hand-worked 2x2 case (same as test_seq / test_omp) */
    {
        const unsigned char frames[2 * 4] = {
            10, 0, 255, 100,   // frame 1
            30, 1, 255, 101,   // frame 2
        };
        const unsigned char target[4] = {30, 0, 0, 111};
        const unsigned char exp_bg[4] = {20, 1, 255, 101};
        const unsigned char exp_mask[4] = {0, 0, 255, 255};

        unsigned char bg[4] = {0}, mask[4] = {0};
        bgsub_mpi(rank == 0 ? frames : nullptr, 2, 4,
                  rank == 0 ? target : nullptr, 10.0f,
                  rank == 0 ? bg : nullptr,
                  rank == 0 ? mask : nullptr,
                  MPI_COMM_WORLD);

        if (rank == 0) {
            for (int i = 0; i < 4; ++i) {
                if (bg[i] != exp_bg[i] || mask[i] != exp_mask[i]) {
                    printf("[hand_2x2] pixel %d: bg=%d (want %d) mask=%d (want %d)\n",
                           i, bg[i], exp_bg[i], mask[i], exp_mask[i]);
                    ++fails;
                }
            }
        }
    }

    /* Test 2: Uneven counts (M=5, N=7) */
    {
        int M = 5, N = 7;
        std::vector<unsigned char> frames(M * N);
        std::vector<unsigned char> target(N);
        for (int m = 0; m < M; ++m)
            for (int i = 0; i < N; ++i)
                frames[m * N + i] = (unsigned char)((m * 37 + i * 19) % 256);
        for (int i = 0; i < N; ++i)
            target[i] = (unsigned char)((i * 53 + 12) % 256);

        fails += check_against_seq(frames, M, N, target, 15.0f, rank, "uneven_5x7");
    }

    /* Test 3: Larger synthetic stream (M=17, N=123) */
    {
        int M = 17, N = 123;
        std::vector<unsigned char> frames(M * N);
        std::vector<unsigned char> target(N);
        for (int m = 0; m < M; ++m)
            for (int i = 0; i < N; ++i)
                frames[m * N + i] = (unsigned char)((m * 13 + i * 7 + 41) % 256);
        for (int i = 0; i < N; ++i)
            target[i] = (unsigned char)((i * 29 + 5) % 256);

        fails += check_against_seq(frames, M, N, target, 25.0f, rank, "synthetic_17x123");
    }

    MPI_Bcast(&fails, 1, MPI_INT, 0, MPI_COMM_WORLD);
    if (rank == 0)
        printf("%s (procs=%d)\n", fails ? "FAIL" : "OK", size);

    MPI_Finalize();
    return fails != 0;
}
