// Self-check for the reference kernel: 2 frames of 2x2, values worked out by hand.
// Uses explicit checks, not assert(), so it still runs in Release (NDEBUG) builds.
#include <cstdio>
#include "../src/bgsub_seq.h"

int main() {
    const unsigned char frames[2 * 4] = {
        10, 0, 255, 100,   // frame 1
        30, 1, 255, 101,   // frame 2
    };
    const unsigned char target[4] = {30, 0, 0, 111};
    // B        = {20, 0.5, 255, 100.5}
    // bg       = round half up -> {20, 1, 255, 101}
    // |B - t|  = {10, 0.5, 255, 10.5}; TH = 10 and the test is strict '>'
    const unsigned char exp_bg[4] = {20, 1, 255, 101};
    const unsigned char exp_mask[4] = {0, 0, 255, 255};

    unsigned char bg[4], mask[4];
    bgsub_seq(frames, 2, 4, target, 10.0f, bg, mask);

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
