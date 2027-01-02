#pragma once

#include "flow/soundtrack.h"
#include "ui/settings.h"

namespace sacred {

inline flow::SoundLevels sound_levels(const UiSettings& s) {
    // The ini stores music as a percentage and the two sample levels in original units (0x81ADD6, 0x81AFB6).
    return {float(s.music_volume) / 100.0f, float(s.opt.sfx_volume) / 128.0f, float(s.opt.voice_volume) / 128.0f,
            s.opt.sound != 0};
}

}  // namespace sacred
