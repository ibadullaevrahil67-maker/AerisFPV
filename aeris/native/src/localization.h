#pragma once
#include "settings.h"
#include <string>
#include <string_view>

namespace echo {
std::wstring translate(const Json& settings, std::wstring_view english);
bool has_translation(std::wstring_view english);
}
