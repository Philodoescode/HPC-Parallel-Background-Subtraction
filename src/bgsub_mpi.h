#pragma once
#include <math.h>
#include <mpi.h>

#include <cstddef>
#include <vector>

/* Step 1a on one rank: add `count` frames into sum[] (frame-outer, pixel-inner).
   __restrict tells the compiler sum[] and the frames do not overlap, so it can
   use SIMD instructions, as it already does for the sequential kernel. */
static void add_frames(const unsigned char* frames, int count, int N, int* __restrict sum)
{
    for (int m = 0; m < count; ++m) {
        const unsigned char* frame = frames + (size_t)m * N;
        for (int i = 0; i < N; ++i)
            sum[i] += frame[i];
    }
}

/*
 * MPI distributed-memory background subtraction.
 *
 * Strategy:
 *   1. Broadcast M, N, and TH from rank 0 so all ranks share the parameters.
 *   2. Scatter the M frames across all ranks using an MPI derived frame type
 *      (contiguous block of N bytes per frame; rank 0 reads in-place).
 *   3. Step 1a: each rank accumulates its assigned frames into local_sum[N]
 *      using the cache-friendly frame-outer, pixel-inner loop.
 *   4. MPI_Reduce_scatter sums local_sum across ranks and gives each rank its
 *      disjoint slice of local_N pixels in my_sum[local_N].
 *   5. Scatter the single target frame by pixel slices, then each rank computes
 *      Step 1b (mean B, rounded bg) and Step 2 (foreground mask) in parallel.
 *   6. MPI_Gatherv collects bg and mask back to rank 0.
 *
 * Parity guarantee:
 *   Sums are exact 32-bit integers, B = (float)my_sum[i] / M, bg = (B + 0.5f),
 *   and mask uses strict fabsf(B - target[i]) > TH, matching bgsub_seq byte for byte.
 *
 *   frames : valid on rank 0 (M * N bytes); ignored on non-root ranks
 *   target : valid on rank 0 (N bytes); ignored on non-root ranks
 *   bg     : output on rank 0 (N bytes); ignored on non-root ranks
 *   mask   : output on rank 0 (N bytes); ignored on non-root ranks
 */
static void bgsub_mpi(const unsigned char* frames, int M, int N,
                      const unsigned char* target, float TH,
                      unsigned char* bg, unsigned char* mask,
                      MPI_Comm comm)
{
    int rank = 0, size = 1;
    MPI_Comm_rank(comm, &rank);
    MPI_Comm_size(comm, &size);

    int dims[2] = {M, N};
    MPI_Bcast(dims, 2, MPI_INT, 0, comm);
    MPI_Bcast(&TH, 1, MPI_FLOAT, 0, comm);
    M = dims[0];
    N = dims[1];

    if (M <= 0 || N <= 0)
        return;

    /* 1) Partition M frames evenly across ranks */
    std::vector<int> frame_counts(size), frame_displs(size);
    int base_M = M / size;
    int rem_M  = M % size;
    int f_off  = 0;
    for (int r = 0; r < size; ++r) {
        frame_counts[r] = base_M + (r < rem_M ? 1 : 0);
        frame_displs[r] = f_off;
        f_off += frame_counts[r];
    }
    int local_M = frame_counts[rank];

    /* Use a contiguous datatype of 1 frame (N bytes) so counts stay in frames */
    MPI_Datatype frame_type;
    MPI_Type_contiguous(N, MPI_UNSIGNED_CHAR, &frame_type);
    MPI_Type_commit(&frame_type);

    std::vector<unsigned char> recv_frames;
    const unsigned char* local_frames = nullptr;
    if (rank == 0) {
        MPI_Scatterv(const_cast<unsigned char*>(frames),
                     frame_counts.data(), frame_displs.data(), frame_type,
                     MPI_IN_PLACE, local_M, frame_type, 0, comm);
        local_frames = frames;
    } else {
        recv_frames.resize(local_M > 0 ? (size_t)local_M * N : 1);
        MPI_Scatterv(nullptr, nullptr, nullptr, frame_type,
                     recv_frames.data(), local_M, frame_type, 0, comm);
        local_frames = recv_frames.data();
    }
    MPI_Type_free(&frame_type);

    /* 2) Step 1a: each rank sums its local_M frames */
    std::vector<int> local_sum((size_t)N, 0);
    add_frames(local_frames, local_M, N, local_sum.data());
    std::vector<unsigned char>().swap(recv_frames);

    /* 3) Partition N pixels across ranks and reduce-scatter sums */
    std::vector<int> pixel_counts(size), pixel_displs(size);
    int base_N = N / size;
    int rem_N  = N % size;
    int p_off  = 0;
    for (int r = 0; r < size; ++r) {
        pixel_counts[r] = base_N + (r < rem_N ? 1 : 0);
        pixel_displs[r] = p_off;
        p_off += pixel_counts[r];
    }
    int local_N = pixel_counts[rank];

    std::vector<int> my_sum(local_N > 0 ? (size_t)local_N : 1, 0);
    MPI_Reduce_scatter(local_sum.data(), my_sum.data(), pixel_counts.data(),
                       MPI_INT, MPI_SUM, comm);
    std::vector<int>().swap(local_sum);

    /* 4) Scatter target frame slices and compute Step 1b (bg) + Step 2 (mask) */
    std::vector<unsigned char> local_target(local_N > 0 ? (size_t)local_N : 1);
    MPI_Scatterv(const_cast<unsigned char*>(target),
                 pixel_counts.data(), pixel_displs.data(), MPI_UNSIGNED_CHAR,
                 local_target.data(), local_N, MPI_UNSIGNED_CHAR, 0, comm);

    std::vector<unsigned char> local_bg(local_N > 0 ? (size_t)local_N : 1);
    std::vector<unsigned char> local_mask(local_N > 0 ? (size_t)local_N : 1);
    for (int i = 0; i < local_N; ++i) {
        float B = (float)my_sum[i] / M;
        local_bg[i]   = (unsigned char)(B + 0.5f);
        local_mask[i] = (fabsf(B - local_target[i]) > TH) ? 255 : 0;
    }

    /* 5) Gather results back to rank 0 */
    MPI_Gatherv(local_bg.data(), local_N, MPI_UNSIGNED_CHAR,
                bg, pixel_counts.data(), pixel_displs.data(), MPI_UNSIGNED_CHAR,
                0, comm);
    MPI_Gatherv(local_mask.data(), local_N, MPI_UNSIGNED_CHAR,
                mask, pixel_counts.data(), pixel_displs.data(), MPI_UNSIGNED_CHAR,
                0, comm);
}
