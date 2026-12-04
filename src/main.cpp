/*
 * Background subtraction: one main for both versions.
 * The frame folder is given instead of a filename pattern: main looks inside
 * the folder and finds the naming pattern of the frames by itself
 * (e.g. in000001.jpg, in000002.jpg, ... -> "<folder>/in%06d.jpg") and the number
 * of the first frame (1 or 0, e.g. frame_0000.jpg). M frames are used starting from it;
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

#include <algorithm>
#include <cctype>
#include <filesystem>   /* to read the frame folder and create the output folder */
#include <map>
#include <string>
#include <utility>

#include "bgsub_seq.h"
#include "bgsub_omp.h"
#include "image_io.h"

namespace fs = std::filesystem;

static void print_usage(const char* prog)
{
    printf("usage:\n");
    printf("  %s seq <frames_folder> <M> <target_index 1..M> <TH> <out_dir>\n", prog);
    printf("  %s omp <frames_folder> <M> <target_index 1..M> <TH> <num_threads> <out_dir>\n", prog);
    printf("  M = 0 uses all the frames of the folder, target_index = 0 uses the middle frame\n");
    printf("  e.g. %s seq datasets/highway 300 150 40 output/seq\n", prog);
    printf("  e.g. %s omp datasets/highway 0 0 40 4 output/omp\n", prog);
}

static std::string lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

/*
 * Look inside `folder`, find the numbered image files (jpg, jpeg, png, bmp)
 * and build the printf pattern of the frames, e.g. "datasets/highway/in%06d.jpg".
 * The biggest group of files that share the same prefix and extension is
 * taken as the frame sequence. `first` is the lowest frame number in that group
 * (0 for frame_0000.jpg, 1 for in000001.jpg), so folders that start from 0 or 1 both work.
 * M = 0 means "use all the frames of the folder": M is then set to the frame count.
 * Returns false (and prints why) on failure.
 */
static bool find_pattern(const std::string& folder, int& M, std::string& pattern, int& first)
{
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) {
        printf("frames folder '%s' does not exist or is not a folder\n", folder.c_str());
        return false;
    }

    struct Group { int count = 0; size_t min_digits = 1000, max_digits = 0; long long min_num = -1; };
    std::map<std::pair<std::string, std::string>, Group> groups;   /* (prefix, ext) -> group */

    for (const fs::directory_entry& e : fs::directory_iterator(folder, ec)) {
        if (!e.is_regular_file()) continue;

        std::string ext = e.path().extension().string();
        std::string le = lower(ext);
        if (le != ".jpg" && le != ".jpeg" && le != ".png" && le != ".bmp") continue;

        /* split the file name into <prefix><digits> */
        std::string stem = e.path().stem().string();
        size_t pos = stem.size();
        while (pos > 0 && std::isdigit((unsigned char)stem[pos - 1])) pos--;
        size_t digits = stem.size() - pos;
        if (digits == 0) continue;                       /* no number at the end of the name */

        Group& g = groups[{stem.substr(0, pos), ext}];
        g.count++;
        g.min_digits = std::min(g.min_digits, digits);
        g.max_digits = std::max(g.max_digits, digits);
        long long num = std::stoll(stem.substr(pos));
        if (g.min_num < 0 || num < g.min_num) g.min_num = num;
    }

    if (groups.empty()) {
        printf("no numbered image files (jpg, jpeg, png, bmp) found in '%s'\n", folder.c_str());
        return false;
    }

    auto best = groups.begin();
    for (auto it = groups.begin(); it != groups.end(); ++it)
        if (it->second.count > best->second.count) best = it;

    const std::string& prefix = best->first.first;
    const std::string& ext = best->first.second;
    const Group& g = best->second;

    /* zero padded names (in000001) -> %06d, plain numbers (frame1, frame10) -> %d */
    std::string number = "%d";
    if (g.min_digits == g.max_digits)
        number = "%0" + std::to_string(g.min_digits) + "d";

    std::string safe_prefix;                              /* a '%' in the file name must be doubled */
    for (char c : prefix) { if (c == '%') safe_prefix += '%'; safe_prefix += c; }

    fs::path base(folder);
    std::string dir = base.string();
    if (!dir.empty() && dir.back() != '/' && dir.back() != fs::path::preferred_separator)
        dir += '/';
    pattern = dir + safe_prefix + number + ext;

    first = (int)g.min_num;

    if (M == 0)
        M = g.count;                                      /* default: all the frames of the folder */

    if (M > g.count) {
        printf("M=%d is more than the %d frames found in '%s' (pattern '%s')\n",
               M, g.count, folder.c_str(), pattern.c_str());
        return false;
    }

    /* the M frames first .. first+M-1 must all be there (no gaps) */
    char path[1024];
    for (int m = 0; m < M; m++) {
        snprintf(path, sizeof path, pattern.c_str(), first + m);
        if (!fs::exists(path, ec)) {
            printf("frame number %d not found: expected '%s'\n", first + m, path);
            printf("the folder has %d frames named like '%s' starting from %d (numbers must have no gaps)\n",
                   g.count, pattern.c_str(), first);
            return false;
        }
    }
    return true;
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

    /* find the frame naming pattern from the folder (stderr: keeps the result line clean) */
    std::string pattern_str;
    int first;
    if (!find_pattern(folder, M, pattern_str, first))
        return 1;
    const char* pattern = pattern_str.c_str();

    /* M is final now (it was set from the folder if it was 0) */
    if (target == 0)
        target = (M / 2 >= 1) ? M / 2 : 1;               /* default: the middle frame */
    if (target > M) {
        printf("target_index must be between 1 and M (got target=%d, M=%d)\n", target, M);
        return 1;
    }
    fprintf(stderr, "frame pattern found: %s (frames %d..%d)\n", pattern, first, first + M - 1);

    if (use_omp)
        omp_set_num_threads(num_threads);

    double start, end, read_time, algo_time, write_time;
    int w, h;

    /* 1) Read the M frames from disk (timed separately from the algorithm) */
    start = omp_get_wtime();
    unsigned char* frames = load_frames(pattern, first, M, &w, &h);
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
