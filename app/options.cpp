#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "app.h"

namespace sacred {

Options parse_options() {
    Options o;
    for (int i = 1; i < __argc; ++i) {
        const std::string a = __argv[i];
        const bool has1 = i + 1 < __argc;
        if (a == "-data" && has1) o.data_dir = __argv[++i];
        else if (a == "-mods" && has1) o.mods_dir = __argv[++i];
        else if (a == "-res" && has1) std::sscanf(__argv[++i], "%dx%d", &o.width, &o.height);
        else if (a == "-quit" && has1) o.quit_after = std::atof(__argv[++i]);
        else if (a == "-shot" && has1) o.shot_path = __argv[++i];
        else if (a == "-shot-at" && has1) o.shot_at = std::atof(__argv[++i]);
        else if (a == "-gallery" && has1) o.gallery_start = std::atoi(__argv[++i]);
        else if (a == "-tile" && has1) o.gallery_tile = std::atoi(__argv[++i]);
    }
    o.width = (std::max)(320, o.width);
    o.height = (std::max)(240, o.height);
    o.gallery_tile = (std::max)(16, o.gallery_tile);
    return o;
}

}  // namespace sacred
