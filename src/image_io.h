#pragma once
// Shared image I/O for all versions (Sequential, OpenMP, MPI).
// Images are grayscale, flattened row-major: pixel (x, y) is img[y * w + x], N = w * h bytes.
// Returned buffers are malloc'd: release them with free().
// Every function prints the offending path and exits(1) on failure.

// Reads any JPG/PNG/BMP as grayscale using the course template's rule: (R + G + B) / 3.
unsigned char* load_gray(const char* path, int* w, int* h);

// Writes a grayscale PNG. The output directory must already exist.
void save_gray(const char* path, const unsigned char* img, int w, int h);

// Loads M frames named by a printf pattern (e.g. "datasets/highway/in%06d.jpg"),
// numbered first, first+1, ..., first+M-1 (first = 1 for in000001.jpg, 0 for frame_0000.jpg),
// into one block of M * N bytes. Frame m (0-based) starts at frames + (size_t)m * N.
// All frames must have the same size as the first one.
unsigned char* load_frames(const char* pattern, int first, int M, int* w, int* h);
