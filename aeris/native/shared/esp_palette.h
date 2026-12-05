#pragma once
#include <cstdint>
#include <string>
#include <optional>
namespace aeris {
enum class EspVisibility {Unknown,Visible,Occluded};
struct EspPalette {
    uint32_t box{0xDB4554},skeleton{0xEAF2FA},enemy{0xDB4554},friendly{0x33CC8C};
    uint32_t visible{0x53DBB0},occluded{0xF09B62},unknown{0xA7B5CA};
    std::optional<uint32_t> enemy_box,enemy_skeleton,friendly_box,friendly_skeleton;
};
inline uint32_t esp_color(const EspPalette& p,const std::string& mode,bool friendly,EspVisibility visibility,bool skeleton) {
    if(mode=="custom")return skeleton?p.skeleton:p.box;
    if(mode=="visibility")return visibility==EspVisibility::Visible?p.visible:visibility==EspVisibility::Occluded?p.occluded:p.unknown;
    if(friendly)return (skeleton?p.friendly_skeleton:p.friendly_box).value_or(p.friendly);
    return (skeleton?p.enemy_skeleton:p.enemy_box).value_or(p.enemy);
}
template<class Json> EspPalette esp_palette(const Json& e) {
    EspPalette p;
    p.box=e.value("box_color",p.box);p.skeleton=e.value("skeleton_color",p.skeleton);
    p.enemy=e.value("enemy_color",p.enemy);p.friendly=e.value("friendly_color",p.friendly);
    p.enemy_box=e.value("enemy_box_color",p.enemy);p.enemy_skeleton=e.value("enemy_skeleton_color",p.enemy);
    p.friendly_box=e.value("friendly_box_color",p.friendly);p.friendly_skeleton=e.value("friendly_skeleton_color",p.friendly);
    p.visible=e.value("visible_color",p.visible);p.occluded=e.value("occluded_color",p.occluded);p.unknown=e.value("unknown_color",p.unknown);
    return p;
}
}
