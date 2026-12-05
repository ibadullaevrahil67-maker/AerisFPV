#pragma once
#include "core.h"
#include "../aeris/native/src/menu.h"
namespace fpv
{
Json aeris_settings(const Config &);
void apply_aeris_change(Config &, const echo::MenuChange &);
} // namespace fpv
