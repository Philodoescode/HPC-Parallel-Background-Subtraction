
#include <cstdio>
#include "../src/bgsub_omp.h"

int main() {
    const unsigned char frames[2 * 4] = {
        10, 0, 255, 100,
        30, 1, 255, 101,
    };

    const unsigned char target[4] = {30, 0, 0, 111};

    const unsigned char exp_bg[4] = {20, 1, 255, 101};
    const unsigned char exp_mask[4] = {0, 0, 255, 255};

    unsigned char bg[4], mask[4];

    bgsub_omp(frames, 2, 4, target, 10.0f, bg, mask);

    int fails = 0;

    for (int i = 0; i < 4; ++i) {
        if (bg[i] != exp_bg[i] || mask[i] != exp_mask[i]) {
            printf("pixel %d: bg=%d (want %d) mask=%d (want %d)\n",
                   i, bg[i], exp_bg[i], mask[i], exp_mask[i]);
            ++fails;
        }
    }

    puts(fails ? "FAIL" : "OK");

    return fails != 0;
}
