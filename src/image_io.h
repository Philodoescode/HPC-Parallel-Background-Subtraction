#pragma once
// Shared image I/O for all three versions (Sequential, OpenMP, MPI).
// Images are grayscale, flattened row-major: pixel (x, y) is img[y * w + x], N = w * h bytes.
// Returned buffers are malloc'd: release them with free().
// Every function prints the offending path and exits(1) on failure.

// Reads any JPG/PNG/BMP as grayscale using the course template's rule: (R + G + B) / 3.
unsigned char* load_gray(const char* path, int* w, int* h);

// Writes a grayscale PNG. The output directory must already exist.
void save_gray(const char* path, const unsigned char* img, int w, int h);

// Loads frames 1..M named by a printf pattern (e.g. "datasets/highway/in%06d.jpg")
// into one block of M * N bytes. Frame m (0-based) starts at frames + (size_t)m * N.
// All frames must have the same size as frame 1.
unsigned char* load_frames(const char* pattern, int M, int* w, int* h);
