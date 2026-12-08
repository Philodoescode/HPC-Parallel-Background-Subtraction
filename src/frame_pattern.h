#pragma once
/*
 * Shared frame-folder discovery helper for Sequential/OpenMP and MPI drivers.
 * Looks inside `folder` for image files and returns the list of frame paths in order.
 *
 *   - Numbered frames (in000001.jpg, frame_0.png, f1.png ... f10.png, f01.png ... f100.png):
 *     the biggest group of files sharing the same prefix and extension is the frame
 *     sequence, sorted by its number. Gaps in the numbering are allowed.
 *   - Any other folder (street.png, car.jpg, ...): every image in it is used,
 *     sorted by name (numbers inside names compare by value: a2 < a10).
 */
#include <stdio.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

static std::string to_lower_str(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

/* Image formats stb_image can read */
static bool is_image_ext(const std::string& ext)
{
    static const char* exts[] = {".jpg", ".jpeg", ".png", ".bmp", ".tga", ".gif",
                                 ".pgm", ".ppm", ".pnm", ".psd"};
    std::string le = to_lower_str(ext);
    for (const char* e : exts)
        if (le == e) return true;
    return false;
}

/* "Natural" order: digit runs compare by value, so frame2 < frame10 and f01 < f100.
   Ties (f1 vs f01) fall back to plain text order so the result is always the same. */
static bool natural_less(const std::string& a, const std::string& b)
{
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (std::isdigit((unsigned char)a[i]) && std::isdigit((unsigned char)b[j])) {
            size_t i2 = i, j2 = j;
            while (i2 < a.size() && std::isdigit((unsigned char)a[i2])) i2++;
            while (j2 < b.size() && std::isdigit((unsigned char)b[j2])) j2++;
            /* skip leading zeros, then the longer number is bigger */
            size_t si = i, sj = j;
            while (si + 1 < i2 && a[si] == '0') si++;
            while (sj + 1 < j2 && b[sj] == '0') sj++;
            if (i2 - si != j2 - sj) return (i2 - si) < (j2 - sj);
            int c = a.compare(si, i2 - si, b, sj, j2 - sj);
            if (c != 0) return c < 0;
            i = i2;
            j = j2;
        } else {
            char ca = (char)std::tolower((unsigned char)a[i]);
            char cb = (char)std::tolower((unsigned char)b[j]);
            if (ca != cb) return ca < cb;
            i++;
            j++;
        }
    }
    if ((a.size() - i) != (b.size() - j)) return (a.size() - i) < (b.size() - j);
    return a < b;
}

/*
 * Find the frames inside `folder` and put their paths, in order, into `files`.
 * M = 0 means "use all the frames of the folder": M is then set to the frame count.
 * Otherwise the first M frames are used.
 * Returns false (and prints why) on failure.
 */
static bool find_frames(const std::string& folder, int& M, std::vector<std::string>& files)
{
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) {
        printf("frames folder '%s' does not exist or is not a folder\n", folder.c_str());
        return false;
    }

    std::vector<std::string> all;                                       /* every image file */
    std::map<std::pair<std::string, std::string>, std::vector<std::string>> groups; /* (prefix, ext) -> files */

    for (const fs::directory_entry& e : fs::directory_iterator(folder, ec)) {
        if (!e.is_regular_file()) continue;

        std::string ext = e.path().extension().string();
        if (!is_image_ext(ext)) continue;

        std::string path = e.path().generic_string();   /* forward slashes on every OS */
        all.push_back(path);

        /* split the file name into <prefix><digits> */
        std::string stem = e.path().stem().string();
        size_t pos = stem.size();
        while (pos > 0 && std::isdigit((unsigned char)stem[pos - 1])) pos--;
        if (pos == stem.size()) continue;                /* no number at the end of the name */

        groups[{stem.substr(0, pos), to_lower_str(ext)}].push_back(path);
    }

    if (all.empty()) {
        printf("no image files (jpg, jpeg, png, bmp, tga, gif, pgm, ppm, pnm, psd) found in '%s'\n",
               folder.c_str());
        return false;
    }

    /* the biggest numbered group is the frame sequence ... */
    const std::vector<std::string>* best = nullptr;
    for (const auto& g : groups)
        if (best == nullptr || g.second.size() > best->size()) best = &g.second;

    /* ... unless there is no real sequence (fewer than 2 numbered files with the same
       prefix): then every image of the folder is a frame */
    if (best != nullptr && best->size() >= 2)
        files = *best;
    else
        files = all;

    std::sort(files.begin(), files.end(), natural_less);

    int count = (int)files.size();
    if (M == 0)
        M = count;                                        /* default: all the frames of the folder */

    if (M > count) {
        printf("M=%d is more than the %d frames found in '%s'\n", M, count, folder.c_str());
        return false;
    }

    files.resize(M);                                      /* keep the first M frames */
    return true;
}
