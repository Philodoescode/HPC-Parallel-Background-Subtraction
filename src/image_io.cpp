#include "image_io.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image.h"
#include "../third_party/stb_image_write.h"

unsigned char* load_gray(const char* path, int* w, int* h) {
    int channels;
    unsigned char* rgb = stbi_load(path, w, h, &channels, 3);  // force RGB
    if (!rgb) {
        fprintf(stderr, "cannot read %s: %s\n", path, stbi_failure_reason());
        exit(1);
    }
    size_t N = (size_t)*w * *h;
    unsigned char* gray = (unsigned char*)malloc(N);
    if (!gray) { fprintf(stderr, "out of memory reading %s\n", path); exit(1); }
    for (size_t i = 0; i < N; ++i)  // same as the course template: integer average of R, G, B
        gray[i] = (unsigned char)((rgb[3 * i] + rgb[3 * i + 1] + rgb[3 * i + 2]) / 3);
    stbi_image_free(rgb);
    return gray;
}

void save_gray(const char* path, const unsigned char* img, int w, int h) {
    if (!stbi_write_png(path, w, h, 1, img, w)) {
        fprintf(stderr, "cannot write %s (does the folder exist?)\n", path);
        exit(1);
    }
}

unsigned char* load_frames(const char* pattern, int first, int M, int* w, int* h) {
    unsigned char* frames = nullptr;
    size_t N = 0;
    char path[1024];
    for (int m = 0; m < M; ++m) {
        snprintf(path, sizeof path, pattern, first + m);
        int fw, fh;
        unsigned char* f = load_gray(path, &fw, &fh);
        if (m == 0) {
            *w = fw;
            *h = fh;
            N = (size_t)fw * fh;
            frames = (unsigned char*)malloc((size_t)M * N);
            if (!frames) {
                fprintf(stderr, "out of memory: %d frames of %dx%d\n", M, fw, fh);
                exit(1);
            }
        } else if (fw != *w || fh != *h) {
            fprintf(stderr, "%s is %dx%d, expected %dx%d like the first frame\n", path, fw, fh, *w, *h);
            exit(1);
        }
        memcpy(frames + (size_t)m * N, f, N);
        free(f);
    }
    return frames;
}
