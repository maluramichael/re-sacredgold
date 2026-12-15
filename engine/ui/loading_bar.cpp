#include "ui/loading_bar.h"

#include <cstring>

namespace sacred {

int loading_bar_fill(float percent) {
    // 0x6468B9: Wert <= 0,0001 wird 0, >= 100,0001 wird 100; dann ftol (abschneiden) von Prozent * -7.67f.
    double p = percent;
    if (!(p > 0.0001))
        p = 0;
    else if (!(p < 100.0001))
        p = 100;
    const double scaled = p * double(-7.67f);
    return 23 - int(scaled);  // int() schneidet zur Null hin ab wie ftol mit Rundungsart "abschneiden"
}

Image compose_loading_bar(const Image& full, const Image& empty, float percent, const std::string& step) {
    const int w = kLoadingBarW, h = kLoadingBarH;
    const int fill = loading_bar_fill(percent);
    Image out(w, h, 0xff000000u);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const Image& src = x < fill ? full : empty;
            if (x < src.width && y < src.height) out.at(x, y) = src.at(x, y) | 0xff000000u;
        }
    if (step.empty()) return out;

    draw_loading_text(out, step);
    return out;
}

}  // namespace sacred
