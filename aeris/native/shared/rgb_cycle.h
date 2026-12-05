#pragma once
#include <chrono>
#include "color_picker.h"
namespace aeris {
inline const char* rgb_setting(bool ally,bool skeleton) {
    return ally?(skeleton?"friendly_rgb_skeleton":"friendly_rgb_box"):(skeleton?"rgb_skeleton":"rgb_box");
}
// One uniform animated color, not spatial stripes. Eight-second cycle.
inline uint32_t rgb_cycle(uint64_t milliseconds) {
    return hsv_rgb({360.*double(milliseconds%8000)/8000.,.85,1.});
}
inline uint64_t rgb_cycle_time() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
}
