#pragma once
/*
 * Shared frame-folder discovery helper for Sequential/OpenMP and MPI drivers.
 * Looks inside `folder` for numbered image files (jpg, jpeg, png, bmp) and builds
 * the printf pattern (e.g. "datasets/highway/in%06d.jpg") plus the starting index.
 */
#include <stdio.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
#include <utility>

namespace fs = std::filesystem;

static std::string to_lower_str(std::string s)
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
        std::string le = to_lower_str(ext);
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
